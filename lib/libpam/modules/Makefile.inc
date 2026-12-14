# Maintain MODULE_SHLIB_MAJOR version separately from openpam
# It was determined this way: !=grep -w LIB_MAJ ${LIBPAMDIR}/config.h | awk '{print $$3}'
# However, it needs to be bumped, so the makefile controls it now.

LIBPAMDIR=	${.CURDIR}/../../libpam

MODULE_SHLIB_MAJOR=	3
SHLIB_NAME=	${LIB}.so.${MODULE_SHLIB_MAJOR}
SHLIB_MAJOR=	${MODULE_SHLIB_MAJOR}
NOINSTALLLIB=	yes
NOPROFILE=	yes

TARGET_LIBDIR=		${LIBDIR}/security
TARGET_SHLIBDIR=	${LIBDIR}/security

CFLAGS+=	-I${LIBPAMDIR}
LDADD+=	-lpam
# XXX workaround for recursive depends
DPADD+= ${LIBPAM:M*libpam.a:R:S/$/.so/}

OPENPAM_DIR=	${.CURDIR}/../../../../contrib/openpam

.include "../Makefile.inc"
