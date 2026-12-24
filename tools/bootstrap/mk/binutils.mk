# Both hosts use DragonFly's BFD targets without its procfs types.
.if ${.CURDIR:T} == "libbfd"
CFLAGS+=	-I${_toolchain}/libbfd
.elif ${.CURDIR:T} == "libiberty" && ${.MAKE.OS} == "Linux"
CFLAGS+=	-I${_host_config}
.elif ${.CURDIR:T} == "libctf" && ${.MAKE.OS} == "Linux"
CFLAGS+=	-D_GNU_SOURCE -I${_host_config}/ctf
.elif ${.CURDIR:T} == "gas" && ${.MAKE.OS} == "Darwin"
CFLAGS+=	-I${_host_config}/gas
.elif ${.CURDIR:T} == "ld"
CFLAGS+=	-I${_bootstrap}/compat -DHAVE_DECL_STPCPY=1
.if ${.MAKE.OS} == "Linux"
# flex emits system includes before the ldlex.l prologue.
CFLAGS+=	-D__CONFIG_H__=1
.endif
.elif ${.MAKE.OS} == "Linux" && (${.CURDIR:T} == "ar" || ${.CURDIR:T} == "ranlib")
LDFLAGS+=	-L${DFLY_BTOOLS_LIB}
.endif
