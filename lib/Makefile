#	@(#)Makefile	8.1 (Berkeley) 6/4/93
# $FreeBSD: src/lib/Makefile,v 1.107.2.16 2002/10/10 19:24:35 kbyanc Exp $

# To satisfy shared library or ELF linkage when only the libraries being
# built are visible:
#
# [Handled by /usr/src/Makefile.inc1, before this Makefile triggers]
#    libprop must be built before libdevattr
#
# libcrypt must be built before libfetch, libarchive.
# libz must be built before libarchive, libmagic, libssh.
# libzstd must be built before libarchive
# libbz2 must be built before libarchive
# liblmza must be built before libarchive.
# libncurses must be built before libedit.
# libsbuf must be built before libcam.
# libpcap must be built before libipfw3.
# libutil must be built before libssh.
#
# Otherwise, the SUBDIR list should be in alphabetical order.

SUBDIR_ORDERED= \
	librecrypto \
	libressl \
	libcrypt \
	libbz2 \
	libzstd \
	liblzma \
	libz \
	libutil \
	libypclnt \
	libncurses \
	libsbuf \
	libfetch \
	libedit \
	libcam \
	libpcap \
	libprop \
	librt \
	libusb \
	libexecinfo

SUBDIR=	${SUBDIR_ORDERED} \
	csu \
	i18n_module \
	libalias \
	libarchive \
	libbluetooth \
	libc \
	libc_rtld \
	libcalendar \
	libcuse \
	libcompat \
	libdevattr \
	libdevinfo \
	libdevstat \
	libdl \
	libdm \
	${_libdmsg} \
	libefivar \
	libevtr \
	libexpat \
	libfsid \
	libftpio \
	libhammer \
	libipfw3 \
	libkcore \
	libkiconv \
	libkinfo \
	libkvm \
	libldns \
	libm \
	libmagic \
	${_libnetgraph} \
	libnvmm \
	libpam \
	libposix1e \
	libpthread \
	librpcsvc \
	libsdp \
	${_libsm} \
	libsmb \
	${_libsmdb} \
	${_libsmutil} \
	libssh \
	libstdbuf \
	libtcplay \
	libtelnet \
	libthread_xu \
	libu4bhid \
	libvgl \
	libwrap \
	liby

.if make(install)
SUBDIR:=	libc ${SUBDIR:Nlibc}
.endif

_libdmsg=	libdmsg

.if defined(WANT_NETGRAPH7)
_libnetgraph=	libnetgraph7
.else
_libnetgraph=	libnetgraph
.endif

.include <bsd.subdir.mk>
