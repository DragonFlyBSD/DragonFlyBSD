# mtree and install resolve accounts against the target's passwd and group files.
FLAGS_GROUPS+=	accounts
accounts_FLAGS_FILES=	pwcache.c getid.c
accounts_FLAGS=	-I${MTREE} -DHAVE_NETDB_H -include ${BOOTSTRAP}/compat/pwcache.h
COMPAT_SRCS=	${accounts_FLAGS_FILES}

.if ${.MAKE.OS} == "Linux"
# Use DragonFly's hash format for databases read by the target.
.PATH: ${SRCTOP}/lib/libc/db/hash ${BOOTSTRAP}/compat/linux
FLAGS_GROUPS+=	db
db_FLAGS=	-include ${BOOTSTRAP}/compat/linux/defs.h
db_FLAGS_FILES=	hash.c hash_bigkey.c hash_buf.c hash_func.c hash_log2.c \
		hash_page.c getcap.c dbopen.c
COMPAT_SRCS+=	${db_FLAGS_FILES}
.endif

# Search libc first because mtree has an unrelated hash.c.
.PATH: ${SRCTOP}/lib/libc/gen ${MTREE}

# The in-tree lorder and tsort are not available at stage zero.
${LIBDFCOMPAT}: ${COMPAT_SRCS:R:S/$/.no/}
	${NXAR} rcs ${.TARGET} ${.ALLSRC}

.for file in ${COMPAT_SRCS:R}
.sinclude "${file}.d"
.endfor
