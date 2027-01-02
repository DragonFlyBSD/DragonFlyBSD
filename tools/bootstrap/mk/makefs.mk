BOOTSTRAP:=	${.PARSEDIR:H}
SRCTOP:=	${BOOTSTRAP:H:H}
MAKEFS=		${SRCTOP}/usr.sbin/makefs
MTREE=		${SRCTOP}/usr.sbin/mtree
COMPAT=		${BOOTSTRAP}/compat
NOOBJ=		yes
.MAKE.MODE=	meta nofilemon curdirok=yes missing-meta=yes

.PATH: ${MAKEFS} ${MAKEFS}/ffs ${SRCTOP}/sys/vfs/ufs ${MTREE}
.PATH: ${SRCTOP}/lib/libutil ${SRCTOP}/lib/libc/stdlib
PROG=		makefs
SRCS=		makefs.c walk.c ffs.c efun.c strsuftoll.c \
		misc.c pack_dev.c spec.c stat_flags.c
.include "${MAKEFS}/ffs/Makefile.inc"

.PATH: ${MAKEFS}/msdos ${SRCTOP}/sbin/newfs_msdos
SRCS+=		msdos.c mkfs_msdos.c msdosfs_vfsops.c msdosfs_vnops.c \
		msdosfs_fat.c msdosfs_denode.c msdosfs_lookup.c msdosfs_conv.c
CFLAGS+=	-DMAKEFS -DFFS_MSDOS_ONLY -I${SRCTOP}/sbin/newfs_msdos

CFLAGS+=	-D__DragonFly__ -DBOOTSTRAPPING \
		-I${MAKEFS} -I${MTREE} -I${COMPAT}/makefs \
		-include ${COMPAT}/pwcache.h \
		-include ${COMPAT}/btools.h -include ${COMPAT}/makefs/libutil.h \
		-DHAVE_NBTOOL_CONFIG_H=0 -DHAVE_NETDB_H=1 \
		-DHAVE_STRUCT_STAT_BIRTHTIME=0 \
		-DHAVE_STRUCT_STAT_ST_MTIMENSEC=0 -DHAVE_STRUCT_STATVFS_F_IOSIZE=0 \
		-MMD -MP
LDADD=		${LIBDFCOMPAT} -lutil

.if ${.MAKE.OS} == "Linux"
.include "linux.mk"
CFLAGS+=	${LINUX_CFLAGS} -DSIGINFO=SIGUSR1 -include ${_linux_compat}/flags.h
LDADD+=		-lbsd -lmd
.else
CFLAGS+=	-DHAVE_STRUCT_STAT_ST_FLAGS=1
.endif

makefs.nx: ${LIBDFCOMPAT}
../bin/makefs: makefs.nx
	cp ${.ALLSRC} ${.TARGET}
all: ../bin/makefs
.include <bsd.hostprog.mk>
.for file in ${SRCS:R}
.sinclude "${file}.d"
.endfor
