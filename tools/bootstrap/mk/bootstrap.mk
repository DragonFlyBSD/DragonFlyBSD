# Bootstrap tools run on the host and produce DragonFly build inputs.
_bootstrap:=	${.PARSEDIR:H}

.if ${.MAKE.OS} == "Linux"
.include "linux.mk"
_host_includes=	${LINUX_CFLAGS} -include ${_linux_compat}/defs.h
LDADD+=		-lbsd -lmd

# dd and config assign LDADD in their own makefiles.
.if ${_bootstrap_dir} == "bin/dd"
# Linux uses SIGUSR1 for dd progress reports.
_host_includes+= -Dnitems=NELEM -DSIGINFO=SIGUSR1 -DOFF_MAX=INT64_MAX -include sys/ioctl.h
.MAKEFLAGS: LDADD=-lbsd
.elif ${_bootstrap_dir} == "usr.sbin/config"
.MAKEFLAGS: LDADD="-ll -lbsd"
.elif ${_bootstrap_dir} == "usr.bin/gencat"
_host_includes+= -I${_linux_compat}/nls -I${_bootstrap}/compat
.elif ${_bootstrap_dir} == "usr.bin/cap_mkdb" || \
    ${_bootstrap_dir} == "usr.sbin/pwd_mkdb" || ${_bootstrap_dir} == "usr.bin/tsort"
LDADD:=		${LIBDFCOMPAT} ${LDADD}
.elif ${_bootstrap_dir} == "usr.bin/rpcgen"
_rpc_cflags!=	pkg-config --cflags libtirpc
_host_includes+= ${_rpc_cflags}
.endif
.endif

_host_includes+= -include ${_bootstrap}/compat/btools.h
.if ${_bootstrap_dir} == "usr.bin/localedef"
# Locale data must use DragonFly character classes.
CFLAGS+=	-I${DESTDIR}/usr/include
.if ${.MAKE.OS} == "Linux"
_host_includes+= -include ${DESTDIR}/usr/include/dragonfly_ctype.h
.endif
.elif ${_bootstrap_dir} == "usr.bin/uudecode" || ${_bootstrap_dir} == "usr.bin/uuencode"
LDADD+=		-lresolv
.elif ${_bootstrap_dir} == "usr.sbin/pwd_mkdb"
# Serialize the DragonFly passwd fields using the host's system types.
CFLAGS+=	-I${_bootstrap}/compat/pwd
.if ${.MAKE.OS} == "Linux"
_host_includes+= -D_PWD_H -include sys/file.h -Dbswap32=__builtin_bswap32
.endif
_host_includes+= -include ${_bootstrap:H:H}/include/pwd.h
.endif

# Use the same compatibility headers for compilation and mkdep.
CFLAGS+=	${_host_includes}
MKDEP+=		${_host_includes}
