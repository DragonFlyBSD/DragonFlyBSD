# $FreeBSD: head/sys/boot/efi/loader/Makefile 296769 2016-03-12 21:44:33Z emaste $

.include <bsd.dragonfly.mk>

PROG=		loader.sym
INTERNALPROG=
NOMAN=
WARNS?=		3

# architecture-specific loader code
SRCS=	autoload.c \
	bootinfo.c \
	conf.c \
	copy.c \
	devicename.c \
	efi_main.c \
	i386_module.c \
	main.c \
	nextboot_efi.c \
	self_reloc.c \
	smbios.c \
	vers.c

.PATH: ${.CURDIR}/arch/${MACHINE}
# For smbios.c and i386_module.c
.PATH: ${.CURDIR}/../../pc32/libi386
.include "${.CURDIR}/arch/${MACHINE}/Makefile.inc"

BOOT_DLOADER=	yes

# DO NOT USE -static, this is a special case
.undef NOSHARED

CFLAGS+=	-I${.CURDIR}
CFLAGS+=	-I${.CURDIR}/arch/${MACHINE}
CFLAGS+=	-I${.CURDIR}/../include
CFLAGS+=	-I${DF.SRCTOP}/sys/contrib/dev/acpica/source/include
CFLAGS+=	-I${DF.SRCTOP}/sys
CFLAGS+=	-I${.CURDIR}/../../pc32/libi386
CFLAGS+=	-I${.CURDIR}/../../dloader
CFLAGS+=	-I${.CURDIR}/../../../lib
CFLAGS+=	-DNO_PCI -DEFI

.if defined(EFI_STAGING_SIZE)
CFLAGS+=	-DEFI_STAGING_SIZE=${EFI_STAGING_SIZE}
.endif

# Always add MI sources
.PATH:		${.CURDIR}/../../common
.include	"${.CURDIR}/../../common/Makefile.inc"
CFLAGS+=	-I${.CURDIR}/../../common

FILES+=	loader.efi
FILESMODE_loader.efi=	${BINMODE}

LDSCRIPT=	${.CURDIR}/arch/${MACHINE}/ldscript.${MACHINE}
LDFLAGS+=	-Wl,-T${LDSCRIPT} -Wl,-Bsymbolic -shared
# This is a shared link, but the loader has no dynamic linker to resolve
# symbols, so fail instead of emitting a PLT/dynamic reference.
LDFLAGS+=	-Wl,-z,defs
# loader.sym never unwinds and .eh_frame_hdr is not copied to loader.efi;
# so skip it.
LDFLAGS+=	-Wl,--no-eh-frame-hdr

CLEANFILES+=	vers.c loader.efi

NEWVERSWHAT=	"EFI loader" ${MACHINE}

vers.c:	${.CURDIR}/../../common/newvers.sh ${.CURDIR}/version
	sh ${.CURDIR}/../../common/newvers.sh ${.CURDIR}/version ${NEWVERSWHAT}

NM?=		nm
OBJCOPY?=	objcopy

.if ${MACHINE_ARCH} == "x86_64"
EFI_TARGET=	pei-x86-64
.else
EFI_TARGET=	binary
.endif

all: loader.efi

loader.efi: ${PROG}
	if ${NM} ${.ALLSRC} | grep ' U '; then \
		echo "Undefined symbols in ${.ALLSRC}"; \
		exit 1; \
	fi
	# No "-j .eh_frame", otherwise the loader doesn't run.
	${OBJCOPY} -j .peheader -j .text -j .sdata -j .data \
		-j .dynamic -j .dynsym -j .rel.dyn \
		-j .rela.dyn -j .reloc -j set_Xcommand_set \
		${EFI_GOLD_OBJCOPY_FLAGS} --subsystem efi-app \
		--output-target=${EFI_TARGET} ${.ALLSRC} ${.TARGET}

LIBEFI=		${.OBJDIR}/../libefi/libefi.a
LIBDLOADER=	${.OBJDIR}/../../dloader/libdloader.a
LIBSTAND=	${.OBJDIR}/../../../lib/libstand.a

DPADD=		${LIBEFI} ${LIBDLOADER} ${LIBSTAND} ${LDSCRIPT}
LDADD=		${LIBEFI} ${LIBDLOADER} ${LIBSTAND}

.include <bsd.prog.mk>
