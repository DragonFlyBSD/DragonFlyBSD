/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2014 Dmitry Chagin <dchagin@FreeBSD.org>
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
#include <sys/event.h>
#include <sys/eventfd.h>
#include <sys/errno.h>
#include <sys/fcntl.h>
#include <sys/file.h>
#include <sys/filedesc.h>
#include <sys/filio.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/proc.h>
#include <sys/refcount.h>
#include <sys/stat.h>
#include <sys/stdint.h>
#include <sys/sysmsg.h>
#include <sys/uio.h>

#include <sys/spinlock2.h>

_Static_assert(EFD_CLOEXEC == O_CLOEXEC, "Mismatched EFD_CLOEXEC");
_Static_assert(EFD_NONBLOCK == O_NONBLOCK, "Mismatched EFD_NONBLOCK");

static MALLOC_DEFINE(M_EVENTFD, "eventfd", "eventfd structures");

static int	eventfd_read(struct file *, struct uio *, struct ucred *, int);
static int	eventfd_write(struct file *, struct uio *, struct ucred *, int);
static int	eventfd_ioctl(struct file *, u_long, caddr_t, struct ucred *,
		    struct sysmsg *);
static int	eventfd_kqfilter(struct file *, struct knote *);
static int	eventfd_stat(struct file *, struct stat *, struct ucred *);
static int	eventfd_close(struct file *);

static struct fileops eventfdops = {
	.fo_read = eventfd_read,
	.fo_write = eventfd_write,
	.fo_ioctl = eventfd_ioctl,
	.fo_kqfilter = eventfd_kqfilter,
	.fo_stat = eventfd_stat,
	.fo_close = eventfd_close,
	.fo_shutdown = nofo_shutdown,
	.fo_seek = badfo_seek
};

static void	filt_eventfddetach(struct knote *kn);
static int	filt_eventfdread(struct knote *kn, long hint);
static int	filt_eventfdwrite(struct knote *kn, long hint);

static struct filterops eventfd_rfiltops = {
	.f_flags = FILTEROP_ISFD | FILTEROP_MPSAFE,
	.f_detach = filt_eventfddetach,
	.f_event = filt_eventfdread,
};

static struct filterops eventfd_wfiltops = {
	.f_flags = FILTEROP_ISFD | FILTEROP_MPSAFE,
	.f_detach = filt_eventfddetach,
	.f_event = filt_eventfdwrite,
};

struct eventfd {
	eventfd_t	efd_count;
	uint32_t	efd_flags;
	unsigned int	efd_refcount;
	struct klist	efd_klist;
	const struct eventfd_ops *efd_ops;
	void		*efd_arg;
};

int
sys_eventfd(struct sysmsg *sysmsg, const struct eventfd_args *uap)
{
	struct thread *td = curthread;
	struct filedesc *fdp = td->td_proc->p_fd;
	struct file *fp;
	int error, fd;

	if (uap->flags & ~(EFD_SEMAPHORE | EFD_NONBLOCK | EFD_CLOEXEC))
		return (EINVAL);
	error = falloc(td->td_lwp, &fp, &fd);
	if (error)
		return (error);
	error = eventfd_create_file(td, fp, uap->initval, uap->flags,
	    NULL, NULL);
	if (error) {
		fsetfd(fdp, NULL, fd);
	} else {
		if (uap->flags & EFD_CLOEXEC) {
			spin_lock(&fdp->fd_spin);
			fdp->fd_files[fd].fileflags |= UF_EXCLOSE;
			spin_unlock(&fdp->fd_spin);
		}
		fsetfd(fdp, fp, fd);
		sysmsg->sysmsg_result = fd;
	}
	fdrop(fp);
	return (error);
}

/* The caller validates flags and publishes the initialized file. */
int
eventfd_create_file(struct thread *td, struct file *fp, uint32_t initval,
    int flags, const struct eventfd_ops *ops, void *arg)
{
	struct eventfd *efd;
	int fflags;

	if (ops != NULL && (ops->callback == NULL || initval != 0 ||
	    (flags & EFD_SEMAPHORE) != 0))
		return (EINVAL);

	efd = kmalloc(sizeof(*efd), M_EVENTFD, M_WAITOK | M_NULLOK | M_ZERO);
	if (efd == NULL)
		return (ENOMEM);
	efd->efd_flags = flags & EFD_SEMAPHORE;
	efd->efd_count = initval;
	efd->efd_ops = ops;
	efd->efd_arg = arg;
	SLIST_INIT(&efd->efd_klist);
	refcount_init(&efd->efd_refcount, 1);

	fflags = FWRITE;
	if (ops == NULL)
		fflags |= FREAD;
	if ((flags & EFD_NONBLOCK) != 0)
		fflags |= FNONBLOCK;
	fp->f_type = DTYPE_EVENTFD;
	fp->f_flag = fflags;
	fp->f_data = efd;
	fp->f_ops = &eventfdops;

	return (0);
}

struct eventfd *
eventfd_get(struct file *fp)
{
	struct eventfd *efd;

	if (fp->f_data == NULL || fp->f_ops != &eventfdops)
		return (NULL);

	efd = fp->f_data;
	if (efd->efd_ops != NULL)
		return (NULL);
	refcount_acquire(&efd->efd_refcount);

	return (efd);
}

void
eventfd_put(struct eventfd *efd)
{
	if (!refcount_release(&efd->efd_refcount))
		return;

	KKASSERT(SLIST_EMPTY(&efd->efd_klist));
	if (efd->efd_ops != NULL && efd->efd_ops->release != NULL)
		efd->efd_ops->release(efd->efd_arg);
	kfree(efd, M_EVENTFD);
}

static void
eventfd_wakeup(struct eventfd *efd)
{
	wakeup(&efd->efd_count);
	KNOTE(&efd->efd_klist, 0);
}

void
eventfd_signal(struct eventfd *efd)
{
	eventfd_t count;

	count = atomic_load_64(&efd->efd_count);
	while (count != UINT64_MAX &&
	    !atomic_fcmpset_64(&efd->efd_count, &count, count + 1))
		;
	eventfd_wakeup(efd);
}

static int
eventfd_close(struct file *fp)
{
	struct eventfd *efd;

	efd = fp->f_data;
	eventfd_put(efd);
	return (0);
}

static int
eventfd_nonblock(struct file *fp, int flags)
{
	if (flags & O_FBLOCKING)
		return (0);
	return ((flags & O_FNONBLOCKING) || (fp->f_flag & FNONBLOCK));
}

static int
eventfd_read(struct file *fp, struct uio *uio, struct ucred *active_cred,
    int flags)
{
	struct eventfd *efd;
	eventfd_t count;
	int error;

	if (uio->uio_resid < sizeof(eventfd_t))
		return (EINVAL);

	efd = fp->f_data;
	for (;;) {
		count = atomic_load_64(&efd->efd_count);
		if (count == 0) {
			if (eventfd_nonblock(fp, flags))
				return (EAGAIN);
			/* Queue first, then recheck after a memory barrier. */
			tsleep_interlock(&efd->efd_count, PCATCH);
			if (atomic_fetchadd_64(&efd->efd_count, 0) != 0)
				continue;
			error = tsleep(&efd->efd_count, PCATCH | PINTERLOCKED,
			    "efdrd", 0);
			if (error)
				return (error);
		} else if (efd->efd_flags & EFD_SEMAPHORE) {
			if (atomic_cmpset_64(&efd->efd_count, count,
			    count - 1)) {
				count = 1;
				break;
			}
		} else {
			count = atomic_swap_64(&efd->efd_count, 0);
			if (count != 0)
				break;
		}
	}
	eventfd_wakeup(efd);
	return (uiomove((caddr_t)&count, sizeof(count), uio));
}

static int
eventfd_write(struct file *fp, struct uio *uio, struct ucred *active_cred,
    int flags)
{
	struct eventfd *efd;
	eventfd_t count, value;
	size_t resid = uio->uio_resid;
	int error;

	if (resid < sizeof(eventfd_t))
		return (EINVAL);

	error = uiomove((caddr_t)&count, sizeof(eventfd_t), uio);
	if (error != 0)
		goto fail;
	if (count == UINT64_MAX) {
		error = EINVAL;
		goto fail;
	}

	/* Callback descriptors always have a zero count. */
	efd = fp->f_data;
	if (efd->efd_ops != NULL) {
		if (count != 0)
			efd->efd_ops->callback(efd->efd_arg, count);
		return (0);
	}

	for (;;) {
		value = atomic_load_64(&efd->efd_count);
		if (UINT64_MAX - value > count) {
			if (count == 0)
				return (0);
			if (atomic_cmpset_64(&efd->efd_count, value,
			    value + count))
				break;
			continue;
		}
		if (eventfd_nonblock(fp, flags)) {
			error = EAGAIN;
			goto fail;
		}
		tsleep_interlock(&efd->efd_count, PCATCH);
		value = atomic_fetchadd_64(&efd->efd_count, 0);
		if (UINT64_MAX - value > count)
			continue;
		error = tsleep(&efd->efd_count, PCATCH | PINTERLOCKED,
		    "efdwr", 0);
		if (error)
			goto fail;
	}
	eventfd_wakeup(efd);
	return (0);

fail:
	/* dofilewrite treats a partial transfer as success on interruption. */
	uio->uio_resid = resid;
	return (error);
}

static int
eventfd_kqfilter(struct file *fp, struct knote *kn)
{
	struct eventfd *efd = fp->f_data;

	switch (kn->kn_filter) {
	case EVFILT_READ:
		kn->kn_fop = &eventfd_rfiltops;
		break;
	case EVFILT_WRITE:
		kn->kn_fop = &eventfd_wfiltops;
		break;
	default:
		return (EOPNOTSUPP);
	}

	knote_insert(&efd->efd_klist, kn);

	return (0);
}

static void
filt_eventfddetach(struct knote *kn)
{
	struct eventfd *efd = kn->kn_fp->f_data;

	knote_remove(&efd->efd_klist, kn);
}

static int
filt_eventfdread(struct knote *kn, long hint)
{
	struct eventfd *efd = kn->kn_fp->f_data;
	eventfd_t count;

	count = atomic_load_64(&efd->efd_count);
	kn->kn_data = (int64_t)count;
	return (count > 0 && (kn->kn_sfflags & NOTE_HUPONLY) == 0);
}

static int
filt_eventfdwrite(struct knote *kn, long hint)
{
	struct eventfd *efd = kn->kn_fp->f_data;
	eventfd_t count;

	count = atomic_load_64(&efd->efd_count);
	kn->kn_data = count < UINT64_MAX - 1 ?
	    (int64_t)(UINT64_MAX - 1 - count) : 0;
	return (count < UINT64_MAX - 1);
}

static int
eventfd_ioctl(struct file *fp, u_long cmd, caddr_t data,
    struct ucred *active_cred, struct sysmsg *msg)
{
	switch (cmd) {
	case FIONBIO:
	case FIOASYNC:
		return (0);
	}

	return (ENOTTY);
}

static int
eventfd_stat(struct file *fp, struct stat *st, struct ucred *active_cred)
{
	bzero((void *)st, sizeof *st);
	st->st_mode = S_IFIFO;
	return (0);
}
