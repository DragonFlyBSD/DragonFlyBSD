CONTRIBDIR=	${.CURDIR}/../../contrib/flex
.PATH:		${CONTRIBDIR}/src
.PATH:		${CONTRIBDIR}/doc

PROG=	flex

VMAJ=	2
VMIN=	7
VPT=	19

LINKS+= ${BINDIR}/flex ${BINDIR}/lex
LINKS+= ${BINDIR}/flex ${BINDIR}/lex++
LINKS+= ${BINDIR}/flex ${BINDIR}/flex++

MLINKS+=	flex.1 lex.1
MLINKS+=	flex.1 lex++.1
MLINKS+=	flex.1 flex++.1

INCS=		FlexLexer.h

SUBDIR=		lib

CFLAGS+=	-I${CONTRIBDIR}/src -I${.OBJDIR} -I${.CURDIR}
CFLAGS+=	-DHAVE_CONFIG_H

WARNS?=	1

flex_SOURCES= \
	ccl.c \
	dfa.c \
	ecs.c \
	scanflags.c \
	gen.c \
	main.c \
	misc.c \
	nfa.c \
	parse.y \
	scan.l \
	sym.c \
	tblcmp.c \
	yylex.c \
	options.c \
	scanopt.c \
	buf.c \
	tables.c \
	tables_shared.c \
	filter.c \
	regex.c

SKELHDRS=	c99-flex.h cpp-flex.h go-flex.h flexlexer-flex.h
SRCS=	${flex_SOURCES} skeletons.c ${SKELHDRS}

skeletons.o: ${SKELHDRS}
main.o scan.o yylex.o: parse.h

cpp-flex.h: flexint_shared.h tables_shared.h tables_shared.c
.for _lang in c99 cpp go
${_lang}-flex.h: ${_lang}-flex.skl mkskel.sh chkskel.sh
	sh ${CONTRIBDIR}/src/mkskel.sh \
	    ${_lang} ${CONTRIBDIR}/src m4 ${VMAJ}.${VMIN}.${VPT} > ${.TARGET}.tmp
	sh ${CONTRIBDIR}/src/chkskel.sh ${.TARGET}.tmp
	mv -f ${.TARGET}.tmp ${.TARGET}
.endfor

flexlexer-flex.h: FlexLexer.h
	sed -e 's/[\\"]/\\&/g' -e 's/.*/  "&",/' ${.ALLSRC} > ${.TARGET}.tmp
	mv -f ${.TARGET}.tmp ${.TARGET}

DPADD=	${LIBM}
LDADD=	-lm

CLEANFILES=	${SKELHDRS} ${SKELHDRS:S/$/.tmp/}

.include <bsd.prog.mk>
