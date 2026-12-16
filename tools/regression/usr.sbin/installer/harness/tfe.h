/*
 * tfe: a scripted test frontend for the installer's backend.
 */

#ifndef _INSTALLER_TEST_TFE_H_
#define _INSTALLER_TEST_TFE_H_

#include <stdio.h>

struct tfe_step {
	const char	*form;		/* the form id expected next */
	const char	*action;	/* the action id to answer with, or
					   NULL to abort the backend there */
	const char	*fields;	/* "id=value;id=value" or NULL */
};

/*
 * Connect to the backend on the named-pipe rendezvous and answer its
 * forms with the steps in order.  A form's own rows are sent back, so
 * defaults are accepted; "fields" changes the first row (or makes one
 * for a form without rows).  Progress bars are continued, global
 * settings and the final stop confirmed.  A step without an action
 * aborts the backend at that form.
 *
 * Each form goes to trace as "form <id> -> <action>", each progress
 * bar as "progress <name>".  On a form the script did not expect, its
 * id and actions go to trace and stderr and the backend is aborted.
 *
 * SIGPIPE is ignored from then on, so a backend that is gone shows as
 * a protocol error.
 *
 * Returns the number of steps used when the backend stops or has been
 * aborted, or -1 on an unexpected form or a protocol error.
 */
int	tfe_run(const char *rendezvous, const struct tfe_step *steps,
	    int nsteps, FILE *trace);

#endif /* !_INSTALLER_TEST_TFE_H_ */
