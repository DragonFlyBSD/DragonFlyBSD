PROG=	bsdunzip
SRCS=	bsdunzip.c cmdline.c
SRCS+=	lafe_err.c passphrase.c

DPADD=	${LIBARCHIVE}
LDADD=	-larchive

CONTRIBDIR=	${.CURDIR}/../../contrib/libarchive/unzip
.PATH:	${CONTRIBDIR} ${CONTRIBDIR}/../libarchive_fe

CFLAGS+=	-DHAVE_CONFIG_H -DHAVE_FNMATCH=1
CFLAGS+=	-I${.CURDIR}/../../lib/libarchive
CFLAGS+=	-I${CONTRIBDIR}
CFLAGS+=	-I${CONTRIBDIR}/../libarchive -I${CONTRIBDIR}/../libarchive_fe

SYMLINKS=	bsdunzip ${BINDIR}/unzip
MLINKS=		bsdunzip.1 unzip.1

.include <bsd.prog.mk>
