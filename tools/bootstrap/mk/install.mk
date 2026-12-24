# Require a real staging directory before invoking any native install rules.
.if empty(DESTDIR:M/*) || !exists(${DESTDIR}/.) || ${DESTDIR:tA} == "/"
.error Set DESTDIR to an existing absolute staging directory
.endif

_installbin=	${OBJTREE}/bootstrap${.CURDIR}/bin
METALOG?=	${DESTDIR:S,/$,,}.METALOG
INSTALL=	${_installbin}/install -U -N ${.CURDIR}/etc -D ${DESTDIR} -T ${METALOG}
DFLY_MTREE=	${_installbin}/mtree
STRIPBIN=	${CTOOLSDEST}/usr/libexec/${WORLD_BINUTILSVER}/elf/strip
.export DESTDIR METALOG DFLY_MTREE STRIPBIN
.MAKEFLAGS: MTREE_FSCHG= ZIC_UG_FLAGS= INSTALL="${INSTALL}" -DNO_MODULES_OLD
.MAKEFLAGS: SELECTEDKERNEL=kernel.stripped

# Refresh install before staging files with metadata.
installworld installkernel reinstallkernel distribution: _host-tools

distribution: .PHONY .MAKE
	cd ${.CURDIR}/etc && ${IMAKEENV} make distribution

# Append the unprivileged initrd assembly to the native install recipe.
.if defined(_stage_initrd)
installworld: _stage-initrd
_stage-initrd: .USE .MAKE
	${MAKE} -C ${.CURDIR}/tools/bootstrap image-tools
	cd ${.CURDIR}/initrd/rescue && ${IMAKEENV} make install
	@set -e; root=$$(mktemp -d ${DESTDIR}/.initrd.XXXXXXXX); \
	trap 'rm -rf "$$root"' EXIT; \
	for dir in etc oinit; do \
		(cd ${.CURDIR}/initrd/$$dir && ${IMAKEENV} make DESTDIR="$$root" install); \
	done; \
	sh ${.CURDIR}/tools/bootstrap/image/initrd.sh ${_installbin}/makefs "$$root"
.endif
