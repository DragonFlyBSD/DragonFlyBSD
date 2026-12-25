_bootstrap:=	${.PARSEDIR:H}

.if ${_bootstrap_dir} == "usr.bin/objformat"
.PATH: ${_bootstrap:H:H}/lib/libc/gen
SRCS=		objformat.c getobjformat.c
.if ${.MAKE.OS} == "Linux"
CFLAGS+=	-include ${_bootstrap}/compat/linux/defs.h -include bsd/string.h
LDADD+=		-lbsd
.endif
CFLAGS+=	-I${_bootstrap}/compat
.elif ${_bootstrap_dir:Mgnu/usr.bin/binutils234/*}
.include "binutils.mk"
.elif ${_bootstrap_dir:Mgnu/usr.bin/cc120/*}
.include "gcc.mk"
.endif
