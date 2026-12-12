/*
 * Copyright (c) 2026 The DragonFly Project.  All rights reserved.
 *
 * Anonymous memory descriptors.
 *
 * A provider hands the core a VM object and a table of operations.  The
 * core owns the struct file side: every descriptor opened on a shmfd uses
 * shmfd_fileops, which forwards to the provider under the shmfd lock and
 * implements the file offset, mmap and kqueue itself.  Once a shmfd is
 * revoked no new operation reaches the provider, and after revoke + release
 * no operation is still executing provider code.  Descriptors, knotes and
 * mappings that outlive the provider only touch memory owned here.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/event.h>
#include <sys/fcntl.h>
#include <sys/file.h>
#include <sys/file2.h>
#include <sys/filio.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/mman.h>
#include <sys/proc.h>
#include <sys/refcount.h>
#include <sys/shmfd.h>
#include <sys/stat.h>
#include <sys/uio.h>

#include <vm/pmap.h>
#include <vm/vm.h>
#include <vm/vm_extern.h>
#include <vm/vm_map.h>
#include <vm/vm_object.h>
#include <vm/vm_page.h>
#include <vm/vm_pager.h>
#include <vm/vm_param.h>

#include <machine/limits.h>

#define SHMFD_REVOKED	0x0001	/* no new operation reaches the provider */
#define SHMFD_RELEASED	0x0002	/* the provider reference is gone */

struct shmfd {
	struct lock		sh_lock;	/* ops shared, drain exclusive */
	const struct shmfd_ops	*sh_ops;
	void			*sh_arg;
	vm_object_t		sh_object;	/* reference owned by the shmfd */
	off_t			sh_map_size;
	volatile u_int		sh_refs;	/* provider + one per file */
	volatile u_int		sh_flags;
	struct kqinfo		sh_kq;
};

static MALLOC_DEFINE(M_SHMFD, "shmfd", "anonymous memory descriptors");

static int	shmfd_fo_read(struct file *, struct uio *, struct ucred *, int);
static int	shmfd_fo_write(struct file *, struct uio *, struct ucred *, int);
static int	shmfd_fo_ioctl(struct file *, u_long, caddr_t, struct ucred *,
		    struct sysmsg *);
static int	shmfd_fo_kqfilter(struct file *, struct knote *);
static int	shmfd_fo_stat(struct file *, struct stat *, struct ucred *);
static int	shmfd_fo_close(struct file *);
static int	shmfd_fo_seek(struct file *, off_t, int, off_t *);
static int	shmfd_fo_mmap(struct file *, vm_map_t, vm_offset_t *,
		    vm_size_t, vm_prot_t, vm_prot_t, int, vm_ooffset_t,
		    struct thread *);
static void	shmfd_filter_detach(struct knote *);
static int	shmfd_filter_event(struct knote *, long);

static struct fileops shmfd_fileops = {
	.fo_read = shmfd_fo_read,
	.fo_write = shmfd_fo_write,
	.fo_ioctl = shmfd_fo_ioctl,
	.fo_kqfilter = shmfd_fo_kqfilter,
	.fo_stat = shmfd_fo_stat,
	.fo_close = shmfd_fo_close,
	.fo_shutdown = badfo_shutdown,
	.fo_seek = shmfd_fo_seek,
	.fo_mmap = shmfd_fo_mmap
};

static struct filterops shmfd_filtops = {
	FILTEROP_ISFD | FILTEROP_MPSAFE, NULL, shmfd_filter_detach,
	shmfd_filter_event
};

static void
shmfd_drop(struct shmfd *sh)
{
	if (!refcount_release(&sh->sh_refs))
		return;
	KKASSERT(SLIST_EMPTY(&sh->sh_kq.ki_note));
	if ((sh->sh_flags & SHMFD_REVOKED) == 0 && sh->sh_ops->sh_free != NULL)
		sh->sh_ops->sh_free(sh->sh_arg);
	vm_object_deallocate(sh->sh_object);
	lockuninit(&sh->sh_lock);
	kfree(sh, M_SHMFD);
}

static const struct shmfd_ops shmfd_no_ops;

struct shmfd *
shmfd_create(const struct shmfd_ops *ops, void *arg, vm_object_t object,
    off_t map_size)
{
	struct shmfd *sh;
	vm_object_t pager;

	KKASSERT(object != NULL);
	if (map_size <= 0 || (map_size & PAGE_MASK))
		return (NULL);
	/* A provider-supplied view already has its own revocation scope. */
	if (object->type == OBJT_VIEW) {
		vm_object_hold_shared(object);
		if ((object->flags & OBJ_DEAD) || object->type != OBJT_VIEW ||
		    OFF_TO_IDX(map_size) > object->size) {
			vm_object_drop(object);
			return (NULL);
		}
		KKASSERT(!vm_view_is_closed(object));
		vm_object_reference_locked(object);
		vm_object_drop(object);
		pager = object;
	} else {
		pager = vm_view_create(object, 0, OFF_TO_IDX(map_size));
		if (pager == NULL)
			return (NULL);
	}

	sh = kmalloc(sizeof(*sh), M_SHMFD, M_WAITOK | M_ZERO);
	lockinit(&sh->sh_lock, "shmfd", 0, 0);
	sh->sh_ops = ops ? ops : &shmfd_no_ops;
	sh->sh_arg = arg;
	sh->sh_object = pager;
	sh->sh_map_size = map_size;
	refcount_init(&sh->sh_refs, 1);
	return (sh);
}

/*
 * Attach an allocated, unpublished file to the shmfd.  This neither
 * allocates nor sleeps, so a provider may call it under its own locks.
 */
int
shmfd_open(struct shmfd *sh, struct file *fp, int fflags)
{
	KKASSERT((sh->sh_flags & SHMFD_RELEASED) == 0);
	KKASSERT((fflags & (FREAD | FWRITE)) != 0);
	if (sh->sh_flags & SHMFD_REVOKED)
		return (ENXIO);
	refcount_acquire(&sh->sh_refs);
	fp->f_type = DTYPE_SHM;
	fp->f_flag = fflags;
	fp->f_ops = &shmfd_fileops;
	fp->f_data = sh;
	return (0);
}

void
shmfd_notify(struct shmfd *sh, long hint)
{
	KNOTE(&sh->sh_kq.ki_note, hint);
}

/*
 * Stop starting new operations.  Operations already executing, including
 * a caller that revokes from inside its own operation, run to completion;
 * shmfd_release() waits for them.  A view is revoked with the
 * shmfd: its mappings fault and its pager destructor runs before this
 * returns.  Knotes are woken to report EOF.
 */
void
shmfd_revoke(struct shmfd *sh)
{
	KKASSERT((sh->sh_flags & SHMFD_RELEASED) == 0);
	KASSERT((sh->sh_flags & SHMFD_REVOKED) == 0,
	    ("shmfd_revoke: %p already revoked", sh));
	atomic_set_int(&sh->sh_flags, SHMFD_REVOKED);
	vm_view_revoke(sh->sh_object);
	KNOTE(&sh->sh_kq.ki_note, 0);
}

/*
 * Drain provider callbacks only after revoke.  Otherwise files remain
 * live and an exclusive request would suppress non-blocking kqueue polls.
 * Do not release from a callback.  sh_free may run before we return.
 */
void
shmfd_release(struct shmfd *sh)
{
	KASSERT((sh->sh_flags & SHMFD_RELEASED) == 0,
	    ("shmfd_release: %p already released", sh));
	atomic_set_int(&sh->sh_flags, SHMFD_RELEASED);
	if (sh->sh_flags & SHMFD_REVOKED) {
		lockmgr(&sh->sh_lock, LK_EXCLUSIVE);
		lockmgr(&sh->sh_lock, LK_RELEASE);
	}
	shmfd_drop(sh);
}

static int
shmfd_enter(struct shmfd *sh)
{
	lockmgr(&sh->sh_lock, LK_SHARED);
	if (sh->sh_flags & SHMFD_REVOKED) {
		lockmgr(&sh->sh_lock, LK_RELEASE);
		return (ENXIO);
	}
	return (0);
}

static __inline void
shmfd_exit(struct shmfd *sh)
{
	lockmgr(&sh->sh_lock, LK_RELEASE);
}

static int
shmfd_fo_read(struct file *fp, struct uio *uio, struct ucred *cred, int flags)
{
	struct shmfd *sh = fp->f_data;
	int error;

	if ((error = shmfd_enter(sh)) != 0)
		return (error);
	if (sh->sh_ops->sh_read == NULL) {
		error = EOPNOTSUPP;
	} else if (flags & O_FOFFSET) {
		error = sh->sh_ops->sh_read(sh->sh_arg, uio, cred, flags);
	} else {
		uio->uio_offset = foffset_lock(fp);
		error = sh->sh_ops->sh_read(sh->sh_arg, uio, cred, flags);
		foffset_unlock(fp, uio->uio_offset);
	}
	shmfd_exit(sh);
	return (error);
}

static int
shmfd_fo_write(struct file *fp, struct uio *uio, struct ucred *cred, int flags)
{
	struct shmfd *sh = fp->f_data;
	int error;

	if ((error = shmfd_enter(sh)) != 0)
		return (error);
	if (sh->sh_ops->sh_write == NULL) {
		error = EOPNOTSUPP;
	} else if (flags & O_FOFFSET) {
		error = sh->sh_ops->sh_write(sh->sh_arg, uio, cred, flags);
	} else {
		uio->uio_offset = foffset_lock(fp);
		error = sh->sh_ops->sh_write(sh->sh_arg, uio, cred, flags);
		foffset_unlock(fp, uio->uio_offset);
	}
	shmfd_exit(sh);
	return (error);
}

static int
shmfd_fo_ioctl(struct file *fp, u_long cmd, caddr_t data, struct ucred *cred,
    struct sysmsg *msg)
{
	struct shmfd *sh = fp->f_data;
	int error;

	if ((error = shmfd_enter(sh)) != 0)
		return (error);
	switch (cmd) {
	case FIONBIO:
	case FIOASYNC:
		/* fcntl(F_SETFL) forwards these; there is no mode to change. */
		error = 0;
		break;
	default:
		if (sh->sh_ops->sh_ioctl == NULL)
			error = ENOTTY;
		else
			error = sh->sh_ops->sh_ioctl(sh->sh_arg, cmd, data,
			    cred, msg);
		break;
	}
	shmfd_exit(sh);
	return (error);
}

static int
shmfd_stat_locked(struct shmfd *sh, struct stat *sb, struct ucred *cred)
{
	bzero(sb, sizeof(*sb));
	sb->st_mode = S_IFREG;
	sb->st_size = sh->sh_map_size;
	sb->st_blksize = PAGE_SIZE;
	if (sh->sh_ops->sh_stat == NULL)
		return (0);
	return (sh->sh_ops->sh_stat(sh->sh_arg, sb, cred));
}

static int
shmfd_fo_stat(struct file *fp, struct stat *sb, struct ucred *cred)
{
	struct shmfd *sh = fp->f_data;
	int error;

	if ((error = shmfd_enter(sh)) != 0)
		return (error);
	error = shmfd_stat_locked(sh, sb, cred);
	shmfd_exit(sh);
	return (error);
}

static int
shmfd_fo_seek(struct file *fp, off_t offset, int whence, off_t *res)
{
	struct shmfd *sh = fp->f_data;
	struct stat sb;
	off_t base;
	off_t new_offset;
	int error;

	if ((error = shmfd_enter(sh)) != 0)
		return (error);
	base = foffset_lock(fp);
	new_offset = base;
	switch (whence) {
	case L_SET:
		base = 0;
		break;
	case L_INCR:
		break;
	case L_XTND:
		error = shmfd_stat_locked(sh, &sb, fp->f_cred);
		base = sb.st_size;
		break;
	default:
		error = EINVAL;
		break;
	}
	if (error == 0) {
		if ((offset > 0 && base > OFF_MAX - offset) ||
		    (offset < 0 && base < OFF_MIN - offset))
			error = EOVERFLOW;
		else if (base + offset < 0)
			error = EINVAL;
		else
			new_offset = base + offset;
	}
	foffset_unlock(fp, new_offset);
	shmfd_exit(sh);
	if (error == 0)
		*res = new_offset;
	return (error);
}

/*
 * Final close of one file.  sh_close runs under the shared lock like any
 * other operation, so release after revoke also waits for it.
 */
static int
shmfd_fo_close(struct file *fp)
{
	struct shmfd *sh = fp->f_data;

	lockmgr(&sh->sh_lock, LK_SHARED);
	if ((sh->sh_flags & SHMFD_REVOKED) == 0 && sh->sh_ops->sh_close != NULL)
		sh->sh_ops->sh_close(sh->sh_arg);
	lockmgr(&sh->sh_lock, LK_RELEASE);
	fp->f_data = NULL;
	fp->f_ops = &badfileops;
	shmfd_drop(sh);
	return (0);
}

/*
 * Knotes live on the shmfd's own list and use core filter operations, so
 * a knote that outlives the provider never calls into it.
 */
static int
shmfd_fo_kqfilter(struct file *fp, struct knote *kn)
{
	struct shmfd *sh = fp->f_data;
	int error;

	if (kn->kn_filter != EVFILT_READ && kn->kn_filter != EVFILT_WRITE)
		return (EOPNOTSUPP);
	if ((error = shmfd_enter(sh)) != 0)
		return (error);
	if (sh->sh_ops->sh_poll == NULL) {
		error = EOPNOTSUPP;
	} else {
		kn->kn_fop = &shmfd_filtops;
		kn->kn_hook = (caddr_t)sh;
		knote_insert(&sh->sh_kq.ki_note, kn);
	}
	shmfd_exit(sh);
	return (error);
}

static void
shmfd_filter_detach(struct knote *kn)
{
	struct shmfd *sh = (struct shmfd *)kn->kn_hook;

	knote_remove(&sh->sh_kq.ki_note, kn);
}

/* Must not sleep: a busy lock means "not ready now", not "wait". */
static int
shmfd_filter_event(struct knote *kn, long hint __unused)
{
	struct shmfd *sh = (struct shmfd *)kn->kn_hook;
	intptr_t data;
	int ready;

	if (sh->sh_flags & SHMFD_REVOKED) {
		kn->kn_flags |= EV_EOF;
		return (1);
	}
	if (lockmgr(&sh->sh_lock, LK_SHARED | LK_NOWAIT) != 0)
		return (0);
	if (sh->sh_flags & SHMFD_REVOKED) {
		kn->kn_flags |= EV_EOF;
		ready = 1;
	} else {
		data = 0;
		ready = sh->sh_ops->sh_poll(sh->sh_arg, kn->kn_filter, &data);
		kn->kn_data = data;
	}
	lockmgr(&sh->sh_lock, LK_RELEASE);
	return (ready != 0);
}

/* Only shared mappings of the exported range are supported. */
static int
shmfd_fo_mmap(struct file *fp, vm_map_t map, vm_offset_t *addr,
    vm_size_t size, vm_prot_t prot, vm_prot_t maxprot_limit, int flags,
    vm_ooffset_t foff, struct thread *td __unused)
{
	struct shmfd *sh = fp->f_data;
	vm_prot_t maxprot;
	int error;

	if ((flags & MAP_SHARED) == 0 ||
	    (flags & (MAP_PRIVATE | MAP_COPY | MAP_STACK | MAP_VPAGETABLE)) ||
	    foff < 0 || (foff & PAGE_MASK) || size == 0 ||
	    foff > sh->sh_map_size || size > sh->sh_map_size - foff)
		return (EINVAL);
	if ((error = shmfd_enter(sh)) != 0)
		return (error);
	maxprot = VM_PROT_NONE;
	if (fp->f_flag & FREAD)
		maxprot |= VM_PROT_READ | VM_PROT_EXECUTE;
	if (fp->f_flag & FWRITE)
		maxprot |= VM_PROT_WRITE;
	maxprot &= maxprot_limit;
	if ((prot & maxprot) != prot)
		error = EACCES;
	else
		error = vm_mmap_object(map, addr, size, prot, maxprot, flags,
		    sh->sh_object, foff);
	shmfd_exit(sh);
	return (error);
}
