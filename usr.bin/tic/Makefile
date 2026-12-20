.include "${.CURDIR}/../../lib/libncurses/Makefile.common"
.PATH: ${NCURSESDIR}/progs

PROG=	tic
SRCS=	tic.c dump_entry.c tparm_type.c transform.c

CFLAGS+=	-DENABLE_WIDEC
CFLAGS+=	-DSET_NCURSES_CH_T=cchar_t
CFLAGS+=	-DSET_NEED_WCHAR_H=1
CFLAGS+=	-I${NCURSESDIR}/progs
CFLAGS+=	-I${NCURSESDIR}/include
CFLAGS+=	-I${LIBNCURSESDIR}/include
CFLAGS+=	-I${.CURDIR}
CFLAGS+=	-I${.OBJDIR}

DPADD=		${LIBNCURSESW}
LDADD=		-lprivate_ncursesw
CFLAGS+=	-I${_SHLIBDIRPREFIX}/usr/include/priv/ncurses
LDFLAGS+=	${PRIVATELIB_LDFLAGS}

CLEANFILES+=	tic.1
tic.1: ${NCURSESDIR}/man/tic.1m
	${NCURSES_MAN_EDIT} < ${.ALLSRC} > ${.TARGET}

GENFILES=	ncurses_def.h parametrized.h term.h termsort.c
CLEANFILES+=	${GENFILES}

beforedepend: ${GENFILES}

.include <bsd.prog.mk>
