# Build only the disk layout helper requested by the image target.
BOOTSTRAP:=	${.PARSEDIR:H}
NOOBJ=		yes
.MAKE.MODE=	meta nofilemon curdirok=yes missing-meta=yes
.PATH: ${BOOTSTRAP}/image
PROG=		${BOOTPROG}
SRCS=		${PROG}.c
CFLAGS+=	-MMD -MP -fno-strict-aliasing
.if ${.MAKE.OS} != "DragonFly"
CFLAGS+=	-I${BOOTSTRAP}/compat/makefs -I${BOOTSTRAP}/compat
.endif
.if ${.MAKE.OS} == "Linux"
.include "linux.mk"
CFLAGS+=	${LINUX_CFLAGS}
.endif
.if ${PROG} == "uefi-boot"
LDADD+=		-lz
.endif
.include <bsd.hostprog.mk>
.sinclude "${PROG}.d"
