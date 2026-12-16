/*
 * inst: run the installer's backend in a test root.
 *
 * The backend runs in a child process with a temporary directory as
 * its root (-o): every command it runs is a stub there (stub.sh) that
 * records its arguments, so nothing on the system is touched.  The disk
 * survey reads a recorded survey file (INSTALLER_SURVEY_FILE), unless a
 * test has it probe the system.
 */

#ifndef _INSTALLER_TEST_INST_H_
#define _INSTALLER_TEST_INST_H_

#include <sys/types.h>
#include <limits.h>

struct inst {
	char	root[PATH_MAX];		/* test root, ends with '/' */
	char	log[PATH_MAX];		/* commands the stubs recorded */
	char	rendezvous[32];		/* named-pipe rendezvous */
	pid_t	pid;			/* the backend */
};

/*
 * Make the test root; survey is a recorded survey file, or NULL to have
 * the backend probe the system.
 */
int	inst_setup(struct inst *, const char *survey);

/* Make a command's stub print text (.output/<cmd> in the root). */
int	inst_output(const struct inst *, const char *cmd, const char *text);

/*
 * Start the backend; fail is passed to the stubs as
 * INSTALLER_TEST_FAIL ("name=status ..."); with NULL, a list given in
 * the environment applies.
 */
int	inst_start(struct inst *, const char *fail);

/* Wait for the backend; its exit status, or -1. */
int	inst_wait(struct inst *);

/* Kill the backend and end the test after so many seconds. */
void	inst_timeout(struct inst *, int seconds);

/*
 * 0 if the file under the root (e.g. "mnt/etc/fstab", or the log with
 * a NULL path) equals the expected file; otherwise prints a diff.
 */
int	inst_compare(const struct inst *, const char *path,
	    const char *expected);

/* Remove the test root, unless INSTALLER_TEST_KEEP is set. */
void	inst_cleanup(struct inst *);

#endif /* !_INSTALLER_TEST_INST_H_ */
