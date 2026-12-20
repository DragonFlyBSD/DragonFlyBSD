# $FreeBSD: head/usr.sbin/wpa/wpa_passphrase/Makefile 252726 2013-07-04 21:12:58Z rpaulo $

.include "${.CURDIR}/../Makefile.inc"
.include "${.CURDIR}/../Makefile.crypto"

.PATH.c:${WPA_DISTDIR}/wpa_supplicant

PROG=	wpa_passphrase

SRCS=	wpa_passphrase.c common.c os_unix.c wpabuf.c wpa_debug.c
SRCS+=	${CRSRCS}

MAN=	wpa_passphrase.8

.include <bsd.prog.mk>
