# Let Makefile.inc1 select the platform for the requested CPU.
TARGET_ARCH?=	${MACHINE_ARCH}
.if !defined(TARGET_PLATFORM) && !exists(${.CURDIR}/sys/cpu/${TARGET_ARCH})
.error Unsupported TARGET_ARCH=${TARGET_ARCH} in this tree
.endif

.if make(installworld) && !defined(NO_INITRD)
_stage_initrd=	yes
NO_INITRD=	yes
.endif
.if make(installworld)
NO_BACKUP=	yes
.endif

# Keep the upstream buildworld graph and select host tools before BMAKE
# parses its ordered and parallel bootstrap lists.
.include "${.CURDIR}/Makefile.inc1"

_mtreetmp: _host-tools
_host-tools: .PHONY .MAKE
	${MAKE} -C ${.CURDIR}/tools/bootstrap all

.include "${.PARSEDIR}/../host/${.MAKE.OS:tl}.mk"

# expr needs yacc before the rest of the serial tools.
_host_early+=	usr.bin/yacc

# Stage zero supplies make, install, mtree and crunchide. Use the host grep.
_host_serial=	${BSTRAPDIRS1:Nusr.bin/bmake:Nusr.bin/xinstall}
_host_parallel=	${BSTRAPDIRS2:Nusr.sbin/mtree:Ngnu/usr.bin/grep:Nusr.bin/crunch}
.for dir in ${_host_bin:S,^,bin/,} ${_host_commands:S,^,usr.bin/,} \
    ${_host_early} ${_host_skip}
_host_serial:=	${_host_serial:N${dir}}
_host_parallel:= ${_host_parallel:N${dir}}
.endfor
_host_serial:=	${_host_early} ${_host_serial}
_host_parallel+= usr.bin/crunch/crunchgen

BMAKE+=	-f tools/bootstrap/mk/stage.mk -DNO_WARNS NOSHARED=no \
	BSTRAPDIRS1="${_host_serial}" BSTRAPDIRS2="${_host_parallel}" \
	HOST_BIN_COMMANDS="${_host_bin}" HOST_COMMANDS="${_host_commands}"
BMAKEENV+=	MKDEPCMD="sh ${.CURDIR}/usr.bin/mkdep/mkdep.sh"
BMAKEENV+=	DFLY_BTOOLS=1 CFLAGS="${CFLAGS}"
_bootstrap-tools: .MAKE

# Cross tools run on the host, even when they emit DragonFly ELF.
XMAKEENV+=	DFLY_CTOOLS=1 TARGET_ARCH=${TARGET_ARCH} \
		CFLAGS="${CFLAGS}" \
		MKDEPCMD="sh ${.CURDIR}/usr.bin/mkdep/mkdep.sh"
XMAKE+=		-DNO_WARNS -DNOPIC -DNOPROFILE NOSHARED=no
_cross-tools: .MAKE

# Preserve the job server for par-obj and the host selection when etc
# forces its own -m search path in recursive makes.
_obj: .MAKE
CROSSENV+=	HOST_BINUTILSVER=${HOST_BINUTILSVER}

# These stages invoke recursive make through the WMAKE environment.
_includes _libraries _depend everything _initrd buildkernel: .MAKE

# Do not search host headers or archives when building target programs.
CROSSENV+=	CPPFLAGS= LDFLAGS=

.if make(installworld) || make(installkernel) || make(distribution) || make(reinstallkernel)
.include "install.mk"
STRICTTMPPATH:=	${.CURDIR}/tools/bootstrap/image:${STRICTTMPPATH}
.endif

.include "image.mk"
