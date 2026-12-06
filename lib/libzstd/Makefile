# $FreeBSD$

LIB=		private_zstd
SHLIBDIR?=	/lib
WARNS?=		4
PRIVATELIB=

SRCS=	cover.c \
	debug.c \
	divsufsort.c \
	entropy_common.c \
	error_private.c \
	fastcover.c \
	fse_compress.c \
	fse_decompress.c \
	hist.c \
	huf_compress.c \
	huf_decompress.c \
	pool.c \
	threading.c \
	xxhash.c \
	zdict.c \
	zstd_common.c \
	zstd_compress.c \
	zstd_compress_literals.c \
	zstd_compress_sequences.c \
	zstd_compress_superblock.c \
	zstd_ddict.c \
	zstd_decompress.c \
	zstd_decompress_block.c \
	zstd_double_fast.c \
	zstd_fast.c \
	zstd_lazy.c \
	zstd_ldm.c \
	zstd_opt.c \
	zstd_preSplit.c \
	zstdmt_compress.c

INCS=		zstd.h
INCSDIR=	${INCLUDEDIR}/priv/zstd

CFLAGS+=	-I${ZSTDDIR}/lib -I${ZSTDDIR}/lib/common \
		-DXXH_NAMESPACE=ZSTD_ \
		-DZSTD_LEGACY_SUPPORT=0 \
		-DDEBUGLEVEL=0 \
		-Wa,--noexecstack

ZSTDDIR=	${.CURDIR}/../../contrib/zstd
.PATH:	${ZSTDDIR}/lib/common ${ZSTDDIR}/lib/compress \
	${ZSTDDIR}/lib/decompress ${ZSTDDIR}/lib/dictBuilder ${ZSTDDIR}/lib

VERSION_DEF=	${.CURDIR}/Versions.def
SYMBOL_MAPS=	${.CURDIR}/Symbol.map

# GCC's SSE intrinsic headers trigger -Wcast-qual.
CWARNFLAGS+=	-Wno-system-headers

.include <bsd.lib.mk>
