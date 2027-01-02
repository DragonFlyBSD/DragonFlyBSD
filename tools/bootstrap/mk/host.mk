# Use DragonFly's native object and program rules for stage-zero tools.
BOOTSTRAP:=	${.PARSEDIR:H}
SRCTOP:=	${BOOTSTRAP:H:H}
MTREE=		${SRCTOP}/usr.sbin/mtree
NOOBJ=		yes
.MAKE.MODE=	meta nofilemon curdirok=yes missing-meta=yes

.include "compat.mk"

PROGS=		mtree install crunchide
CFLAGS+=	-MMD -MP
.if ${.MAKE.OS} == "Linux"
.include "linux.mk"
CFLAGS+=	${LINUX_CFLAGS}
LDADD_linux=	-lbsd -lmd
LDADD_crunchide= -lbsd
.endif

# Directory staging needs no crypto digests.
SRCS_mtree=	compare.c crc.c create.c excludes.c misc.c mtree.c spec.c \
		verify.c specspec.c only.c pack_dev.c stat_flags.c
CFLAGS_mtree=	${accounts_FLAGS} -DNO_MD5 -DNO_SHA -DNO_RMD160
LDADD_mtree=	${LIBDFCOMPAT} ${LDADD_linux} -lutil

.PATH: ${SRCTOP}/usr.bin/xinstall
SRCS_install=	xinstall.c
CFLAGS_install=	${accounts_FLAGS}
# Parse target flags even when the host cannot store them.
OBJS_install+=	stat_flags.no
FLAGS_GROUPS+=	fileflags
fileflags_FLAGS_FILES=	stat_flags.c
fileflags_FLAGS= -DHAVE_STRUCT_STAT_ST_FLAGS=1
.if ${.MAKE.OS} == "Linux"
fileflags_FLAGS+= -include ${_linux_compat}/flags.h
.else
fileflags_FLAGS+= -DUF_XLINK=0x00000100
.endif
stat_flags.no xinstall.no: ${.PARSEDIR}/host.mk
LDADD_install=	${LIBDFCOMPAT} ${LDADD_linux}
mtree.nx install.nx: ${LIBDFCOMPAT}

.PATH: ${SRCTOP}/usr.bin/crunch/crunchide
SRCS_crunchide=	crunchide.c exec_elf64.c
CFLAGS_crunchide= -I. -DELFSIZE=64 -DNLIST_ELF64 -include ${BOOTSTRAP}/compat/elf.h

.for prog in ${PROGS}
../bin/${prog}: ${prog}.nx
	cp ${.ALLSRC} ${.TARGET}
all: ../bin/${prog}
.endfor

.include <bsd.hostprog.mk>

.for file in ${SRCS:R}
.sinclude "${file}.d"
.endfor
