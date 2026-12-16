/*
 * utilities: the Live CD Utilities menu and its Disk Utilities.
 *
 * "Wipe out the start of a primary partition" must ask for the disk
 * each time, whatever was selected before:
 *
 * wipe_slice_fresh     straight after the backend starts, with no disk
 *                      selected;
 * wipe_slice_again     after "Wipe out the start of a disk" in the same
 *                      visit to the menu, which leaves its disk
 *                      selected;
 * wipe_slice_resurvey  after a disk was selected and the Live CD
 *                      Utilities menu surveyed the disks again, which
 *                      frees the old ones.
 *
 * Each ends by wiping the start of da0s1.
 *
 * A command's output is logged, one "| line" per line, whether or not
 * its last line ends with a newline.  The command is dd from "Wipe out
 * the start of a disk", given two lines of output:
 *
 * output_terminated    "16+0 records in\n16+0 records out\n"
 * output_unterminated  "16+0 records in\n16+0 records out"
 *
 * The log is read from the backend's stderr (backend.out in the test
 * root), which i_log() writes too.
 */

#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "cases.h"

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

static const struct tfe_step wipe_disk[] = {
	{ "welcome", "utilities", NULL },
	{ "utilities_menu", "diskutil", NULL },
	{ "utilities_menu", "wipe_start_of_disk", NULL },
	{ "select_disk", "da0", NULL },
	{ "confirm_dangerous_action", "ok", NULL },
	{ "inform", "ok", NULL },	/* "... successfully wiped." */
	{ "utilities_menu", "cancel", NULL },
	{ "utilities_menu", "cancel", NULL },
	{ "welcome", "exit", NULL },
};

/* The command output in the backend's log ("| " lines) is dd's. */
static int
dd_output_logged(const struct inst *in)
{
	char path[PATH_MAX], line[512], lines[1024];
	FILE *f;
	int n = 0;

	lines[0] = '\0';
	snprintf(path, sizeof(path), "%sbackend.out", in->root);
	if ((f = fopen(path, "r")) == NULL)
		return (1);
	while (fgets(line, sizeof(line), f) != NULL) {
		if (strncmp(line, "| ", 2) == 0) {
			strlcat(lines, line, sizeof(lines));
			n++;
		}
	}
	fclose(f);
	if (n == 2 &&
	    strcmp(lines, "| 16+0 records in\n| 16+0 records out\n") == 0)
		return (0);
	fprintf(stderr, "%d output lines logged:\n%s", n, lines);
	return (1);
}

static const struct test_case cases[] = {
	{ "wipe_slice_fresh", STEPS(fresh) },
	{ "wipe_slice_again", STEPS(again) },
	{ "wipe_slice_resurvey", STEPS(resurvey) },
	{ "output_terminated", STEPS(wipe_disk),
	    .output = { "dd", "16+0 records in\n16+0 records out\n" },
	    .check = dd_output_logged },
	{ "output_unterminated", STEPS(wipe_disk),
	    .output = { "dd", "16+0 records in\n16+0 records out" },
	    .check = dd_output_logged },
};

int
main(int argc, char **argv)
{
	return (run_cases(argc, argv, cases, NELEM(cases)));
}
