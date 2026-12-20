# Build wide version of ncurses
LIB=	private_ncursesw
PRIVATELIB=

SHLIBDIR?=	/lib

ENABLE_WIDEC=	yes
ZNCURSES=	yes
ZTRACE=		yes
CFLAGS+=	-DTRACE
CFLAGS+=	-DDRAGONFLY_NATIVE

.include "${.CURDIR}/../Makefile.sources"

INCS=		${HEADERS} ${SRCHDRS}
INCSDIR=	${INCLUDEDIR}/priv/ncurses
INCSLINKS=	curses.h ${INCLUDEDIR}/priv/ncurses/ncurses.h

MAN=		term.5 term.7 terminfo.5
CLEANFILES+=	${MAN}
term.5: ${NCURSESDIR}/man/term.5
	${NCURSES_MAN_EDIT} < ${.ALLSRC} > ${.TARGET}
term.7: ${NCURSESDIR}/man/term.7
	${NCURSES_MAN_EDIT} < ${.ALLSRC} > ${.TARGET}
terminfo.5:	${NCURSESDIR}/man/terminfo.head \
		${TERMINFO_CAPS} \
		${NCURSESDIR}/include/Caps-ncurses \
		${NCURSESDIR}/man/terminfo.tail
	sh ${NCURSESDIR}/man/MKterminfo.sh ${.ALLSRC} > ${.TARGET}.tmp
	${NCURSES_MAN_EDIT} < ${.TARGET}.tmp > ${.TARGET}
	rm -f ${.TARGET}.tmp

.include <bsd.lib.mk>
