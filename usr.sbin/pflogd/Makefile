#	$OpenBSD: Makefile,v 1.6 2003/11/20 23:23:09 avsm Exp $
.include <bsd.dragonfly.mk>

LDADD+= -lpcap -lutil
DPADD+=	${LIBPCAP} ${LIBUTIL}
CFLAGS+=-I${DF.SRCTOP}/contrib/libpcap
CFLAGS+=-I${DF.SRCTOP}/lib/libpcap
CFLAGS+=-include ${DF.SRCTOP}/lib/libpcap/config.h

PROG=	pflogd
SRCS=	pflogd.c privsep.c privsep_fdpass.c
MAN=	pflogd.8

.include <bsd.prog.mk>
