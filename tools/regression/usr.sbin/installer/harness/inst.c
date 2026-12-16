/*
 * inst: run the installer's backend in a test root.  See inst.h.
 */

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include <err.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "libdfui/dfui.h"
#include "flow.h"

#include "inst.h"

#ifndef INST_HARNESS_DIR
#error INST_HARNESS_DIR must be set
#endif
#ifndef INST_SRCTOP
#error INST_SRCTOP must be set
#endif

#define ROOT_TEMPLATE	"/tmp/insttest.XXXXXX"

static pid_t timeout_pid;

int
inst_setup(struct inst *in, const char *survey)
{
	char *cmd;
	int r;

	memset(in, 0, sizeof(*in));
	strlcpy(in->root, ROOT_TEMPLATE, sizeof(in->root));
	if (mkdtemp(in->root) == NULL) {
		warn("mkdtemp");
		return (-1);
	}
	strlcat(in->root, "/", sizeof(in->root));
	snprintf(in->log, sizeof(in->log), "%scommands.log", in->root);
	snprintf(in->rendezvous, sizeof(in->rendezvous), "insttest%d",
	    (int)getpid());

	asprintf(&cmd, "sh %s/mkroot.sh %s %s", INST_HARNESS_DIR,
	    in->root, INST_SRCTOP);
	r = system(cmd);
	free(cmd);
	if (r != 0) {
		warnx("mkroot.sh failed");
		return (-1);
	}
	if ((survey != NULL ?
	    setenv("INSTALLER_SURVEY_FILE", survey, 1) :
	    unsetenv("INSTALLER_SURVEY_FILE")) != 0 ||
	    setenv("INSTALLER_TEST_ROOT", in->root, 1) != 0 ||
	    setenv("INSTALLER_TEST_LOG", in->log, 1) != 0)
		return (-1);
	return (0);
}

int
inst_output(const struct inst *in, const char *cmd, const char *text)
{
	char path[PATH_MAX];
	FILE *f;

	snprintf(path, sizeof(path), "%s.output", in->root);
	if (mkdir(path, 0755) != 0 && errno != EEXIST)
		return (-1);
	snprintf(path, sizeof(path), "%s.output/%s", in->root, cmd);
	if ((f = fopen(path, "w")) == NULL)
		return (-1);
	fputs(text, f);
	return (fclose(f));
}

int
inst_start(struct inst *in, const char *fail)
{
	char out[PATH_MAX];

	/* Without a list, one given in the environment applies. */
	if (fail != NULL)
		setenv("INSTALLER_TEST_FAIL", fail, 1);
	setenv("PATH", "/bin:/usr/bin:/sbin:/usr/sbin", 1);

	/* The backend can exit(), which flushes inherited buffers. */
	fflush(NULL);
	switch (in->pid = fork()) {
	case -1:
		warn("fork");
		return (-1);
	case 0:
		/*
		 * The backend, as main() would start it, in the test root
		 * (a core lands there), with its output aside, and with
		 * SIGPIPE back to its default after an earlier tfe_run().
		 */
		signal(SIGPIPE, SIG_DFL);
		snprintf(out, sizeof(out), "%sbackend.out", in->root);
		if (chdir(in->root) != 0 ||
		    freopen(out, "w", stdout) == NULL ||
		    dup2(fileno(stdout), STDERR_FILENO) < 0)
			_exit(2);
		_exit(flow(DFUI_TRANSPORT_NPIPE, in->rendezvous, in->root, 0) ?
		    5 : 0);
	default:
		return (0);
	}
}

int
inst_wait(struct inst *in)
{
	int status;

	if (in->pid <= 0 || waitpid(in->pid, &status, 0) < 0)
		return (-1);
	in->pid = 0;
	return (WIFEXITED(status) ? WEXITSTATUS(status) : -1);
}

static void
on_timeout(int sig __unused)
{
	if (timeout_pid > 0)
		kill(timeout_pid, SIGKILL);
	_exit(2);
}

void
inst_timeout(struct inst *in, int seconds)
{
	timeout_pid = in->pid;
	signal(SIGALRM, on_timeout);
	alarm(seconds);
}

int
inst_compare(const struct inst *in, const char *path, const char *expected)
{
	char *cmd;
	int r;

	asprintf(&cmd, "diff -u %s %s%s >&2", expected,
	    path != NULL ? in->root : "", path != NULL ? path : in->log);
	r = system(cmd);
	free(cmd);
	return (r == 0 ? 0 : 1);
}

void
inst_cleanup(struct inst *in)
{
	char *cmd;

	if (in->pid > 0) {
		kill(in->pid, SIGKILL);
		inst_wait(in);
	}
	/*
	 * The named pipes are made by the backend under /tmp, and until it
	 * has read its command table it writes its log and the table
	 * reader's output there too.
	 */
	asprintf(&cmd, "rm -f /tmp/dfui.%s.to_fe /tmp/dfui.%s.from_fe "
	    "/tmp/install.log /tmp/extracted_vars.txt",
	    in->rendezvous, in->rendezvous);
	system(cmd);
	free(cmd);
	if (getenv("INSTALLER_TEST_KEEP") != NULL) {
		fprintf(stderr, "kept %s\n", in->root);
		return;
	}
	if (strncmp(in->root, "/tmp/insttest.", 14) == 0) {
		asprintf(&cmd, "rm -rf %s", in->root);
		system(cmd);
		free(cmd);
	}
}
