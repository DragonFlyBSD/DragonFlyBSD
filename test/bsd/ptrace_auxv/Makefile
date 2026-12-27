PROG=	ptrace_auxv
WARNS=		6
MAN=

.include <bsd.prog.mk>

# Run as root.  Only register a private copy of true(1).
check-resident: ${PROG}
	@set -e; \
	dir=$$(mktemp -d /tmp/ptrace_auxv.XXXXXX); \
	trap 'rm -f "$$dir/true"; rmdir "$$dir"' EXIT; \
	cp /usr/bin/true "$$dir/true"; \
	resident "$$dir/true"; \
	trap 'resident -d "$$dir/true"; rm -f "$$dir/true"; rmdir "$$dir"' EXIT; \
	./${PROG} "$$dir/true"
