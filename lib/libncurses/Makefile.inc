.include <bsd.dragonfly.mk>

NCURSESDIR=	${DF.SRCTOP}/contrib/ncurses
LIBNCURSESDIR=	${DF.SRCTOP}/lib/libncurses

SHLIB_MAJOR=	60
VERSION_DEF=	${LIBNCURSESDIR}/Versions.def
SYMBOL_MAPS=	${LIBNCURSESDIR}/Symbol.base.map
TERMINFO_CAPS=  ${NCURSESDIR}/include/Caps

.if defined(ENABLE_WIDEC)
CFLAGS+=	-DENABLE_WIDEC
SW_WIDEC=	1
SW_TYPE=	cchar_t
SYMBOL_MAPS+=	${LIBNCURSESDIR}/Symbol.wide.map
.else
SW_WIDEC=	0
SW_TYPE=	chtype
.endif

CFLAGS+=	-I${NCURSESDIR}/include
CFLAGS+=	-I${NCURSESDIR}/ncurses
CFLAGS+=	-I${LIBNCURSESDIR}/include
CFLAGS+=	-I${.CURDIR}
CFLAGS+=	-I${.OBJDIR}
CFLAGS+=	-I${.OBJDIR}/../gen

WARNS?=	5

NCURSESBASEDIR=		${NCURSESDIR}/ncurses/base
NCURSESSERIALDIR=	${NCURSESDIR}/ncurses/tty
NCURSESTINFODIR=	${NCURSESDIR}/ncurses/tinfo
NCURSESTRACEDIR=	${NCURSESDIR}/ncurses/trace
NCURSESWIDEDIR=		${NCURSESDIR}/ncurses/widechar

.PATH:	${NCURSESDIR}/include ${LIBNCURSESDIR}/include
.if defined(ZPANEL)
.PATH:	${NCURSESDIR}/panel
.endif
.if defined(ZNCURSES) || defined(ZTIC)
.PATH:	${.OBJDIR}/../gen
.PATH:	${NCURSESBASEDIR}
.PATH:	${NCURSESSERIALDIR}
.PATH:	${NCURSESTINFODIR}
.PATH:	${NCURSESTRACEDIR}
. if defined (ENABLE_WIDEC)
.PATH:	${NCURSESWIDEDIR}
. endif
.endif

.include "../Makefile.inc"
