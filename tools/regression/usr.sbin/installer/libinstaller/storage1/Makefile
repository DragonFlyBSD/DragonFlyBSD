# A libinstaller unit test: it holds the installer's libraries, not the
# backend.

INSTSRC=	${.CURDIR}/../../../../../../usr.sbin/installer

.PATH: ${INSTSRC}/libinstaller ${INSTSRC}/libdfui ${INSTSRC}/libaura

PROG=	storage1
SRCS=	storage1.c
SRCS+=	commands.c confed.c diskutil.c functions.c mount.c survey.c \
	uiutil.c
SRCS+=	conn_npipe.c conn_tcp.c connection.c decode.c dump.c encode.c \
	form.c lang.c system.c
SRCS+=	buffer.c dict.c fspred.c mem.c popen.c

CFLAGS+=	-I${INSTSRC} -I${.CURDIR}/../../harness
LDADD+=	-lutil
DPADD+=	${LIBUTIL}

NOMAN=
CLEANFILES+=	*.core

.include <bsd.prog.mk>
