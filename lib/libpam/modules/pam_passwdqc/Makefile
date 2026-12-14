# $FreeBSD: head/lib/libpam/modules/pam_passwdqc/Makefile 312452 2017-01-20 03:27:47Z ngie $
.include <bsd.dragonfly.mk>

CONTRIBDIR= ${DF.SRCTOP}/contrib/pam_passwdqc
.PATH: ${CONTRIBDIR}

LIB=	pam_passwdqc
SRCS=	concat.c \
	md4.c \
	pam_passwdqc.c \
	passwdqc_check.c \
	passwdqc_filter.c \
	passwdqc_load.c \
	passwdqc_memzero.c \
	passwdqc_parse.c  \
	passwdqc_random.c \
	wordlist.c \
	wordset_4k.c
MAN=	passwdqc.conf.5 pam_passwdqc.8

CFLAGS+= -I${CONTRIBDIR}
WARNS?=	3

DPADD=	${LIBCRYPT}
LDADD=	-lcrypt

VERSION_DEF=	${.CURDIR}/Versions.def
SYMBOL_MAPS=	${.CURDIR}/Symbol.map

.include <bsd.lib.mk>
