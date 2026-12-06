CONTRIBDIR= ${.CURDIR}/../../contrib/byacc
.PATH: ${CONTRIBDIR}

PROG=	yacc
SRCS=	closure.c error.c graph.c lalr.c lr0.c main.c mkpar.c mstring.c \
	output.c reader.c btyaccpar.c symtab.c verbose.c warshall.c

VER!=	cat ${CONTRIBDIR}/VERSION
CFLAGS+=-DYYPATCH=${VER}
CFLAGS+=-DHAVE_CONFIG_H -I${.CURDIR}

LINKS=	${BINDIR}/yacc ${BINDIR}/byacc
MLINKS=	yacc.1 byacc.1

.include <bsd.prog.mk>
