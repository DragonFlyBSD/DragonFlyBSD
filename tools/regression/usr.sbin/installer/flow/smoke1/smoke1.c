/*
 * smoke1: the backend starts in a test root, shows the welcome menu and
 * exits when asked to.  Only the command table is read.
 */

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
	int used, status;

	if (inst_setup(&in, TEST_DIR "/survey.txt") != 0 ||
	    inst_start(&in, NULL) != 0) {
		inst_cleanup(&in);
		return (2);
	}
	inst_timeout(&in, 60);

	used = tfe_run(in.rendezvous, steps, 1, stdout);
	status = inst_wait(&in);

	CHECK_MSG(used == 1, "used %d steps", used);
	CHECK_MSG(status == 0, "backend exit status %d", status);
	CHECK(inst_compare(&in, NULL, TEST_DIR "/commands.expected") == 0);

	inst_cleanup(&in);
	return (check_done());
}
