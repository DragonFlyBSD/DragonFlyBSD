PROG=	xzdec

LINKS=	${BINDIR}/xzdec ${BINDIR}/lzdec
MLINKS=	xzdec.1 lzdec.1

XZDIR=	${.CURDIR}/../../contrib/xz/src

.PATH: ${XZDIR}/xzdec
SRCS=	xzdec.c

.PATH: ${XZDIR}/common
SRCS+=	tuklib_progname.c tuklib_mbstr_nonprint.c tuklib_exit.c

CFLAGS+= -DHAVE_CONFIG_H -DTUKLIB_GETTEXT=0 -I${.CURDIR}/../../lib/liblzma
CFLAGS+= -I${XZDIR}/common -I${XZDIR}/liblzma/api

DPADD=	${LIBLZMA}
LDADD=	-llzma

.include <bsd.prog.mk>
