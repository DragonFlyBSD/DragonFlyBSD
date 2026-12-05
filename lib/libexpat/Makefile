# $FreeBSD: src/lib/libexpat/Makefile,v 1.9 2010/01/02 09:58:07 ed Exp $

EXPAT=		${.CURDIR}/../../contrib/expat

LIB=		bsdxml
SHLIB_MAJOR=	4
SHLIBDIR?=	/lib
SRCS=		xcs.c xmlparse.c xmltok.c xmlrole.c \
		random_dev_urandom.c random_getrandom.c
INCS=		bsdxml.h bsdxml_external.h
MAN=		libbsdxml.3

.PATH:		${EXPAT}/lib

CFLAGS+= 	-I${.CURDIR} -DHAVE_EXPAT_CONFIG_H
CLEANFILES=	bsdxml.h bsdxml_external.h

WARNS?=		2

# Modify and rename expat.h -> bsdxml.h
bsdxml.h: expat.h
	sed -e 's/Expat_INCLUDED/_BSD_XML_H_/' \
	    -e 's/expat_external/bsdxml_external/' ${.ALLSRC} > ${.TARGET}

# install expat_external.h as bsdxml_external.h
bsdxml_external.h: expat_external.h
	cp ${.ALLSRC} ${.TARGET}

.include <bsd.lib.mk>
