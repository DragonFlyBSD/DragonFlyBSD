/* dragonfly */

#ifndef CONFIG_H
#define CONFIG_H

#ifndef	SYSCONFDIR
#define	SYSCONFDIR		"/etc"
#define	SBINDIR			"/sbin"
#define	LIBDIR			"/lib"
#define	LIBEXECDIR		"/usr/libexec"
#define	DBDIR			"/var/db/dhcpcd"
#define	RUNDIR			"/var/run/dhcpcd"
#endif
#ifndef PRIVSEP_USER
#define PRIVSEP_USER		 "_dhcp"
#endif
#define	HAVE_IFAM_ADDRFLAGS
#define	HAVE_IFADDRS_ADDRFLAGS
#include			"compat/memset_explicit.h"
#define	HAVE_EXPLICIT_BZERO
#define	HAVE_MEMSET_S
#define	HAVE_OPEN_MEMSTREAM
#ifndef PIDFILE_H
#include			"compat/pidfile.h"
#endif
#define HAVE_SETPROCTITLE
#include			"compat/strtoi.h"
#define	consttime_memequal	!timingsafe_bcmp
#define	HAVE_REALLOCARRAY
#ifdef	USE_PRIVATECRYPTO
#define	HAVE_MD5_H
#define	SHA2_H			<openssl/sha.h>
#else
#include			"compat/crypt/md5.h"
#include			"compat/crypt/sha256.h"
#endif
#include			"compat/crypt/hmac.h"

#endif /*CONFIG_H*/
