/*
 * sigpipe: the test frontend must survive writing to a backend that is
 * gone.  When the backend crashes between two messages, the frontend's
 * next request goes to a pipe with no reader; that has to fail with
 * EPIPE, so the test reports the crash and cleans up, instead of being
 * killed by SIGPIPE with nothing printed.
 *
 * The backend cannot be made to die at that exact point, so after a
 * normal run of the test frontend this writes to a pipe whose reader is
 * closed, as the frontend would.
 */

#include <errno.h>
#include <string.h>
#include <unistd.h>

#include "check.h"
#include "inst.h"
#include "tfe.h"

static const struct tfe_step steps[] = {
	{ "welcome", "exit", NULL },
};

int
main(void)
{
	struct inst in;
	int used, status, fds[2];
	ssize_t n;

	if (inst_setup(&in, TEST_DIR "/survey.txt") != 0 ||
	    inst_start(&in, NULL) != 0) {
		inst_cleanup(&in);
		return (2);
	}
	inst_timeout(&in, 60);

	used = tfe_run(in.rendezvous, steps, 1, stdout);
	status = inst_wait(&in);
	inst_cleanup(&in);

	CHECK_MSG(used == 1, "used %d steps", used);
	CHECK_MSG(status == 0, "backend exit status %d", status);

	if (pipe(fds) != 0)
		return (2);
	close(fds[0]);
	n = write(fds[1], "R", 1);
	CHECK_MSG(n == -1 && errno == EPIPE, "write returned %zd (%s)",
	    n, n == -1 ? strerror(errno) : "no error");
	close(fds[1]);

	return (check_done());
}
