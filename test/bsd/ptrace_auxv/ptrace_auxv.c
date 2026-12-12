/* Read the initial ELF auxiliary vector across fork and exec. */
#include <sys/types.h>
#include <sys/ptrace.h>
#include <sys/wait.h>

#include <elf.h>
#include <err.h>
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static void *
check_auxv(pid_t pid, int sig)
{
	Elf_Auxinfo auxv[AT_COUNT + 1];
	struct ptrace_io_desc io;
	unsigned char tail[2];
	void *entry = NULL;
	int status, pagesz;
	size_t i, size;

	if (waitpid(pid, &status, 0) != pid)
		err(1, "waitpid");
	if (!WIFSTOPPED(status) || WSTOPSIG(status) != sig)
		errx(1, "unexpected wait status %#x", status);

	io.piod_op = PIOD_READ_AUXV;
	io.piod_offs = NULL;
	io.piod_addr = auxv;
	io.piod_len = sizeof(auxv);
	if (ptrace(PT_IO, pid, (caddr_t)&io, 0) == -1) {
		if (errno == EIO)
			goto resume;
		err(1, "PIOD_READ_AUXV");
	}
	size = AT_COUNT * sizeof(auxv[0]);
	if (io.piod_len != size)
		errx(1, "unexpected length %zu", io.piod_len);

	pagesz = 0;
	for (i = 0; i < AT_COUNT && auxv[i].a_type != AT_NULL; ++i) {
		if (auxv[i].a_type == AT_ENTRY)
			entry = auxv[i].a_un.a_ptr;
		if (auxv[i].a_type == AT_PAGESZ)
			pagesz = auxv[i].a_un.a_val == getpagesize();
	}
	if (entry == NULL || !pagesz || i == AT_COUNT)
		errx(1, "invalid auxiliary vector");

	io.piod_offs = (void *)(size - 1);
	io.piod_addr = tail;
	io.piod_len = sizeof(tail);
	if (ptrace(PT_IO, pid, (caddr_t)&io, 0) == -1)
		err(1, "short read");
	if (io.piod_len != 1 || tail[0] != ((unsigned char *)auxv)[size - 1])
		errx(1, "invalid short read");

	io.piod_offs = (void *)size;
	io.piod_len = sizeof(tail);
	if (ptrace(PT_IO, pid, (caddr_t)&io, 0) == -1 || io.piod_len != 0)
		errx(1, "expected EOF");
	io.piod_offs = (void *)UINTPTR_MAX;
	io.piod_len = sizeof(tail);
	if (ptrace(PT_IO, pid, (caddr_t)&io, 0) != -1 || errno != EIO)
		errx(1, "out-of-range offset did not return EIO");

resume:
	if (ptrace(PT_CONTINUE, pid, (caddr_t)1, 0) == -1)
		err(1, "PT_CONTINUE");
	return entry;
}

int
main(int argc, char **argv)
{
	const char *path;
	void *before, *after;
	pid_t pid;
	int status;

	if (argc > 2)
		errx(1, "usage: %s [resident-program]", argv[0]);
	path = argc == 2 ? argv[1] : "/usr/bin/true";
	pid = fork();
	if (pid == -1)
		err(1, "fork");
	if (pid == 0) {
		if (ptrace(PT_TRACE_ME, 0, NULL, 0) == -1)
			err(1, "PT_TRACE_ME");
		if (setenv("AUXV_TEST", "changed", 1) != 0)
			err(1, "setenv");
		setproctitle("auxv test");
		if (raise(SIGSTOP) != 0)
			errx(1, "raise");
		execl(path, path, (char *)NULL);
		err(1, "execl");
	}

	before = check_auxv(pid, SIGSTOP);
	after = check_auxv(pid, SIGTRAP);
	if (waitpid(pid, &status, 0) != pid)
		err(1, "waitpid");
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
		errx(1, "unexpected exit status %#x", status);
	if (before == NULL)
		errx(1, "missing auxiliary vector after fork");
	if (argc == 2) {
		if (after != NULL)
			errx(1, "expected EIO for resident image");
	} else if (after == NULL || after == before) {
		errx(1, "expected a different AT_ENTRY after exec");
	}
	puts("PIOD_READ_AUXV passed");
	return 0;
}
