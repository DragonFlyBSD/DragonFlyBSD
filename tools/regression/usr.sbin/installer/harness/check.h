/*
 * Checks for the installer's regression tests.
 *
 * CHECK(cond) and CHECK_MSG(cond, fmt, ...) count each check and print
 * the failed ones with their file and line; check_done() prints the
 * totals and returns the program's exit status (0 when none failed).
 */

#ifndef _INSTALLER_TEST_CHECK_H_
#define _INSTALLER_TEST_CHECK_H_

#include <stdio.h>

static int check_count;
static int check_failed;

#define CHECK(cond)							\
	do {								\
		check_count++;						\
		if (!(cond)) {						\
			check_failed++;					\
			fprintf(stderr, "FAIL %s:%d: %s\n",		\
			    __FILE__, __LINE__, #cond);			\
		}							\
	} while (0)

#define CHECK_MSG(cond, ...)						\
	do {								\
		check_count++;						\
		if (!(cond)) {						\
			check_failed++;					\
			fprintf(stderr, "FAIL %s:%d: %s: ",		\
			    __FILE__, __LINE__, #cond);			\
			fprintf(stderr, __VA_ARGS__);			\
			fputc('\n', stderr);				\
		}							\
	} while (0)

static inline int
check_done(void)
{
	printf("%d checks, %d failed\n", check_count, check_failed);
	return (check_failed == 0 ? 0 : 1);
}

#endif /* !_INSTALLER_TEST_CHECK_H_ */
