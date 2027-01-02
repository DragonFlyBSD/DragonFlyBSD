# Override only the host config headers, leaving tconfig.h untouched.
.if ${.MAKE.OS} == "Linux"
CFLAGS+=	-I${_host_config}
.endif

.if ${.CURDIR:T} == "libbacktrace" && ${.MAKE.OS} == "Darwin"
CFLAGS+=	-I${_host_config}/libbacktrace
.MAKEFLAGS: FORMAT_FILE=macho.lo
.elif ${.CURDIR:M*/support-libs/libiberty}
.PATH: ${_bootstrap}/compat
.MAKEFLAGS: EXTRA_OFILES=setproctitle.o
.elif ${.CURDIR:M*/support-libs/liblto_plugin}
# The host linker loads the plugin into its own process.
.if ${.MAKE.OS} == "Linux"
_plugin_ldflags=	-shared -fPIC
CFLAGS+=		-fPIC
.elif ${.MAKE.OS} == "Darwin"
_plugin_ldflags=	-bundle
.endif
all: liblto_plugin.so
liblto_plugin.so: lto-plugin.o ../libiberty_pic/libiberty_pic.a
	${CC} ${_plugin_ldflags} -o ${.TARGET} ${.ALLSRC}
beforeinstall:
	${INSTALL} -m 555 liblto_plugin.so ${DESTDIR}${TARGET_LIBDIR}
.elif ${.MAKE.OS} == "Darwin"
CFLAGS+=	-I${_host_config}
.endif

.if ${.CURDIR:M*/drivers/*} && ${TARGET_ARCH} == "x86_64" && \
    ${MACHINE_ARCH} != "x86_64" && ${MACHINE_ARCH} != "i386"
# The x86 -march=native probe is meaningful only on x86 hosts.
.MAKEFLAGS: EXTRA_GCC_OBJS=
.endif
