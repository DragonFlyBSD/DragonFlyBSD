# VKERNEL64 module disks and bootable pc64 disks share the world staging rules.
modules-image: .PHONY _image-tools _prepare-image _pack-modules
bios-image: .PHONY _image-tools _pc-boot _prepare-image _stage-world _stage-pc _pack-bios
uefi-image: .PHONY _image-tools _uefi-boot _prepare-image _stage-world _stage-pc _pack-uefi

_pack-modules: .USE
	mkdir ${_root}/modules
	${_install} KERNCONF=VKERNEL64 KMODDIR=/modules installkernel
	test -s ${_root}/modules/vdisk.ko
	${_modules_ufs} -M 32m -b 10% ${_disk} ${_root}/modules

_stage-pc: .USE
	${_install} KERNCONF=X86_64_GENERIC installkernel
	test -s ${_root}/boot/kernel/nata.ko
	sh ${_image_src}/configure.sh ${_root} /dev/ad0s1a
	printf '%s\n' 'boot_serial="YES"' 'console="comconsole"' 'autoboot_delay="2"' \
	    'vfs.root.mountfrom="ufs:ad0s1a"' >${_root}/boot/loader.conf

_pack-bios: .USE
	printf '%s\n' '-h' >${_root}/boot.config
	${_ufs} -O 1m -M 2g -b 25% ${_disk} ${_root}
	${_image_bin}/pc-boot.nx ${_root}/boot/mbr ${_root}/boot/boot ${_disk}

_pc-boot: .PHONY .MAKE
	${MAKE} -C ${_image_bin} -f ${.CURDIR}/tools/bootstrap/mk/boot.mk BOOTPROG=pc-boot
