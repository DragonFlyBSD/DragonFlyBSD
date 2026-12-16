/*
 * cases: run the cases of a flow test.  See cases.h.
 */

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "check.h"
#include "cases.h"

#ifndef TEST_DIR
#error TEST_DIR must be set
#endif

/* Far longer than a case takes; a backend that hangs is killed. */
#define CASE_TIMEOUT	120

static int
run_case(const struct test_case *c, const char *envfail)
{
	struct inst in;
	char survey[PATH_MAX], expected[PATH_MAX];
	const char *base;
	int i, used, status;

	printf("== %s\n", c->name);
	if (c->survey != NULL)
		snprintf(survey, sizeof(survey), "%s/%s", TEST_DIR,
		    c->survey);
	else
		snprintf(survey, sizeof(survey), "%s/survey.txt",
		    INST_HARNESS_DIR);
	if (inst_setup(&in, c->probe ? NULL : survey) != 0 ||
	    (c->output.cmd != NULL &&
	    inst_output(&in, c->output.cmd, c->output.text) != 0) ||
	    inst_start(&in, c->fail != NULL ? c->fail : envfail) != 0) {
		inst_cleanup(&in);
		return (-1);
	}
	inst_timeout(&in, CASE_TIMEOUT);

	used = tfe_run(in.rendezvous, c->steps, c->nsteps, stdout);
	status = inst_wait(&in);

	CHECK_MSG(used == c->nsteps, "%s: used %d of %d steps", c->name,
	    used, c->nsteps);
	CHECK_MSG(status == c->status, "%s: backend exit status %d",
	    c->name, status);
	snprintf(expected, sizeof(expected), "%s/%s.commands", TEST_DIR,
	    c->name);
	if (access(expected, F_OK) == 0)
		CHECK_MSG(inst_compare(&in, NULL, expected) == 0,
		    "%s: commands", c->name);
	for (i = 0; i < CASE_FILES && c->files[i] != NULL; i++) {
		base = strrchr(c->files[i], '/');
		snprintf(expected, sizeof(expected), "%s/%s.%s", TEST_DIR,
		    c->name, base != NULL ? base + 1 : c->files[i]);
		CHECK_MSG(inst_compare(&in, c->files[i], expected) == 0,
		    "%s: %s", c->name, c->files[i]);
	}
	if (c->check != NULL)
		CHECK_MSG(c->check(&in) == 0, "%s: check", c->name);

	inst_cleanup(&in);
	return (0);
}

static int
named(const char *name, int argc, char **argv)
{
	int i;

	for (i = 1; i < argc; i++)
		if (strcmp(argv[i], name) == 0)
			return (1);
	return (0);
}

int
run_cases(int argc, char **argv, const struct test_case *cases, int ncases)
{
	char *envfail;
	int i, j;

	for (j = 1; j < argc; j++) {
		for (i = 0; i < ncases; i++)
			if (strcmp(argv[j], cases[i].name) == 0)
				break;
		if (i == ncases) {
			fprintf(stderr, "%s: no case %s; the cases are:",
			    getprogname(), argv[j]);
			for (i = 0; i < ncases; i++)
				fprintf(stderr, " %s", cases[i].name);
			fputc('\n', stderr);
			return (2);
		}
	}

	/*
	 * A list given in the environment applies to the cases without
	 * their own; inst_start() changes the environment's.
	 */
	envfail = getenv("INSTALLER_TEST_FAIL");
	if ((envfail = strdup(envfail != NULL ? envfail : "")) == NULL)
		return (2);

	setvbuf(stdout, NULL, _IOLBF, 0);
	for (i = 0; i < ncases; i++) {
		if (argc > 1 && !named(cases[i].name, argc, argv))
			continue;
		if (run_case(&cases[i], envfail) != 0)
			return (2);
	}
	free(envfail);
	return (check_done());
}
