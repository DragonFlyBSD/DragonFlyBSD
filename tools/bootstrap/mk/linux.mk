_linux_compat:=	${.PARSEDIR:H}/compat/linux
_bsd_cflags!=	${NXENV} pkg-config --cflags libbsd-overlay
LINUX_CFLAGS=	-D_GNU_SOURCE -DLIBBSD_NETBSD_VIS -I${_linux_compat} ${_bsd_cflags}
