PROG=	lzmainfo
MAN=	lzmainfo.1

XZDIR=	${.CURDIR}/../../contrib/xz/src

.PATH: ${XZDIR}/lzmainfo
SRCS=	lzmainfo.c

.PATH: ${XZDIR}/common
SRCS+=	tuklib_progname.c \
	tuklib_mbstr_nonprint.c \
	tuklib_mbstr_width.c \
	tuklib_mbstr_wrap.c \
	tuklib_exit.c

CFLAGS+= -DHAVE_CONFIG_H -I${.CURDIR}/../../lib/liblzma
CFLAGS+= -I${XZDIR}/common -I${XZDIR}/liblzma/api

DPADD=	${LIBLZMA}
LDADD=	-llzma

.include <bsd.prog.mk>
