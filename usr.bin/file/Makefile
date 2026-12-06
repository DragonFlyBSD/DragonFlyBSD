CONTRIBDIR=	${.CURDIR}/../../contrib/file
.PATH: ${CONTRIBDIR}/src

LIBMAGICDIR=	${.CURDIR}/../../lib/libmagic/libmagic
CS=	1
FS=	5
VER!=	grep -w VERSION ${LIBMAGICDIR}/config.h | awk -F\" '{print $$2}'
MAGIC=	/usr/share/misc/magic

PROG=	file
MAN=	file.1 magic.5

# landlock.c omitted, linux only
# seccomp.c omitted, requires linkage with libseccomp (linux only)

CFLAGS+= -DHAVE_CONFIG_H -DMAGIC=\"${MAGIC}\"
CFLAGS+= -I${LIBMAGICDIR}

LDADD+=	-lmagic -lz
DPADD+=	${LIBMAGIC} ${LIBZ}

file.1: ${CONTRIBDIR}/doc/file.man
	sed -e s@__CSECTION__@${CS}@g	\
	    -e s@__FSECTION__@${FS}@g	\
	    -e s@__VERSION__@${VER}@g	\
	    -e s@__MAGIC__@${MAGIC}@g ${.ALLSRC} > ${.TARGET}

magic.5: ${CONTRIBDIR}/doc/magic.man
	sed -e s@__CSECTION__@${CS}@g	\
	    -e s@__FSECTION__@${FS}@g	\
	    -e s@__VERSION__@${VER}@g	\
	    -e s@__MAGIC__@${MAGIC}@g ${.ALLSRC} > ${.TARGET}

CLEANFILES+=	file.1 magic.5
.include <bsd.prog.mk>
