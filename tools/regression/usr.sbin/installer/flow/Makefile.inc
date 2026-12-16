# Installer flow tests: each test program holds the real backend
# (without its main()), its libraries, the test harness and a table of
# cases.  See ../harness/README.

INSTSRC=	${.CURDIR}/../../../../../../usr.sbin/installer
HARNESS=	${.CURDIR}/../../harness

.PATH: ${INSTSRC}/dfuibe_installer ${INSTSRC}/libinstaller \
	${INSTSRC}/libdfui ${INSTSRC}/libaura ${HARNESS}

SRCS+=	flow.c fn_configure.c fn_diagnostic.c fn_disk.c fn_install.c \
	fn_subpart_hammer.c fn_subpart_ufs.c fn_zonetab.c
SRCS+=	commands.c confed.c diskutil.c functions.c mount.c survey.c \
	uiutil.c
SRCS+=	conn_npipe.c conn_tcp.c connection.c decode.c dump.c encode.c \
	form.c lang.c system.c
SRCS+=	buffer.c dict.c fspred.c mem.c popen.c
SRCS+=	cases.c inst.c tfe.c

CFLAGS+=	-I${INSTSRC} -I${INSTSRC}/dfuibe_installer -I${HARNESS}
CFLAGS+=	-DINST_HARNESS_DIR=\"${HARNESS}\" \
		-DINST_SRCTOP=\"${INSTSRC}/../..\" \
		-DTEST_DIR=\"${.CURDIR}\"
LDADD+=		-lutil
DPADD+=		${LIBUTIL}

NOMAN=
CLEANFILES+=	*.core
