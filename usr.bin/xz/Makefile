PROG=	xz
MAN=	xz.1

LINKS=	${BINDIR}/xz ${BINDIR}/unxz
LINKS+=	${BINDIR}/xz ${BINDIR}/xzcat
LINKS+=	${BINDIR}/xz ${BINDIR}/lzma
LINKS+=	${BINDIR}/xz ${BINDIR}/unlzma
LINKS+=	${BINDIR}/xz ${BINDIR}/lzcat
MLINKS=	xz.1 unxz.1 \
	xz.1 xzcat.1 \
	xz.1 lzma.1 \
	xz.1 unlzma.1 \
	xz.1 lzcat.1

XZDIR=	${.CURDIR}/../../contrib/xz/src

.PATH: ${XZDIR}/xz
SRCS=	main.c args.c coder.c file_io.c hardware.c message.c \
	mytime.c sandbox.c options.c signals.c suffix.c util.c

.PATH: ${XZDIR}/common
SRCS+=	tuklib_open_stdxxx.c tuklib_progname.c tuklib_exit.c \
	tuklib_mbstr_fw.c tuklib_mbstr_nonprint.c \
	tuklib_mbstr_width.c tuklib_mbstr_wrap.c

# MAIN DECODER
SRCS+=	list.c

WARNS?=	3

CFLAGS+= -I${XZDIR}/common
LIBLZMADIR=	${.CURDIR}/../../lib/liblzma

#
# Use non threaded variant for crunchgen rescue
.if defined(RESCUE)
CFLAGS+= -DHAVE_CONFIG_H -I${.CURDIR}/../../lib/liblzma
DPADD=	${LIBLZMA}
LDADD=	-llzma
.else
# NOTE: different config than lib/liblzma/config.h
CFLAGS+=	-DHAVE_CONFIG_H -I${.CURDIR}
CFLAGS+=	-I${LZMADIR}/api
LZMADIR=	${XZDIR}/liblzma
SRCS+=		${XZMT_SRCS}
FLAGS_GROUPS=	threaded
threaded_FLAGS=	\
	-DTUKLIB_SYMBOL_PREFIX=lzma_ \
	-I${LZMADIR}/common \
	-I${LZMADIR}/check \
	-I${LZMADIR}/lz \
	-I${LZMADIR}/lzma \
	-I${LZMADIR}/rangecoder \
	-I${LZMADIR}/delta \
	-I${LZMADIR}/simple
threaded_FLAGS_FILES+=	${XZMT_SRCS}
.PATH: ${LZMADIR}/common ${LZMADIR}/check ${LZMADIR}/lz ${LZMADIR}/lzma
.PATH: ${LZMADIR}/rangecoder ${LZMADIR}/delta ${LZMADIR}/simple
.endif

# Subset of liblzma with threading enabled.

# CHECK
XZMT_SRCS+=	check.c crc32_fast.c crc64_fast.c sha256.c

# LIBLZMA COMMON REQUIRED
XZMT_SRCS+=	common.c block_util.c easy_preset.c filter_common.c \
		hardware_physmem.c index.c stream_flags_common.c \
		string_conversion.c vli_size.c

# LIBLZMA COMMON ENCODER
XZMT_SRCS+=	alone_encoder.c block_buffer_encoder.c block_encoder.c \
		block_header_encoder.c easy_buffer_encoder.c easy_encoder.c \
		easy_encoder_memusage.c filter_buffer_encoder.c filter_encoder.c \
		filter_flags_encoder.c index_encoder.c stream_buffer_encoder.c \
		stream_encoder.c stream_flags_encoder.c vli_encoder.c \
		microlzma_encoder.c

# LIBLZMA COMMON THREADS
XZMT_SRCS+=	stream_encoder_mt.c hardware_cputhreads.c outqueue.c \
		stream_decoder_mt.c

# LIBLZMA COMMON DECODER
XZMT_SRCS+=	alone_decoder.c auto_decoder.c block_buffer_decoder.c \
		block_decoder.c block_header_decoder.c easy_decoder_memusage.c \
		file_info.c filter_buffer_decoder.c filter_decoder.c \
		filter_flags_decoder.c index_decoder.c index_hash.c \
		stream_buffer_decoder.c stream_decoder.c stream_flags_decoder.c \
		vli_decoder.c microlzma_decoder.c

# LIBLZMA COMMON LZIP DECODER
XZMT_SRCS+=	lzip_decoder.c

# LIBLZMA LZ
XZMT_SRCS+=	lz_decoder.c lz_encoder_mf.c lz_encoder.c

# LIBLZMA LZMA
XZMT_SRCS+=	lzma_encoder_presets.c lzma_encoder.c lzma_encoder_optimum_fast.c \
		lzma_encoder_optimum_normal.c fastpos_table.c lzma_decoder.c

# LIBLZMA LZMA2
XZMT_SRCS+=	lzma2_decoder.c lzma2_encoder.c

# LIBLZMA RANGECODER
XZMT_SRCS+=	price_table.c

# LIBLZMA DELTA
XZMT_SRCS+=	delta_common.c delta_encoder.c delta_decoder.c

# LIBLZMA SIMPLE
XZMT_SRCS+=	simple_coder.c simple_encoder.c simple_decoder.c \
		x86.c powerpc.c ia64.c arm.c armthumb.c arm64.c sparc.c riscv.c

# COMMON
XZMT_SRCS+=	tuklib_physmem.c tuklib_cgroup.c tuklib_cpucores.c


.PATH: ${XZDIR}/scripts
SCRIPTS=	xzdiff xzgrep xzmore
MAN+=	${SCRIPTS:S/$/.1/g}
PKG_NAME!=	grep -w PACKAGE_NAME ${LIBLZMADIR}/config.h | awk -F\" '{print $$2}'
VERSION!=	grep -w VERSION ${LIBLZMADIR}/config.h | awk -F\" '{print $$2}'
PKG_BUG!=	grep -w PACKAGE_BUGREPORT ${LIBLZMADIR}/config.h | awk -F\" '{print $$2}'

${SCRIPTS}:	${.TARGET}.in
	sed -e s,@POSIX_SHELL@,/bin/sh,g	\
	    -e s,@xz@,xz,g			\
	    -e s,@PACKAGE_NAME@,${PKG_NAME:Q},g	\
	    -e s,@VERSION@,${VERSION:Q},g	\
	    -e s,@PACKAGE_BUGREPORT@,${PKG_BUG:Q},g ${.ALLSRC} > ${.TARGET}

CLEANFILES=	${SCRIPTS}

LINKS+=	${SCRIPTSDIR}/xzdiff ${SCRIPTSDIR}/xzcmp \
	${SCRIPTSDIR}/xzgrep ${SCRIPTSDIR}/xzegrep \
	${SCRIPTSDIR}/xzgrep ${SCRIPTSDIR}/xzfgrep \
	${SCRIPTSDIR}/xzdiff ${SCRIPTSDIR}/lzdiff \
	${SCRIPTSDIR}/xzdiff ${SCRIPTSDIR}/lzcmp \
	${SCRIPTSDIR}/xzgrep ${SCRIPTSDIR}/lzgrep \
	${SCRIPTSDIR}/xzgrep ${SCRIPTSDIR}/lzegrep \
	${SCRIPTSDIR}/xzgrep ${SCRIPTSDIR}/lzfgrep \
	${SCRIPTSDIR}/xzmore ${SCRIPTSDIR}/lzmore

MLINKS+=xzdiff.1 xzcmp.1 \
	xzgrep.1 xzegrep.1 \
	xzgrep.1 xzfgrep.1 \
	xzdiff.1 lzdiff.1 \
	xzdiff.1 lzcmp.1 \
	xzgrep.1 lzgrep.1 \
	xzgrep.1 lzegrep.1 \
	xzgrep.1 lzfgrep.1 \
	xzmore.1 lzmore.1

.include <bsd.prog.mk>
