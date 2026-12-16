/*
 * cmd_output: a command's output is logged, one "| line" per line,
 * whether or not its last line ends with a newline.  The command is dd
 * from "Wipe out the start of a disk", given two lines of output:
 *
 * terminated    "16+0 records in\n16+0 records out\n"
 * unterminated  "16+0 records in\n16+0 records out"
 *
 * The log is read from the backend's stderr (backend.out in the test
 * root), which i_log() writes too.
 */

#include <sys/stat.h>

#include <stdio.h>
#include <string.h>

#include "check.h"
#include "inst.h"
#include "tfe.h"

#define NELEM(a)	((int)(sizeof(a) / sizeof((a)[0])))

static const struct tfe_step steps[] = {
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

static const struct {
	const char	*name;
	const char	*output;
} cases[] = {
	{ "terminated", "16+0 records in\n16+0 records out\n" },
	{ "unterminated", "16+0 records in\n16+0 records out" },
};

/* Write the output the stub prints for a command. */
static int
give_output(const struct inst *in, const char *cmd, const char *output)
{
	char path[PATH_MAX];
	FILE *f;

	snprintf(path, sizeof(path), "%s.output", in->root);
	if (mkdir(path, 0755) != 0)
		return (-1);
	snprintf(path, sizeof(path), "%s.output/%s", in->root, cmd);
	if ((f = fopen(path, "w")) == NULL)
		return (-1);
	fputs(output, f);
	return (fclose(f));
}

/* The lines of the backend's log that hold command output ("| "). */
static int
output_lines(const struct inst *in, char *buf, size_t size)
{
	char path[PATH_MAX], line[512];
	FILE *f;
	int n = 0;

	buf[0] = '\0';
	snprintf(path, sizeof(path), "%sbackend.out", in->root);
	if ((f = fopen(path, "r")) == NULL)
		return (-1);
	while (fgets(line, sizeof(line), f) != NULL) {
		if (strncmp(line, "| ", 2) == 0) {
			strlcat(buf, line, size);
			n++;
		}
	}
	fclose(f);
	return (n);
}

int
main(void)
{
	struct inst in;
	char lines[1024];
	int i, used, status, n;

	setvbuf(stdout, NULL, _IOLBF, 0);
	for (i = 0; i < NELEM(cases); i++) {
		printf("== %s\n", cases[i].name);
		if (inst_setup(&in, TEST_DIR "/survey.txt") != 0 ||
		    give_output(&in, "dd", cases[i].output) != 0 ||
		    inst_start(&in, "") != 0) {
			inst_cleanup(&in);
			return (2);
		}
		inst_timeout(&in, 60);

		used = tfe_run(in.rendezvous, steps, NELEM(steps), stdout);
		status = inst_wait(&in);
		n = output_lines(&in, lines, sizeof(lines));

		CHECK_MSG(used == NELEM(steps), "%s: used %d of %d steps",
		    cases[i].name, used, NELEM(steps));
		CHECK_MSG(status == 0, "%s: backend exit status %d",
		    cases[i].name, status);
		CHECK_MSG(n == 2 && strcmp(lines,
		    "| 16+0 records in\n| 16+0 records out\n") == 0,
		    "%s: %d output lines logged:\n%s",
		    cases[i].name, n, lines);

		inst_cleanup(&in);
	}
	return (check_done());
}
