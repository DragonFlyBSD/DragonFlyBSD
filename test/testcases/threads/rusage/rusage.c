/*
 * RUSAGE_SELF must include the CPU time of exited (joined) worker threads.
 */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static volatile unsigned long sink;

struct worker_arg {
	double cpu;
};

static double
thread_cpu(void)
{
	struct timespec ts;

	if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) != 0)
		return -1;
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

static void
burn_for(double seconds)
{
	double end = thread_cpu() + seconds;
	volatile unsigned long x = 0;
	unsigned long i;

	while (thread_cpu() < end) {
		for (i = 0; i < 100000; i++)
			x += i;
	}
	sink = x;
}

static void *
worker(void *arg)
{
	struct worker_arg *wa = arg;
	double t0, t1;

	t0 = thread_cpu();
	burn_for(0.2);
	t1 = thread_cpu();
	wa->cpu = t1 - t0;
	return NULL;
}

int
main(void)
{
	pthread_t th;
	struct worker_arg wa;
	struct rusage ru;
	double expected = 0, t0, t1, total;
	int i;

	for (i = 0; i < 2; i++) {
		if (pthread_create(&th, NULL, worker, &wa) != 0) {
			perror("pthread_create");
			return 2;
		}
		if (pthread_join(th, NULL) != 0) {
			perror("pthread_join");
			return 2;
		}
		expected += wa.cpu;
	}
	t0 = thread_cpu();
	burn_for(0.2);
	t1 = thread_cpu();
	expected += t1 - t0;
	usleep(200000);
	if (getrusage(RUSAGE_SELF, &ru) != 0) {
		perror("getrusage");
		return 2;
	}
	total = ru.ru_utime.tv_sec + ru.ru_utime.tv_usec / 1e6 +
	    ru.ru_stime.tv_sec + ru.ru_stime.tv_usec / 1e6;
	printf("expected %.3f s, getrusage %.3f s\n", expected, total);
	if (expected > 0.1 && total < expected * 0.75) {
		fprintf(stderr, "FAIL: exited thread CPU time missing\n");
		return 1;
	}
	printf("PASS\n");
	return 0;
}
