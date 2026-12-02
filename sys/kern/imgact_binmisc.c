/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2013-16, Stacey D. Son
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/caps.h>
#include <sys/ctype.h>
#include <sys/exec.h>
#include <sys/fcntl.h>
#include <sys/imgact.h>
#include <sys/imgact_binmisc.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/mount.h>
#include <sys/namecache.h>
#include <sys/nlookup.h>
#include <sys/sysctl.h>
#include <sys/vnode.h>

/**
 * Miscellaneous binary interpreter image activator.
 *
 * If the given target executable's header matches 'xbe_magic' field in the
 * 'interpreter_list' then it will use the user-level interpreter specified in
 * the 'xbe_interpreter' field to execute the binary. The 'xbe_magic' field may
 * be adjusted to a given offset using the value in the 'xbe_moffset' field
 * and bits of the header may be masked using the 'xbe_mask' field.  The
 * 'interpreter_list' entries are managed using sysctl(3) as described in the
 * <sys/imgact_binmisc.h> file.
 */

/*
 * Node of the interpreter list.
 */
typedef struct imgact_binmisc_entry {
	SLIST_ENTRY(imgact_binmisc_entry) link;
	char				 *ibe_name;
	uint8_t				 *ibe_magic;
	uint8_t				 *ibe_mask;
	char				 *ibe_interpreter;
	struct vnode			 *ibe_interpreter_vnode;
	struct nchandle			  ibe_interpreter_nch;
	ssize_t				  ibe_interp_offset;
	uint32_t			  ibe_interp_argcnt;
	uint32_t			  ibe_interp_length;
	uint32_t			  ibe_argv0_cnt;
	uint32_t			  ibe_flags;
	uint32_t			  ibe_moffset;
	uint32_t			  ibe_msize;
} imgact_binmisc_entry_t;

/*
 * sysctl() commands.
 */
#define IBC_ADD		1	/* Add given entry. */
#define IBC_REMOVE	2	/* Remove entry for a given name. */
#define IBC_DISABLE	3	/* Disable entry for a given name. */
#define IBC_ENABLE	4	/* Enable entry for a given name. */
#define IBC_LOOKUP	5	/* Lookup and return entry for given name. */
#define IBC_LIST	6	/* Get a snapshot of the interpreter list. */

/*
 * Interpreter string macros.
 *
 * They all start with '#' followed by a single letter:
 */
#define	ISM_POUND	'#'	/* "##" is the escape sequence for single #. */
#define	ISM_OLD_ARGV0	'a'	/* "#a" is replaced with the interpreted file's pathname. */

MALLOC_DEFINE(M_BINMISC, KMOD_NAME, "misc binary image activator");

/* The interpreter list. */
static SLIST_HEAD(, imgact_binmisc_entry) interpreter_list =
	SLIST_HEAD_INITIALIZER(interpreter_list);

static int interp_list_entry_count;

static struct lock interp_list_lock;

#define	INTERP_LIST_WLOCK()		lockmgr(&interp_list_lock, LK_EXCLUSIVE)
#define	INTERP_LIST_RLOCK()		lockmgr(&interp_list_lock, LK_SHARED)
#define	INTERP_LIST_WUNLOCK()		lockmgr(&interp_list_lock, LK_RELEASE)
#define	INTERP_LIST_RUNLOCK()		lockmgr(&interp_list_lock, LK_RELEASE)

#define	INTERP_LIST_LOCK_INIT()		lockinit(&interp_list_lock, KMOD_NAME, 0, 0)
#define	INTERP_LIST_LOCK_DESTROY()	lockuninit(&interp_list_lock)

#define	INTERP_LIST_ASSERT_LOCKED()	KKASSERT(lockowned(&interp_list_lock))

/*
 * Populate the entry with the information about the interpreter.
 */
static int
imgact_binmisc_populate_interp(char *str, imgact_binmisc_entry_t *ibe, int flags)
{
	uint32_t len = 0, argc = 1;
	char *sp, *dp;

	/*
	 * Normalize interpreter string in place.  Strip leading/trailing
	 * whitespace and replace runs of whitespace between args with a
	 * single space.
	 */
	sp = str;
	dp = str;
	while (*sp == ' ' || *sp == '\t')
		sp++;
	if (*sp == '\0')
		return (EINVAL);

	while (*sp != '\0') {
		if (*sp == ' ' || *sp == '\t') {
			while (*sp == ' ' || *sp == '\t')
				sp++;
			if (*sp == '\0')
				break;
			*dp++ = ' ';
			len++;
			argc++;
		} else {
			*dp++ = *sp++;
			len++;
		}
	}
	*dp = '\0';
	len++;

	ibe->ibe_interpreter = kmalloc(len, M_BINMISC, M_WAITOK | M_ZERO);

	/* Populate all the ibe fields for the interpreter. */
	memcpy(ibe->ibe_interpreter, str, len);
	ibe->ibe_interp_argcnt = argc;
	ibe->ibe_interp_length = len;

	ibe->ibe_interpreter_vnode = NULL;
	bzero(&ibe->ibe_interpreter_nch, sizeof(ibe->ibe_interpreter_nch));
	if (flags & IBF_PRE_OPEN) {
		struct nlookupdata nd;
		struct vnode *vp = NULL;
		struct vattr_lite lva;
		int error;

		/*
		 * Extract the interpreter path (first token) and decode "##".
		 * Macros such as "#a" are not meaningful in the pre-opened
		 * path itself.
		 */
		sp = str;
		dp = str;
		while (*sp != '\0' && *sp != ' ') {
			if (*sp == '#') {
				sp++;
				if (*sp != ISM_POUND)
					return (EINVAL);
			}
			*dp++ = *sp++;
		}
		*dp = '\0';
		if (str[0] != '/')
			return (EINVAL);

		error = nlookup_init(&nd, str, UIO_SYSSPACE,
		    NLC_FOLLOW | NLC_SHAREDLOCK);
		if (error == 0)
			error = nlookup(&nd);
		if (error == 0) {
			error = cache_vget(&nd.nl_nch, nd.nl_cred,
			    LK_SHARED, &vp);
			KKASSERT(nd.nl_flags & NLC_NCPISLOCKED);
			nd.nl_flags &= ~NLC_NCPISLOCKED;
			cache_unlock(&nd.nl_nch);
		}
		if (error == 0) {
			error = VOP_GETATTR_LITE(vp, &lva);
			if (error == 0) {
				if ((vp->v_mount->mnt_flag & MNT_NOEXEC) ||
				    (nd.nl_nch.mount != NULL &&
				     (nd.nl_nch.mount->mnt_flag & MNT_NOEXEC)) ||
				    lva.va_type != VREG ||
				    (lva.va_mode & 0111) == 0) {
					error = EACCES;
				} else if (lva.va_mode & (VSUID | VSGID)) {
					error = EPERM;
				} else if (lva.va_size == 0) {
					error = ENOEXEC;
				} else {
					error = VOP_EACCESS(vp, VEXEC,
					    nd.nl_cred);
				}
			}
			vn_unlock(vp);
			if (error == 0) {
				ibe->ibe_interpreter_vnode = vp;
				cache_copy(&nd.nl_nch,
				    &ibe->ibe_interpreter_nch);
			} else {
				vrele(vp);
			}
		}
		nlookup_done(&nd);
		if (error != 0)
			return (error);
	}

	return (0);
}

/*
 * Free the allocated memory for a given list item.
 */
static void
imgact_binmisc_destroy_entry(imgact_binmisc_entry_t *ibe)
{
	if (!ibe)
		return;
	if (ibe->ibe_magic)
		kfree(ibe->ibe_magic, M_BINMISC);
	if (ibe->ibe_mask)
		kfree(ibe->ibe_mask, M_BINMISC);
	if (ibe->ibe_interpreter)
		kfree(ibe->ibe_interpreter, M_BINMISC);
	if (ibe->ibe_name)
		kfree(ibe->ibe_name, M_BINMISC);
	if (ibe->ibe_interpreter_vnode)
		vrele(ibe->ibe_interpreter_vnode);
	if (ibe->ibe_interpreter_nch.ncp != NULL)
		cache_drop(&ibe->ibe_interpreter_nch);
	kfree(ibe, M_BINMISC);
}

/*
 * Allocate memory and populate a new entry for the interpreter table.
 */
static int
imgact_binmisc_new_entry(ximgact_binmisc_entry_t *xbe, ssize_t interp_offset,
    int argv0_cnt, imgact_binmisc_entry_t **ibep)
{
	imgact_binmisc_entry_t *ibe;
	size_t namesz = min(strlen(xbe->xbe_name) + 1, IBE_NAME_MAX);
	int error;

	ibe = kmalloc(sizeof(*ibe), M_BINMISC, M_WAITOK | M_ZERO);

	ibe->ibe_name = kmalloc(namesz, M_BINMISC, M_WAITOK | M_ZERO);
	strlcpy(ibe->ibe_name, xbe->xbe_name, namesz);

	ibe->ibe_magic = kmalloc(xbe->xbe_msize, M_BINMISC, M_WAITOK | M_ZERO);
	memcpy(ibe->ibe_magic, xbe->xbe_magic, xbe->xbe_msize);

	ibe->ibe_mask = kmalloc(xbe->xbe_msize, M_BINMISC, M_WAITOK | M_ZERO);
	memcpy(ibe->ibe_mask, xbe->xbe_mask, xbe->xbe_msize);

	ibe->ibe_moffset = xbe->xbe_moffset;
	ibe->ibe_msize = xbe->xbe_msize;
	ibe->ibe_flags = xbe->xbe_flags;
	ibe->ibe_interp_offset = interp_offset;
	ibe->ibe_argv0_cnt = argv0_cnt;

	error = imgact_binmisc_populate_interp(xbe->xbe_interpreter, ibe,
	    xbe->xbe_flags);
	if (error != 0) {
		imgact_binmisc_destroy_entry(ibe);
		return (error);
	}

	*ibep = ibe;
	return (0);
}

/*
 * Find the interpreter in the list by the given name.  Return NULL if not
 * found.
 */
static imgact_binmisc_entry_t *
imgact_binmisc_find_entry(char *name)
{
	imgact_binmisc_entry_t *ibe;

	INTERP_LIST_ASSERT_LOCKED();

	SLIST_FOREACH(ibe, &interpreter_list, link) {
		if (strncmp(name, ibe->ibe_name, IBE_NAME_MAX) == 0)
			return (ibe);
	}

	return (NULL);
}

/*
 * Add the given interpreter if it doesn't already exist.  Return EEXIST
 * if the name already exists in the interpreter list.
 */
static int
imgact_binmisc_add_entry(ximgact_binmisc_entry_t *xbe)
{
	imgact_binmisc_entry_t *ibe;
	char *p;
	ssize_t interp_offset;
	int argv0_cnt, cnt, error;

	if (xbe->xbe_msize == 0 || xbe->xbe_msize > IBE_MAGIC_MAX)
		return (EINVAL);
	if (xbe->xbe_moffset > IBE_MATCH_MAX ||
	    xbe->xbe_msize > IBE_MATCH_MAX - xbe->xbe_moffset)
		return (EINVAL);

	for (cnt = 0; cnt < IBE_NAME_MAX && xbe->xbe_name[cnt] != '\0'; cnt++) {
		if (!isascii((int)xbe->xbe_name[cnt]))
			return (EINVAL);
	}
	if (cnt == 0 || cnt >= IBE_NAME_MAX)
		return (EINVAL);

	for (cnt = 0; cnt < IBE_INTERP_LEN_MAX && xbe->xbe_interpreter[cnt] != '\0';
	    cnt++) {
		if (!isascii((int)xbe->xbe_interpreter[cnt]))
			return (EINVAL);
	}
	if (cnt == 0 || cnt >= IBE_INTERP_LEN_MAX)
		return (EINVAL);

	/* Make sure we don't have any invalid #'s. */
	p = xbe->xbe_interpreter;
	interp_offset = 0;
	argv0_cnt = 0;
	while ((p = strchr(p, '#')) != NULL) {
		p++;
		switch (*p) {
		case ISM_POUND:
			/* "##" */
			p++;
			interp_offset--;
			break;
		case ISM_OLD_ARGV0:
			/* "#a" */
			p++;
			argv0_cnt++;
			break;
		case 0:
		default:
			/* Anything besides the above is invalid. */
			return (EINVAL);
		}
	}

	/*
	 * Preallocate a new entry. We do this without holding the
	 * lock to avoid lock-order problems if IBF_PRE_OPEN is set.
	 */
	error = imgact_binmisc_new_entry(xbe, interp_offset, argv0_cnt, &ibe);
	if (error != 0)
		return (error);

	INTERP_LIST_WLOCK();
	if (interp_list_entry_count >= IBE_MAX_ENTRIES) {
		INTERP_LIST_WUNLOCK();
		imgact_binmisc_destroy_entry(ibe);
		return (ENOSPC);
	}
	if (imgact_binmisc_find_entry(xbe->xbe_name) != NULL) {
		INTERP_LIST_WUNLOCK();
		imgact_binmisc_destroy_entry(ibe);
		return (EEXIST);
	}

	SLIST_INSERT_HEAD(&interpreter_list, ibe, link);
	atomic_store_int(&interp_list_entry_count, interp_list_entry_count + 1);
	INTERP_LIST_WUNLOCK();

	return (0);
}

/*
 * Remove the interpreter in the list with the given name. Return ENOENT
 * if not found.
 */
static int
imgact_binmisc_remove_entry(char *name)
{
	imgact_binmisc_entry_t *ibe;

	INTERP_LIST_WLOCK();
	if ((ibe = imgact_binmisc_find_entry(name)) == NULL) {
		INTERP_LIST_WUNLOCK();
		return (ENOENT);
	}
	SLIST_REMOVE(&interpreter_list, ibe, imgact_binmisc_entry, link);
	atomic_store_int(&interp_list_entry_count, interp_list_entry_count - 1);
	INTERP_LIST_WUNLOCK();

	imgact_binmisc_destroy_entry(ibe);

	return (0);
}

/*
 * Disable the interpreter in the list with the given name. Return ENOENT
 * if not found.
 */
static int
imgact_binmisc_disable_entry(char *name)
{
	imgact_binmisc_entry_t *ibe;

	INTERP_LIST_WLOCK();
	if ((ibe = imgact_binmisc_find_entry(name)) == NULL) {
		INTERP_LIST_WUNLOCK();
		return (ENOENT);
	}

	ibe->ibe_flags &= ~IBF_ENABLED;
	INTERP_LIST_WUNLOCK();

	return (0);
}

/*
 * Enable the interpreter in the list with the given name. Return ENOENT
 * if not found.
 */
static int
imgact_binmisc_enable_entry(char *name)
{
	imgact_binmisc_entry_t *ibe;

	INTERP_LIST_WLOCK();
	if ((ibe = imgact_binmisc_find_entry(name)) == NULL) {
		INTERP_LIST_WUNLOCK();
		return (ENOENT);
	}

	ibe->ibe_flags |= IBF_ENABLED;
	INTERP_LIST_WUNLOCK();

	return (0);
}

static int
imgact_binmisc_populate_xbe(ximgact_binmisc_entry_t *xbe,
    imgact_binmisc_entry_t *ibe)
{
	uint32_t i;

	INTERP_LIST_ASSERT_LOCKED();
	memset(xbe, 0, sizeof(*xbe));
	strlcpy(xbe->xbe_name, ibe->ibe_name, IBE_NAME_MAX);

	/* Copy interpreter string.  Replace NUL breaks with space. */
	memcpy(xbe->xbe_interpreter, ibe->ibe_interpreter,
	    ibe->ibe_interp_length);
	for (i = 0; i < (ibe->ibe_interp_length - 1); i++)
		if (xbe->xbe_interpreter[i] == '\0')
			xbe->xbe_interpreter[i] = ' ';

	memcpy(xbe->xbe_magic, ibe->ibe_magic, ibe->ibe_msize);
	memcpy(xbe->xbe_mask, ibe->ibe_mask, ibe->ibe_msize);
	xbe->xbe_version = IBE_VERSION;
	xbe->xbe_flags = ibe->ibe_flags;
	xbe->xbe_moffset = ibe->ibe_moffset;
	xbe->xbe_msize = ibe->ibe_msize;

	return (0);
}

/*
 * Retrieve the interpreter with the given name and populate the
 * ximgact_binmisc_entry structure.  Return ENOENT if not found.
 */
static int
imgact_binmisc_lookup_entry(char *name, ximgact_binmisc_entry_t *xbe)
{
	imgact_binmisc_entry_t *ibe;
	int error = 0;

	INTERP_LIST_RLOCK();
	if ((ibe = imgact_binmisc_find_entry(name)) == NULL) {
		INTERP_LIST_RUNLOCK();
		return (ENOENT);
	}

	error = imgact_binmisc_populate_xbe(xbe, ibe);
	INTERP_LIST_RUNLOCK();

	return (error);
}

/*
 * Get a snapshot of all the interpreter entries in the list.
 */
static int
imgact_binmisc_get_all_entries(struct sysctl_req *req)
{
	ximgact_binmisc_entry_t *xbe = NULL, *xbep;
	imgact_binmisc_entry_t *ibe;
	int error = 0, count, alloc_cnt = 0;

	for (;;) {
		INTERP_LIST_RLOCK();
		count = interp_list_entry_count;
		if (count == 0) {
			INTERP_LIST_RUNLOCK();
			if (xbe != NULL)
				kfree(xbe, M_BINMISC);
			return (0);
		}
		if (count <= alloc_cnt)
			break;
		INTERP_LIST_RUNLOCK();

		if (xbe != NULL)
			kfree(xbe, M_BINMISC);
		alloc_cnt = count;
		xbe = kmalloc(sizeof(*xbe) * alloc_cnt, M_BINMISC,
		    M_WAITOK | M_ZERO);
	}

	xbep = xbe;
	SLIST_FOREACH(ibe, &interpreter_list, link) {
		error = imgact_binmisc_populate_xbe(xbep++, ibe);
		if (error)
			break;
	}
	INTERP_LIST_RUNLOCK();

	if (!error)
		error = SYSCTL_OUT(req, xbe, sizeof(*xbe) * count);

	kfree(xbe, M_BINMISC);
	return (error);
}

/*
 * sysctl() handler for manipulating interpreter table.
 */
static int
sysctl_kern_binmisc(SYSCTL_HANDLER_ARGS)
{
	ximgact_binmisc_entry_t xbe;
	int error = 0, count;

	if (req->td != NULL) {
		switch (arg2) {
		case IBC_ADD:
		case IBC_REMOVE:
		case IBC_DISABLE:
		case IBC_ENABLE:
			error = caps_priv_check(req->td->td_ucred,
			    SYSCAP_RESTRICTEDROOT);
			if (error)
				return (error);
			break;
		}
	}

	if (arg2 != IBC_LIST) {
		if (req->newptr == NULL || req->newlen != sizeof(xbe))
			return (EINVAL);
	}

	switch (arg2) {
	case IBC_ADD:
		/* Add an entry. Limited to IBE_MAX_ENTRIES. */
		error = SYSCTL_IN(req, &xbe, sizeof(xbe));
		if (error)
			return (error);
		if (IBE_VERSION != xbe.xbe_version)
			return (EINVAL);
		if ((xbe.xbe_flags & ~IBF_VALID_UFLAGS) != 0)
			return (EINVAL);
		error = imgact_binmisc_add_entry(&xbe);
		break;

	case IBC_REMOVE:
		/* Remove an entry. */
		error = SYSCTL_IN(req, &xbe, sizeof(xbe));
		if (error)
			return (error);
		if (IBE_VERSION != xbe.xbe_version)
			return (EINVAL);
		error = imgact_binmisc_remove_entry(xbe.xbe_name);
		break;

	case IBC_DISABLE:
		/* Disable an entry. */
		error = SYSCTL_IN(req, &xbe, sizeof(xbe));
		if (error)
			return (error);
		if (IBE_VERSION != xbe.xbe_version)
			return (EINVAL);
		error = imgact_binmisc_disable_entry(xbe.xbe_name);
		break;

	case IBC_ENABLE:
		/* Enable an entry. */
		error = SYSCTL_IN(req, &xbe, sizeof(xbe));
		if (error)
			return (error);
		if (IBE_VERSION != xbe.xbe_version)
			return (EINVAL);
		error = imgact_binmisc_enable_entry(xbe.xbe_name);
		break;

	case IBC_LOOKUP:
		/* Lookup an entry. */
		error = SYSCTL_IN(req, &xbe, sizeof(xbe));
		if (error)
			return (error);
		if (IBE_VERSION != xbe.xbe_version)
			return (EINVAL);
		error = imgact_binmisc_lookup_entry(xbe.xbe_name, &xbe);
		if (!error)
			error = SYSCTL_OUT(req, &xbe, sizeof(xbe));
		break;

	case IBC_LIST:
		/* Return a snapshot of the interpreter list. */
		if (!req->oldptr) {
			/* No pointer then just return the list size. */
			INTERP_LIST_RLOCK();
			count = interp_list_entry_count;
			INTERP_LIST_RUNLOCK();
			error = SYSCTL_OUT(req, 0, count *
			    sizeof(ximgact_binmisc_entry_t));
			return (error);
		} else {
			if (!req->oldlen)
				return (EINVAL);
		}

		error = imgact_binmisc_get_all_entries(req);
		break;

	default:
		return (EINVAL);
	}

	return (error);
}

SYSCTL_NODE(_kern, OID_AUTO, binmisc, CTLFLAG_RW | CTLFLAG_NOLOCK, 0,
    "Image activator for miscellaneous binaries");

SYSCTL_PROC(_kern_binmisc, OID_AUTO, add,
    CTLFLAG_NOLOCK | CTLTYPE_STRUCT | CTLFLAG_WR, NULL, IBC_ADD,
    sysctl_kern_binmisc, "S,ximgact_binmisc_entry",
    "Add an activator entry");

SYSCTL_PROC(_kern_binmisc, OID_AUTO, remove,
    CTLFLAG_NOLOCK | CTLTYPE_STRUCT | CTLFLAG_WR, NULL, IBC_REMOVE,
    sysctl_kern_binmisc, "S,ximgact_binmisc_entry",
    "Remove an activator entry");

SYSCTL_PROC(_kern_binmisc, OID_AUTO, disable,
    CTLFLAG_NOLOCK | CTLTYPE_STRUCT | CTLFLAG_WR, NULL, IBC_DISABLE,
    sysctl_kern_binmisc, "S,ximgact_binmisc_entry",
    "Disable an activator entry");

SYSCTL_PROC(_kern_binmisc, OID_AUTO, enable,
    CTLFLAG_NOLOCK | CTLTYPE_STRUCT | CTLFLAG_WR, NULL, IBC_ENABLE,
    sysctl_kern_binmisc, "S,ximgact_binmisc_entry",
    "Enable an activator entry");

SYSCTL_PROC(_kern_binmisc, OID_AUTO, lookup,
    CTLFLAG_NOLOCK | CTLTYPE_STRUCT | CTLFLAG_RW | CTLFLAG_ANYBODY,
    NULL, IBC_LOOKUP, sysctl_kern_binmisc, "S,ximgact_binmisc_entry",
    "Lookup an activator entry");

SYSCTL_PROC(_kern_binmisc, OID_AUTO, list,
    CTLFLAG_NOLOCK | CTLTYPE_STRUCT | CTLFLAG_RD | CTLFLAG_ANYBODY,
    NULL, IBC_LIST, sysctl_kern_binmisc, "S,ximgact_binmisc_entry",
    "Get snapshot of all the activator entries");

static imgact_binmisc_entry_t *
imgact_binmisc_find_interpreter(const char *image_header, off_t filesize)
{
	imgact_binmisc_entry_t *ibe;
	const uint8_t *p;
	uint32_t i;
	size_t sz;

	INTERP_LIST_ASSERT_LOCKED();

	SLIST_FOREACH(ibe, &interpreter_list, link) {
		if (!(IBF_ENABLED & ibe->ibe_flags))
			continue;
		if (filesize < (off_t)(ibe->ibe_moffset + ibe->ibe_msize))
			continue;

		p = (const uint8_t *)image_header + ibe->ibe_moffset;
		sz = ibe->ibe_msize;
		if (IBF_USE_MASK & ibe->ibe_flags) {
			/* Compare using mask. */
			for (i = 0; i < sz; i++)
				if ((*p++ ^ ibe->ibe_magic[i]) &
				    ibe->ibe_mask[i])
					break;
		} else {
			for (i = 0; i < sz; i++)
				if (*p++ ^ ibe->ibe_magic[i])
					break;
		}
		if (i == ibe->ibe_msize)
			return (ibe);
	}
	return (NULL);
}

static int
imgact_binmisc_exec(struct image_params *imgp)
{
	const char *image_header = imgp->image_header;
	const char *fname = NULL;
	int error = 0;
	int argv0_cnt __unused = 0;
	ssize_t offset;
	size_t namelen;
	imgact_binmisc_entry_t *ibe;
	char *s, *d;

	if (atomic_load_int(&interp_list_entry_count) == 0)
		return (-1);

	namelen = 0;
	/* Do we have an interpreter for the given image header? */
	INTERP_LIST_RLOCK();
	if ((ibe = imgact_binmisc_find_interpreter(image_header,
	    imgp->lvap->va_size)) == NULL) {
		error = -1;
		goto done;
	}

	/* No interpreter nesting allowed. */
	if (imgp->interpreted & IMGACT_BINMISC) {
		error = ENOEXEC;
		goto done;
	}

	imgp->interpreted |= IMGACT_BINMISC;

	/*
	 * Don't bother with the overhead of checking fname if we're not
	 * using #a.  DragonFly's sys_fexecve() already sets args->fname
	 * to "/dev/fd/<fd>".
	 */
	if (ibe->ibe_argv0_cnt != 0) {
		fname = imgp->args->fname;
		namelen = strlen(fname);
	}

	/*
	 * We need to "push" the interpreter in the arg[] list.  To do this,
	 * we first shift all the other values in the `begin_argv' area to
	 * provide the exact amount of room for the values added.  Set up
	 * `offset' as the number of bytes to be added to the `begin_argv'
	 * area.  ibe_interp_offset is the fixed offset from macros present in
	 * the interpreter string.
	 */
	offset = (ssize_t)ibe->ibe_interp_length + ibe->ibe_interp_offset;

	/* Variable offset to be added from macros to the interpreter string. */
	KKASSERT(ibe->ibe_argv0_cnt == 0 || namelen > 0);
	offset += (ssize_t)ibe->ibe_argv0_cnt * ((ssize_t)namelen - 2);

	/* Make room for the interpreter. */
	error = exec_args_adjust_args(imgp->args, 0, offset);
	if (error != 0)
		goto done;

	/* Add the new argument(s) in the count. */
	imgp->args->argc += ibe->ibe_interp_argcnt;

	/*
	 * The original arg[] list has been shifted appropriately.  Copy in
	 * the interpreter path.
	 */
	s = ibe->ibe_interpreter;
	d = imgp->args->begin_argv;
	while (*s != '\0') {
		switch (*s) {
		case '#':
			/* Handle "#" in interpreter string. */
			s++;
			switch (*s) {
			case ISM_POUND:
				/* "##": Replace with a single '#' */
				*d++ = '#';
				break;
			case ISM_OLD_ARGV0:
				/* "#a": Replace with interpreted file's pathname (fname). */
				KKASSERT(ibe->ibe_argv0_cnt >= ++argv0_cnt);
				memcpy(d, fname, namelen);
				d += namelen;
				break;
			default:
				panic("invalid binmisc macro '%c'", *s);
			}
			break;
		case ' ':
			/* Replace space with NUL to separate arguments. */
			*d++ = '\0';
			break;
		default:
			*d++ = *s;
			break;
		}
		s++;
	}
	*d = '\0';

	/* Catch ibe->ibe_argv0_cnt counting more #a than we did. */
	KKASSERT(ibe->ibe_argv0_cnt == argv0_cnt);
	imgp->interpreter_name = imgp->args->begin_argv;
	if (ibe->ibe_interpreter_vnode != NULL) {
		imgp->interpreter_vp = ibe->ibe_interpreter_vnode;
		vref(imgp->interpreter_vp);
		cache_copy(&ibe->ibe_interpreter_nch, &imgp->interpreter_nch);
	}

done:
	INTERP_LIST_RUNLOCK();
	return (error);
}

static void
imgact_binmisc_init(void *arg __unused)
{
	INTERP_LIST_LOCK_INIT();
}

SYSINIT(imgact_binmisc, SI_SUB_EXEC, SI_ORDER_MIDDLE, imgact_binmisc_init,
    NULL);

/*
 * Tell kern_execve.c about it, with a little help from the linker.
 */
static struct execsw imgact_binmisc_execsw = {
	.ex_imgact = imgact_binmisc_exec,
	.ex_name = KMOD_NAME
};
EXEC_SET(imgact_binmisc, imgact_binmisc_execsw);
