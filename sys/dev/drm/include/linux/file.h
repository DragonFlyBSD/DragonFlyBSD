/*
 * Copyright (c) 2018-2020 François Tigeot <ftigeot@wolfpond.org>
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice unmodified, this list of conditions, and the following
 *    disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef _LINUX_FILE_H_
#define _LINUX_FILE_H_

#include <linux/compiler.h>
#include <linux/types.h>
#include <linux/posix_types.h>

#ifdef __DragonFly__
#include <sys/filedesc.h>
#include <sys/file.h>
#include <sys/proc.h>
#endif

static inline int
get_unused_fd_flags(unsigned flags)
{
	struct proc *p = curthread->td_lwp->lwp_proc;
	int error;
	int fd;

	error = fdalloc(p, 0, &fd);
	if (error)
		return -error;

	/*
	 * The descriptor is not yet visible to userland, so the flag can be
	 * set without the filedesc lock, as socket() does.
	 */
	if (flags & O_CLOEXEC)
		p->p_fd->fd_files[fd].fileflags |= UF_EXCLOSE;

	return fd;
}

/*
 * Consumes the caller's reference on file.
 */
static inline void
fd_install(unsigned int fd, struct file *file)
{
	struct filedesc *fdp = curthread->td_lwp->lwp_proc->p_fd;

	/* fsetfd() installs the file pointer and adds a ref. */
	fsetfd(fdp, file, fd);
	fdrop(file);
}

static inline void
fput(struct file *file)
{
	fdrop(file);
}

static inline void
put_unused_fd(unsigned int fd)
{
	struct filedesc *fdp = curthread->td_lwp->lwp_proc->p_fd;

	fsetfd(fdp, NULL, fd);
}

#endif	/* _LINUX_FILE_H_ */
