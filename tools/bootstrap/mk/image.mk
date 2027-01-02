# Images use an already built world and kernels. Each gets a fresh stage.
IMAGEDIR?=	${OBJTREE}${.CURDIR}/images/${TARGET_ARCH}
.if make(*-image) && (empty(IMAGEDIR:M/*) || ${IMAGEDIR:tA} == "/")
.error Set IMAGEDIR to an absolute output directory
.endif

_image_src=	${.CURDIR}/tools/bootstrap/image
_image_bin=	${OBJTREE}/bootstrap${.CURDIR}/bin
_stage=		${IMAGEDIR}/${.TARGET:S/-image$//}
_root=		${_stage}/root
_disk=		${_stage}.img

.if ${.MAKE.OS} == "DragonFly"
# Native install already preserves owners, modes and file flags.
_install=	${MAKE} -C ${.CURDIR} -m ${.CURDIR}/share/mk \
		-f Makefile.inc1 -f tools/bootstrap/mk/image.mk \
		-DNO_BACKUP -DNO_MODULES_OLD SELECTEDKERNEL=kernel.stripped DESTDIR=${_root}
_makefs=	umask 077 && makefs
_ufs=		${_makefs} -N ${.CURDIR}/etc -F ${_stage}/world.spec -t ffs -o version=1
_modules_ufs=	${_makefs} -t ffs -o version=1

_image-tools: .PHONY
	mkdir -p ${_image_bin}

distribution: .PHONY .MAKE
	cd ${.CURDIR}/etc && ${IMAKEENV} make distribution
.else
_install=	${MAKE} -C ${.CURDIR} -f tools/bootstrap/mk/world.mk \
		DESTDIR=${_root} METALOG=${_root}.METALOG
_makefs=	umask 077 && ${_image_bin}/makefs
_spec=		sh ${_image_src}/metalog.sh ${_image_bin}/mtree
_ffs=		${_makefs} -F ${_stage}/image.spec -t ffs -o version=1
_ufs=		${_spec} ${_root} ${_root}.METALOG . ${_stage}/world.spec \
		>${_stage}/image.spec && ${_ffs}
_modules_ufs=	${_spec} ${_root}/modules ${_root}.METALOG ./modules \
		>${_stage}/image.spec && ${_ffs}

_image-tools: .PHONY .MAKE
	${MAKE} -C ${.CURDIR}/tools/bootstrap image-tools
.endif

# Keep the empty-password guest disks private. Never reuse an old root.
world-image: .PHONY _image-tools _prepare-image _stage-world _pack-world

_prepare-image: .USE .MAKE
	test ! -e ${_disk} && test ! -L ${_disk}
	mkdir -p ${IMAGEDIR}
	mkdir -m 700 ${_stage}
	mkdir ${_root}
	@# The manpages include both scsi.4 and SCSI.4.
	@if test -d ${_stage}/ROOT; then \
		echo "Set IMAGEDIR to a case-sensitive filesystem" >&2; \
		rmdir ${_root} ${_stage}; exit 1; \
	fi

_stage-world: .USE
	${_install} installworld
	${_install} distribution
	cd ${.CURDIR} && awk -f ${_image_src}/world-spec.awk >${_stage}/world.spec

_pack-world: .USE
# Only the pc64 vkernel disk needs a root device and a PC console.
.if ${TARGET_PLATFORM} == "pc64"
	sh ${_image_src}/configure.sh ${_root} /dev/vkd0
.endif
	${_ufs} -s 2g ${_disk} ${_root}

.if ${TARGET_PLATFORM} == "pc64" && ${TARGET_ARCH} == "x86_64"
_efi_boot=	BOOTX64.EFI
.include "pc64.mk"
.endif

.if defined(_efi_boot)
_pack-uefi: .USE
	mkdir -p ${_stage}/esp/EFI/BOOT
	cp ${_root}/boot/boot1.efi ${_stage}/esp/EFI/BOOT/${_efi_boot}
	${_makefs} -t msdos -s 64m \
	    -o fat_type=32,sectors_per_cluster=1,sectors_per_fat=1024,hidden_sectors=2048 \
	    ${_stage}/esp.img ${_stage}/esp
# Reserve 1 MiB for GPT, 64 MiB for the ESP and 1 MiB for disklabel64.
	${_ufs} -O 66m -M 2g -b 25% ${_disk} ${_root}
	dd if=${_stage}/esp.img of=${_disk} bs=1048576 seek=1 conv=notrunc
	${_image_bin}/uefi-boot.nx ${_disk}

_uefi-boot: .PHONY .MAKE
	${MAKE} -C ${_image_bin} -f ${.CURDIR}/tools/bootstrap/mk/boot.mk BOOTPROG=uefi-boot
.endif
