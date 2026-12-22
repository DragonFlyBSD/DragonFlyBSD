.include "../Makefile.common"

NCURSESBASEDIR=		${NCURSESDIR}/ncurses/base
NCURSESTINFODIR=	${NCURSESDIR}/ncurses/tinfo

.PATH:	${NCURSESTINFODIR}

PROGS=		make_keys make_hash
SRCS_make_keys=	make_keys.c
SRCS_make_hash=	make_hash.c

WARNS=		1
CFLAGS+=	-DHAVE_CONFIG_H -DUSE_BUILD_CC

# Shared generated files.  Bootstrap files can be generated without
# make_keys and make_hash, before mkdep examines the host tools.
GEN_BOOT=	curses.h hashsize.h keys.list codes.c lib_keyname.c names.c \
		ncurses_def.h parametrized.h term.h unctrl.c
GEN_TOOL=	init_keytry.h comp_captab.c
GENFILES=	${GEN_BOOT} ${GEN_TOOL}

beforedepend:	${GEN_BOOT}
afterdepend:	${GEN_TOOL}
all:		${GENFILES}

hashsize.h: ${TERMINFO_CAPS} ${NCURSESDIR}/include/MKhashsize.sh
	sh ${NCURSESDIR}/include/MKhashsize.sh ${TERMINFO_CAPS} > ${.TARGET}

keys.list: ${TERMINFO_CAPS} ${NCURSESTINFODIR}/MKkeys_list.sh
	sh ${NCURSESTINFODIR}/MKkeys_list.sh ${TERMINFO_CAPS} | \
	    LC_ALL=C sort > ${.TARGET}

codes.c: ${TERMINFO_CAPS} ${NCURSESTINFODIR}/MKcodes.awk
	awk -f ${NCURSESTINFODIR}/MKcodes.awk bigstrings=1 \
	    ${TERMINFO_CAPS} > ${.TARGET}

lib_keyname.c: keys.list ${NCURSESBASEDIR}/MKkeyname.awk
	awk -f ${NCURSESBASEDIR}/MKkeyname.awk bigstrings=1 keys.list \
	    > ${.TARGET}

names.c: ${TERMINFO_CAPS} ${NCURSESTINFODIR}/MKnames.awk
	awk -f ${NCURSESTINFODIR}/MKnames.awk bigstrings=1 \
	    ${TERMINFO_CAPS} > ${.TARGET}

unctrl.c: ${NCURSESBASEDIR}/MKunctrl.awk
	echo | awk -f ${NCURSESBASEDIR}/MKunctrl.awk bigstrings=1 > ${.TARGET}

init_keytry.h: make_keys.nx keys.list
	./make_keys.nx keys.list > ${.TARGET}

# MKcaptab.sh invokes ./make_hash in the current directory.
make_hash: make_hash.nx
	ln -sf ${.OBJDIR}/make_hash.nx ${.TARGET}

comp_captab.c:	make_hash \
		${TERMINFO_CAPS} \
		${NCURSESTINFODIR}/MKcaptab.sh \
		${NCURSESTINFODIR}/MKcaptab.awk
	sh -e ${NCURSESTINFODIR}/MKcaptab.sh awk 1 \
	    ${NCURSESTINFODIR}/MKcaptab.awk ${TERMINFO_CAPS} > ${.TARGET}

CLEANFILES+=	${GENFILES} make_hash curses.h.new term.h.new

.include <bsd.hostprog.mk>
