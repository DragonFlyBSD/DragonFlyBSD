/*
 * cases: run the cases of a flow test.
 *
 * A flow test program is a table of cases and a main() that passes it
 * to run_cases().  Each case starts the backend in a new test root,
 * answers its forms with the case's steps (tfe.h) and checks:
 *
 * - that every step was used and the backend exited with the expected
 *   status;
 * - the commands the stubs recorded, against <case>.commands in the
 *   test's directory, if there is one;
 * - each file in "files" under the root, against <case>.<file name>
 *   (e.g. "mnt/etc/fstab" against uefi_hammer2.fstab);
 * - whatever the case's check function looks at.
 */

#ifndef _INSTALLER_TEST_CASES_H_
#define _INSTALLER_TEST_CASES_H_

#include "inst.h"
#include "tfe.h"

#define NELEM(a)	((int)(sizeof(a) / sizeof((a)[0])))

/* A case's steps, from an array: { "name", STEPS(array), ... } */
#define STEPS(s)	.steps = (s), .nsteps = NELEM(s)

#define CASE_FILES	8

struct test_case {
	const char		*name;
	const struct tfe_step	*steps;
	int			 nsteps;
	const char		*survey;	/* a file in the test's
						   directory; NULL for
						   ../harness/survey.txt */
	int			 probe;		/* no recorded survey: the
						   backend probes the
						   system */
	const char		*fail;		/* INSTALLER_TEST_FAIL; NULL
						   for the environment's */
	struct {
		const char	*cmd;		/* this command's stub */
		const char	*text;		/* prints this */
	}			 output;
	int			 status;	/* expected exit status */
	const char		*files[CASE_FILES]; /* under the root */
	/* An extra check: 0 if it passes, or prints why and 1. */
	int			(*check)(const struct inst *);
};

/*
 * Run the cases, or with arguments only the cases they name.  Each
 * case prints "== <name>" and the frontend's trace on stdout.  Returns
 * the program's exit status: 0 if every check passed, 1 if one failed,
 * 2 if a case could not be run.
 */
int	run_cases(int argc, char **argv, const struct test_case *cases,
	    int ncases);

#endif /* !_INSTALLER_TEST_CASES_H_ */
