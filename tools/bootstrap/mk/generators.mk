# These programs run on the host and generate files for the target.
_compat:=	${.PARSEDIR:H}/compat

.if ${.MAKE.OS} == "Linux" && (${_bootstrap_dir:Mgames/boggle/mkdict} || \
    ${_bootstrap_dir:Mgames/fortune/strfile} || ${_bootstrap_dir:Mgames/phantasia/setup})
.include "linux.mk"
_generator_flags=	${LINUX_CFLAGS}
.if ${_bootstrap_dir:Mgames/phantasia/setup}
_generator_flags+=	-include ${_linux_compat}/phantasia.h
.endif
LDADD+=			-lbsd
.elif ${_bootstrap_dir:Mshare/syscons/mapsmk}
_generator_flags=	-I${_compat}/mapsmk
.elif ${_bootstrap_dir:Mstand/boot/pc32/btxld}
# btxld reads DragonFly boot structures on the host.
_generator_flags=	-I${_compat}/btxld -include stdint.h -include ${_compat}/btools.h
.elif ${.MAKE.OS} == "Linux" && ${_bootstrap_dir:Mlib/libmagic/mkmagic}
_generator_flags=	-D_GNU_SOURCE -I${_compat}/linux/mkmagic -include bsd/string.h
LDADD+=			-lbsd
.elif ${_bootstrap_dir:Mlib/libncurses/libtic}
_generator_flags=	-include ${_compat}/btools.h
.if ${.MAKE.OS} == "Linux"
_generator_flags+=	-include ${_compat}/linux/getcap.h
.endif
.elif ${.MAKE.OS} == "Linux" && ${_bootstrap_dir:Mlib/libncurses/tools}
LDADD_tic=	${LIBDFCOMPAT} -lbsd
LDADD_infocmp=	${LIBDFCOMPAT} -lbsd
.elif ${_bootstrap_dir:Mgnu/usr.bin/cc120/cc_tools/*}
_generator_flags=	-I${_host_config}
.endif

# Keep host headers out of target CFLAGS and visible to mkdep.
.if defined(_generator_flags)
CROSS_CFLAGS+=	${_generator_flags}
MKDEP+=		${_generator_flags}
.endif

# lorder runs in a command substitution before NXAR sets its PATH.
.if ${_bootstrap_dir:Mlib/libncurses/libtic} || ${_bootstrap_dir:Mgnu/usr.bin/cc120/cc_tools/*}
NM=		/usr/bin/nm
.export NM
.endif
