/*
 * wipe_slice: "Wipe out the start of a primary partition" from the
 * Disk Utilities menu.  The backend must ask for the disk each time,
 * whatever was selected before:
 *
 * fresh     straight after the backend starts, with no disk selected;
 * again     after "Wipe out the start of a disk" in the same visit to
 *           the menu, which leaves its disk selected;
 * resurvey  after a disk was selected and the Live CD Utilities menu
 *           surveyed the disks again, which frees the old ones.
 *
 * Each case ends by wiping the start of da0s1.
 */

#include <stdio.h>

#include "check.h"
#include "inst.h"
#include "tfe.h"

#define NELEM(a)	((int)(sizeof(a) / sizeof((a)[0])))

static const struct tfe_step fresh[] = {
	{ "welcome", "utilities", NULL },
	{ "utilities_menu", "diskutil", NULL },
	{ "utilities_menu", "wipe_start_of_slice", NULL },
	{ "select_disk", "da0", NULL },
	{ "select_slice", "1", NULL },
	{ "confirm_dangerous_action", "ok", NULL },
	{ "inform", "ok", NULL },
	{ "utilities_menu", "cancel", NULL },	/* Disk Utilities */
	{ "utilities_menu", "cancel", NULL },	/* Live CD Utilities */
	{ "welcome", "exit", NULL },
};

static const struct tfe_step again[] = {
	{ "welcome", "utilities", NULL },
	{ "utilities_menu", "diskutil", NULL },
	{ "utilities_menu", "wipe_start_of_disk", NULL },
	{ "select_disk", "da0", NULL },
	{ "confirm_dangerous_action", "ok", NULL },
	{ "inform", "ok", NULL },
	{ "utilities_menu", "wipe_start_of_slice", NULL },
	{ "select_disk", "da0", NULL },
	{ "select_slice", "1", NULL },
	{ "confirm_dangerous_action", "ok", NULL },
	{ "inform", "ok", NULL },
	{ "utilities_menu", "cancel", NULL },
	{ "utilities_menu", "cancel", NULL },
	{ "welcome", "exit", NULL },
};

static const struct tfe_step resurvey[] = {
	{ "welcome", "utilities", NULL },
	{ "utilities_menu", "diskutil", NULL },
	{ "utilities_menu", "wipe_start_of_disk", NULL },
	{ "select_disk", "da0", NULL },
	{ "confirm_dangerous_action", "cancel", NULL },
	{ "utilities_menu", "cancel", NULL },	/* surveys again */
	{ "utilities_menu", "diskutil", NULL },
	{ "utilities_menu", "wipe_start_of_slice", NULL },
	{ "select_disk", "da0", NULL },
	{ "select_slice", "1", NULL },
	{ "confirm_dangerous_action", "ok", NULL },
	{ "inform", "ok", NULL },
	{ "utilities_menu", "cancel", NULL },
	{ "utilities_menu", "cancel", NULL },
	{ "welcome", "exit", NULL },
};

static const struct {
	const char		*name;
	const struct tfe_step	*steps;
	int			 nsteps;
	const char		*expected;
} cases[] = {
	{ "fresh", fresh, NELEM(fresh), TEST_DIR "/fresh.expected" },
	{ "again", again, NELEM(again), TEST_DIR "/again.expected" },
	{ "resurvey", resurvey, NELEM(resurvey),
	    TEST_DIR "/resurvey.expected" },
};

int
main(void)
{
	struct inst in;
	int i, used, status;

	setvbuf(stdout, NULL, _IOLBF, 0);
	for (i = 0; i < NELEM(cases); i++) {
		printf("== %s\n", cases[i].name);
		if (inst_setup(&in, TEST_DIR "/survey.txt") != 0 ||
		    inst_start(&in, NULL) != 0) {
			inst_cleanup(&in);
			return (2);
		}
		inst_timeout(&in, 60);

		used = tfe_run(in.rendezvous, cases[i].steps,
		    cases[i].nsteps, stdout);
		status = inst_wait(&in);

		CHECK_MSG(used == cases[i].nsteps, "%s: used %d of %d steps",
		    cases[i].name, used, cases[i].nsteps);
		CHECK_MSG(status == 0, "%s: backend exit status %d",
		    cases[i].name, status);
		CHECK_MSG(inst_compare(&in, NULL, cases[i].expected) == 0,
		    "%s: commands", cases[i].name);

		inst_cleanup(&in);
	}
	return (check_done());
}
