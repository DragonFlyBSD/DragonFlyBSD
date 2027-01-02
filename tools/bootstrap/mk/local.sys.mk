# Let bmake process -C and -f before choosing the default makefile.
.if ${.CURDIR} == ${.PARSEDIR:H:H:H}
.MAKE.MAKEFILE_PREFERENCE= tools/bootstrap/mk/world.mk
.endif

# Loaded before share/mk/sys.mk sets the native DragonFly defaults.
MACHINE_PLATFORM?=	${.MAKE.OS:tl}
HOST_BINUTILSVER?=	system
TARGET?=		${TARGET_ARCH}

# Host makefiles set __USE_HOST_CCVER after sys.mk has been read.
# Expand these defaults at recipe time so mkdep sees the same compiler.
.if defined(WORLDBUILD)
CC?=			${__USE_HOST_CCVER:D${HOST_CC}:Ucc}
CXX?=			${__USE_HOST_CCVER:D${HOST_CXX}:Uc++}
.elif !defined(WORLDINSTALL)
CC?=			${HOST_CC}
CXX?=			${HOST_CXX}
.endif

# Native generators must still use the host compiler during world builds.
NXENV?=			PATH=/usr/bin:/bin:/usr/sbin:/sbin
NXCC?=			${NXENV} ${HOST_CC}
NXCXX?=			${NXENV} ${HOST_CXX}
NXCC_LINK?=		${NXCC}
NXCXX_LINK?=		${NXCXX}
NXLDFLAGS?=		${LDFLAGS}

# Recursive builds change MAKEOBJDIRPREFIX but keep the original OBJTREE.
LIBDFCOMPAT:=	${OBJTREE:U${MAKEOBJDIRPREFIX}}/bootstrap${.PARSEDIR:H:H:H}/lib/libdfcompat.a

# Cross compilers and the generators for world GCC run on the same host.
.if defined(DFLY_CTOOLS) || defined(WORLDBUILD)
_toolchain:=	${.PARSEDIR:H}/toolchain
_host_config=	${_toolchain}/${.MAKE.OS:tl}
.endif

# Match source paths within this tree, including when invoked via -C.
_bootstrap_dir:=	${.CURDIR:S,^${.PARSEDIR:H:H:H}/,,}
# Load tool-specific flags only in the submakes that need them.
.if defined(DFLY_BTOOLS)
.include "bootstrap.mk"
.endif

.if defined(DFLY_CTOOLS)
.include "cross.mk"
.endif

.if defined(WORLDBUILD)
.include "generators.mk"
.endif

# initrd passes -m to rescue, overriding the inherited MAKESYSPATH.
.if defined(WORLDBUILD) && ${_bootstrap_dir} == "initrd"
.MAKEFLAGS: -m ${.PARSEDIR}
.endif

# Record schg at install time instead of setting it on the host afterwards.
.if defined(METALOG) && \
    (${_bootstrap_dir} == "usr.bin/chpass" || ${_bootstrap_dir} == "usr.bin/passwd")
NOFSCHG=	yes
INSTALLFLAGS+=	-fschg
.endif
