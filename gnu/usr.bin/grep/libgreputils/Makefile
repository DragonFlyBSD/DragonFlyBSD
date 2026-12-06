.include "../Makefile.inc"

LIB=		greputils
INTERNALLIB=	true

CONTRIBDIR=	${BASEDIR}/lib
.PATH:		${CONTRIBDIR} \
		${CONTRIBDIR}/glthread \
		${CONTRIBDIR}/malloc \
		${CONTRIBDIR}/unicase \
		${CONTRIBDIR}/unictype \
		${CONTRIBDIR}/unistr \
		${CONTRIBDIR}/uniwidth

CFLAGS+=	-I${CONTRIBDIR} -I${.CURDIR} -I${.OBJDIR}
CFLAGS+=	-DHAVE_CONFIG_H

.if defined(BOOTSTRAPPING)
CFLAGS+=	-DBOOTSTRAPPING
.endif

SRCS=		argmatch.c \
		argmatch.c \
		basename-lgpl.c \
		btoc32.c \
		c-stack.c \
		c-strcasecmp.c \
		c32_apply_type_test.c \
		c32_get_type_test.c \
		c32isalnum.c \
		c32isalpha.c \
		c32isblank.c \
		c32iscntrl.c \
		c32isdigit.c \
		c32isgraph.c \
		c32islower.c \
		c32isprint.c \
		c32ispunct.c \
		c32isspace.c \
		c32isupper.c \
		c32isxdigit.c \
		c32rtomb.c \
		c32tob.c \
		c32tolower.c \
		c32toupper.c \
		chdir-long.c \
		cloexec.c \
		close-stream.c \
		closeout.c \
		colorize-posix.c \
		creat-safer.c \
		cycle-check.c \
		dfa.c \
		dirname-lgpl.c \
		dup-safer.c \
		error.c \
		exclude.c \
		exitfail.c \
		fd-safer.c \
		filenamecat-lgpl.c \
		fnmatch.c \
		fopen.c \
		free.c \
		fts.c \
		getopt.c \
		getopt1.c \
		lock.c \
		once.c \
		hard-locale.c \
		hash.c \
		i-ring.c \
		iswdigit.c \
		iswxdigit.c \
		localcharset.c \
		localeinfo.c \
		dynarray_at_failure.c \
		dynarray_emplace_enlarge.c \
		dynarray_finalize.c \
		dynarray_resize.c \
		dynarray_resize_clear.c \
		malloca.c \
		mbrtoc32.c \
		mbscasecmp.c \
		mbsrtoc32s-state.c \
		mbsrtoc32s.c \
		memchr2.c \
		nl_langinfo.c \
		obstack.c \
		open-safer.c \
		openat-die.c \
		openat-proc.c \
		openat-safer.c \
		opendirat.c \
		pipe-safer.c \
		quotearg.c \
		rawmemchr.c \
		regex.c \
		safe-read.c \
		save-cwd.c \
		setlocale-lock.c \
		setlocale_null-unlocked.c \
		setlocale_null.c \
		sigsegv.c \
		stackvma.c \
		str_endswith.c \
		strerror-override.c \
		strerror.c \
		stripslash.c \
		strnlen1.c \
		strstr.c \
		strtoll.c \
		tolower.c \
		toupper.c \
		ctype_alnum.c \
		ctype_alpha.c \
		ctype_blank.c \
		ctype_cntrl.c \
		ctype_digit.c \
		ctype_graph.c \
		ctype_lower.c \
		ctype_print.c \
		ctype_punct.c \
		ctype_space.c \
		ctype_upper.c \
		ctype_xdigit.c \
		u32-chr.c \
		u32-cpy.c \
		u32-pcpy.c \
		u32-strcat.c \
		u32-strlen.c \
		version-etc-fsf.c \
		version-etc.c \
		wmempcpy.c \
		xalloc-die.c \
		xmalloc.c \
		xstrtoimax.c \
		xstrtol.c \
		xstrtoul.c

# sources that produces empty objects
#SRCS+=		binary-io.c \
		bitrotate.c \
		c-ctype.c \
		fd-hook.c \
		threadlib.c \
		ialloc.c \
		mbszero.c \
		mcel.c \
		same-inode.c \
		stat-time.c \
		stdlib.c \
		unistd.c \
		wctype-h.c \
		xbinary-io.c

.include <bsd.lib.mk>
