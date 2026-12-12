/*
 * Copyright (c) 2026 The DragonFly Project.  All rights reserved.
 */

#ifndef _SYS_SHMFD_H_
#define _SYS_SHMFD_H_

#include <sys/types.h>

#ifdef _KERNEL

#include <vm/vm.h>

struct file;
struct stat;
struct sysmsg;
struct ucred;
struct uio;

/*
 * A revocable memory export.  The core allocates and reference counts
 * each shmfd, owns the file operations of every descriptor opened on it,
 * and forwards them to the provider through struct shmfd_ops.
 */
struct shmfd;

/*
 * The core holds the shared lock for operations except final sh_free.
 * Revoke stops new operations.  Release after revoke drains callbacks.
 * Without revoke, files continue to use the provider until final close.
 * A NULL ops table exports memory without provider callbacks.
 */
struct shmfd_ops {
	int	(*sh_read)(void *arg, struct uio *, struct ucred *, int flags);
	int	(*sh_write)(void *arg, struct uio *, struct ucred *, int flags);
	int	(*sh_ioctl)(void *arg, u_long cmd, caddr_t data,
		    struct ucred *, struct sysmsg *);
	int	(*sh_stat)(void *arg, struct stat *, struct ucred *);
	/* Nonblocking readiness for EVFILT_READ/EVFILT_WRITE; must not sleep. */
	int	(*sh_poll)(void *arg, short filter, intptr_t *data);
	/* Final release of one struct file; not called once revoked. */
	void	(*sh_close)(void *arg);
	/* Last reference dropped; called once, never after a revoke. */
	void	(*sh_free)(void *arg);
};

struct shmfd *shmfd_create(const struct shmfd_ops *ops, void *arg,
	    vm_object_t object, off_t map_size);
int	shmfd_open(struct shmfd *, struct file *fp, int fflags);
void	shmfd_notify(struct shmfd *, long hint);
void	shmfd_revoke(struct shmfd *);
void	shmfd_release(struct shmfd *);

#endif /* _KERNEL */

#endif /* _SYS_SHMFD_H_ */
