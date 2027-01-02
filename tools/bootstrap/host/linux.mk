_host_bin=	hostname rm sh kill mv test
_host_commands=	uname xargs tail grep sort m4 awk find tr gzip env

# These BSD tools are needed before the parallel bootstrap stage.
_host_early=	usr.bin/sed usr.bin/mktemp usr.bin/join usr.bin/lorder usr.bin/tsort
_host_skip=	usr.bin/chflags usr.sbin/tzsetup

# Use the chflags and mtree wrappers and the bootstrap libraries for ar/ranlib.
STRICTTMPPATH:=	${.CURDIR}/tools/bootstrap/linux:${STRICTTMPPATH}
XMAKEENV+=	DFLY_BTOOLS_LIB=${BTOOLSDEST}/usr/lib
