.include "../Makefile.common"
.PATH: ${NCURSESDIR}/progs

PROG=	tic
SRCS=	tic.c dump_entry.c tparm_type.c transform.c

CFLAGS+=	-DENABLE_WIDEC
CFLAGS+=	-DSET_NCURSES_CH_T=cchar_t
CFLAGS+=	-DSET_NEED_WCHAR_H=1
CFLAGS+=	-I${NCURSESDIR}/progs
CFLAGS+=	-I${NCURSESDIR}/include
CFLAGS+=	-I${.OBJDIR}/../libtic
CFLAGS+=	-I${.OBJDIR}

LDADD+=		../libtic/libtic.na
DPADD+=		../libtic/libtic.na

GENFILES=	ncurses_def.h parametrized.h transform.h termsort.c
CLEANFILES+=	${GENFILES}

beforedepend: ${GENFILES}

.include <bsd.hostprog.mk>
