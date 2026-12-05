LIB=	lzma
LZMADIR=	${.CURDIR}/../../contrib/xz/src/liblzma

.PATH: ${LZMADIR}/api/lzma
MAININCS=	../lzma.h
LZMAINCS=	base.h \
		bcj.h \
		block.h \
		check.h \
		container.h \
		delta.h \
		filter.h \
		hardware.h \
		index.h \
		index_hash.h \
		lzma12.h \
		stream_flags.h \
		version.h \
		vli.h
LZMAINCSDIR=	${INCLUDEDIR}/lzma
INCSGROUPS=	MAININCS LZMAINCS

.PATH: ${LZMADIR}/../common
SRCS+=	tuklib_physmem.c \
	tuklib_cgroup.c

.PATH: ${LZMADIR}/common

# REQUIRED
SRCS+=	common.c \
	block_util.c \
	easy_preset.c \
	filter_common.c \
	hardware_physmem.c \
	index.c \
	stream_flags_common.c \
	string_conversion.c \
	vli_size.c

# MAIN_ENCODER
SRCS+=	alone_encoder.c \
	block_buffer_encoder.c \
	block_encoder.c \
	block_header_encoder.c \
	easy_buffer_encoder.c \
	easy_encoder.c \
	easy_encoder_memusage.c \
	filter_buffer_encoder.c \
	filter_encoder.c \
	filter_flags_encoder.c \
	index_encoder.c \
	stream_buffer_encoder.c \
	stream_encoder.c \
	stream_flags_encoder.c \
	vli_encoder.c

# MICROLZMA ENCODER
SRCS+=	microlzma_encoder.c

# MAIN_DECODER
SRCS+=	alone_decoder.c \
	auto_decoder.c \
	block_buffer_decoder.c \
	block_decoder.c \
	block_header_decoder.c \
	easy_decoder_memusage.c \
	file_info.c \
	filter_buffer_decoder.c \
	filter_decoder.c \
	filter_flags_decoder.c \
	index_decoder.c \
	index_hash.c \
	stream_buffer_decoder.c \
	stream_decoder.c \
	stream_flags_decoder.c \
	vli_decoder.c

# MICROLZMA DECODER
SRCS+=	microlzma_decoder.c

# LZIP DECODER
SRCS+=	lzip_decoder.c

# only for multi-threaded version (used directly in usr.bin/xz)
#	hardware_cputhreads.c
#	outqueue.c
#	stream_decoder_mt.c
#	stream_encoder_mt.c



.PATH: ${LZMADIR}/check
# REQUIRED
SRCS+=	check.c

# NOT COND_SMALL
SRCS+=	crc32_fast.c

# NOT COND SMALL x86_64
SRCS+=	crc64_fast.c

# COND_CHECK_SHA256 and COND_INTERNAL_SHA256
SRCS+=	sha256.c



.PATH: ${LZMADIR}/lz
# LZ ENCODER
SRCS+=	lz_encoder.c \
	lz_encoder_mf.c

# LZ DECODER
SRCS+=	lz_decoder.c



.PATH: ${LZMADIR}/lzma
# REQUIRED
SRCS+=	lzma_encoder_presets.c

# ENCODER LZMA1
SRCS+=	lzma_encoder.c \
	lzma_encoder_optimum_fast.c \
	lzma_encoder_optimum_normal.c

# NOT COND_SMALL
SRCS+=	fastpos_table.c

# DECODER LZMA1
SRCS+=	lzma_decoder.c

# ENCODER LZMA2
SRCS+=	lzma2_encoder.c

# DECODER LZMA2
SRCS+=	lzma2_decoder.c



.PATH: ${LZMADIR}/rangecoder
# ENCODER LZMA1
SRCS+=	price_table.c



.PATH: ${LZMADIR}/delta
# REQUIRED
SRCS+=	delta_common.c

# DELTA ENCODER
SRCS+=	delta_encoder.c

# DELTA DECODER
SRCS+=	delta_decoder.c



.PATH: ${LZMADIR}/simple
# REQUIRED
SRCS+=	simple_coder.c

# SIMPLE ENCODER
SRCS+=	simple_encoder.c

# SIMPLE DECODER
SRCS+=	simple_decoder.c

# X86_64
SRCS+=	x86.c

# POWERPC
SRCS+=	powerpc.c

# IA64
SRCS+=	ia64.c

# ARM
SRCS+=	arm.c

# ARMTHUMB
SRCS+=	armthumb.c

# ARM64
SRCS+=	arm64.c

# SPARC
SRCS+=	sparc.c

# RISCV
SRCS+=	riscv.c


WARNS?=	3

CFLAGS+= -DHAVE_CONFIG_H -DTUKLIB_SYMBOL_PREFIX=lzma_ \
	-I${.CURDIR} \
	-I${LZMADIR}/api \
	-I${LZMADIR}/common \
	-I${LZMADIR}/check \
	-I${LZMADIR}/lz \
	-I${LZMADIR}/rangecoder \
	-I${LZMADIR}/lzma \
	-I${LZMADIR}/delta \
	-I${LZMADIR}/simple \
	-I${LZMADIR}/../common

FILES=		liblzma.pc
FILESDIR=	${LIBDATADIR}/pkgconfig

VERSION_DEF=	${.CURDIR}/Versions.def
SYMBOL_MAPS=	${.CURDIR}/Symbol.map

.include <bsd.lib.mk>
