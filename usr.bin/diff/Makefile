PROG=	diff
SRCS=	diff.c diffdir.c diffreg.c xmalloc.c pr.c

# needed for the local compat of <stdckdint.h>
CFLAGS+= -I${.CURDIR}

LDADD+=	-lm
DPADD+=	${LIBM}

.include <bsd.prog.mk>
