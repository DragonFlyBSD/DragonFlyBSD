CONTRIBDIR=	${.CURDIR}/../../../contrib/file/src
.PATH:	${CONTRIBDIR}

PROG=	mkmagic
INCS=	magic.h
SRCS=	apprentice.c cdf_time.c encoding.c funcs.c magic.c print.c swap.c ${INCS}

MAGICSHAREDIR=${SHAREDIR}/misc
MAGIC=	${MAGICSHAREDIR}/magic

CFLAGS+=	-DHAVE_CONFIG_H -DCOMPILE_ONLY -DMAGIC=\"${MAGIC}\"
CFLAGS+=	-I${.CURDIR}/../libmagic

# needed to access magic.h
#
CFLAGS+=	-I${.OBJDIR}

VER!=  grep -w VERSION ${.CURDIR}/../libmagic/config.h | awk -F\" '{print $$2}'

# XXX -Wunused-function in apprentice.c
WARNS= 1

.for inc in ${INCS}
${inc}: ${inc}.in
	sed -e 's,X.YY,${VER:S,",,g:S,.,,g},g' ${.ALLSRC} > ${.TARGET}
CLEANFILES+=	${inc}
.endfor

.include <bsd.hostprog.mk>
