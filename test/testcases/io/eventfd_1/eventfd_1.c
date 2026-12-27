/* SPDX-License-Identifier: BSD-2-Clause */

#include <sys/types.h>
#include <sys/user.h>
#include <sys/event.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/wait.h>

#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(expr) do {						\
	if (!(expr))							\
		errx(1, "line %d: %s (errno %d)", __LINE__, #expr, errno); \
} while (0)
#define FAILS(expr, code) CHECK((expr) == -1 && errno == (code))
#define MAXCOUNT	(UINT64_MAX - 1)

static const struct timespec nowait;

static void
change(int kq, int fd, int filter, int flags)
{
	struct kevent ev;

	EV_SET(&ev, fd, filter, flags, 0, 0, NULL);
	CHECK(kevent(kq, &ev, 1, NULL, 0, NULL) == 0);
}

static void
ready(int kq, int fd, eventfd_t count)
{
	struct pollfd pfd = { fd, POLLIN | POLLOUT, 0 };
	struct timeval tv = { 0, 0 };
	struct kevent ev[2];
	fd_set rd, wr;
	int i, n, mask;
	int r = count > 0;
	int w = count < MAXCOUNT;

	FD_ZERO(&rd);
	FD_ZERO(&wr);
	FD_SET(fd, &rd);
	FD_SET(fd, &wr);
	CHECK(select(fd + 1, &rd, &wr, NULL, &tv) == r + w);
	CHECK(!!FD_ISSET(fd, &rd) == r && !!FD_ISSET(fd, &wr) == w);
	CHECK(poll(&pfd, 1, 0) == 1);
	CHECK(pfd.revents == ((r ? POLLIN : 0) | (w ? POLLOUT : 0)));

	n = kevent(kq, NULL, 0, ev, 2, &nowait);
	CHECK(n == r + w);
	mask = 0;
	for (i = 0; i < n; ++i) {
		CHECK(ev[i].ident == (uintptr_t)fd && !(ev[i].flags & EV_ERROR));
		if (ev[i].filter == EVFILT_READ) {
			CHECK((eventfd_t)ev[i].data == count);
			mask |= POLLIN;
		} else {
			CHECK(ev[i].filter == EVFILT_WRITE);
			CHECK((eventfd_t)ev[i].data == MAXCOUNT - count);
			mask |= POLLOUT;
		}
	}
	CHECK(mask == pfd.revents);
	pfd.events = 0;
	CHECK(poll(&pfd, 1, 0) == 0);
}

static void
counter(void)
{
	struct kevent ev;
	struct stat st;
	eventfd_t buf[64], val;
	int copy, fd, kq, on = 1;

	FAILS(eventfd(0, O_APPEND), EINVAL);
	fd = eventfd(UINT_MAX, EFD_NONBLOCK);
	CHECK(fd >= 0 && fd < FD_SETSIZE);
	CHECK((fcntl(fd, F_GETFL) & O_ACCMODE) == O_RDWR);
	CHECK(fstat(fd, &st) == 0 && S_ISFIFO(st.st_mode));
	FAILS(lseek(fd, 0, SEEK_SET), ESPIPE);
	FAILS(pread(fd, &val, sizeof(val), 0), ESPIPE);
	FAILS(pwrite(fd, &val, sizeof(val), 0), ESPIPE);
	CHECK(eventfd_read(fd, &val) == 0 && val == UINT_MAX);
	FAILS(eventfd_read(fd, &val), EAGAIN);
	FAILS(read(fd, buf, 7), EINVAL);
	FAILS(write(fd, buf, 7), EINVAL);
	FAILS(eventfd_write(fd, UINT64_MAX), EINVAL);

	kq = kqueue();
	CHECK(kq >= 0);
	change(kq, fd, EVFILT_READ, EV_ADD);
	change(kq, fd, EVFILT_WRITE, EV_ADD);
	CHECK(eventfd_write(fd, 0) == 0);
	ready(kq, fd, 0);
	memset(buf, 0, sizeof(buf));
	buf[0] = 2;
	CHECK(write(fd, buf, sizeof(buf)) == sizeof(val));
	CHECK(eventfd_write(fd, 3) == 0);
	ready(kq, fd, 5);
	buf[1] = 42;
	CHECK(read(fd, buf, sizeof(buf)) == sizeof(val));
	CHECK(buf[0] == 5 && buf[1] == 42);
	ready(kq, fd, 0);
	CHECK(eventfd_write(fd, MAXCOUNT) == 0);
	CHECK(eventfd_write(fd, 0) == 0);
	FAILS(eventfd_write(fd, 1), EAGAIN);
	ready(kq, fd, MAXCOUNT);
	CHECK(eventfd_read(fd, &val) == 0 && val == MAXCOUNT);
	ready(kq, fd, 0);

	change(kq, fd, EVFILT_READ, EV_DELETE);
	change(kq, fd, EVFILT_WRITE, EV_DELETE);
	change(kq, fd, EVFILT_WRITE, EV_ADD | EV_CLEAR);
	CHECK(kevent(kq, NULL, 0, &ev, 1, &nowait) == 1);
	CHECK((eventfd_t)ev.data == MAXCOUNT);
	CHECK(kevent(kq, NULL, 0, &ev, 1, &nowait) == 0);
	CHECK(eventfd_write(fd, MAXCOUNT) == 0);
	CHECK(eventfd_read(fd, &val) == 0 && val == MAXCOUNT);
	CHECK(kevent(kq, NULL, 0, &ev, 1, &nowait) == 1);
	change(kq, fd, EVFILT_WRITE, EV_DELETE);
	change(kq, fd, EVFILT_READ, EV_ADD | EV_CLEAR);
	CHECK(eventfd_write(fd, 1) == 0);
	CHECK(kevent(kq, NULL, 0, &ev, 1, &nowait) == 1 && ev.data == 1);
	CHECK(kevent(kq, NULL, 0, &ev, 1, &nowait) == 0);
	CHECK(eventfd_read(fd, &val) == 0 && val == 1);
	CHECK(eventfd_write(fd, 2) == 0);
	CHECK(kevent(kq, NULL, 0, &ev, 1, &nowait) == 1 && ev.data == 2);
	change(kq, fd, EVFILT_READ, EV_DELETE);
	change(kq, fd, EVFILT_READ, EV_ADD);
	CHECK(kevent(kq, NULL, 0, &ev, 1, &nowait) == 1 && ev.data == 2);
	copy = dup(fd);
	CHECK(copy >= 0);
	CHECK(close(fd) == 0);
	CHECK(eventfd(2, EFD_SEMAPHORE) == fd);
	CHECK(eventfd_write(copy, 1) == 0);
	CHECK(kevent(kq, NULL, 0, &ev, 1, &nowait) == 0);
	CHECK(eventfd_read(copy, &val) == 0 && val == 3);
	close(copy);
	close(kq);

	CHECK(ioctl(fd, FIOASYNC, &on) == 0);
	CHECK((fcntl(fd, F_GETFL) & (O_ASYNC | O_NONBLOCK)) == O_ASYNC);
	CHECK(fcntl(fd, F_SETFL, O_NONBLOCK) == 0);
	CHECK((fcntl(fd, F_GETFL) & (O_ASYNC | O_NONBLOCK)) == O_NONBLOCK);
	CHECK(eventfd_read(fd, &val) == 0 && val == 1);
	CHECK(eventfd_read(fd, &val) == 0 && val == 1);
	FAILS(eventfd_read(fd, &val), EAGAIN);
	CHECK(fcntl(fd, F_SETFL, 0) == 0);
	CHECK(!(fcntl(fd, F_GETFL) & O_NONBLOCK));
	CHECK(ioctl(fd, FIONBIO, &on) == 0);
	FAILS(eventfd_read(fd, &val), EAGAIN);
	close(fd);
}

static void
reap(pid_t pid)
{
	int status;

	CHECK(waitpid(pid, &status, 0) == pid);
	CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

static void
caught(int sig __unused)
{
}

/* Wait for the actual sleep, including when the child retries after EINTR. */
static void
wait_blocked(pid_t pid, int writing)
{
	int mib[] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, pid };
	struct kinfo_proc kp;
	size_t len;

	for (;;) {
		len = sizeof(kp);
		CHECK(sysctl(mib, 4, &kp, &len, NULL, 0) == 0);
		CHECK(len == sizeof(kp));
		if (kp.kp_lwp.kl_stat == LSSLEEP &&
		    strcmp(kp.kp_lwp.kl_wmesg, writing ? "efdwr" : "efdrd") == 0)
			return;
		sched_yield();
	}
}

static void
blocking(int writing)
{
	struct sigaction sa = { .sa_handler = caught };
	eventfd_t val;
	int fd, sync[2];
	pid_t pid;
	char c;

	fd = eventfd(0, 0);
	CHECK(fd >= 0 && pipe(sync) == 0);
	/* A write of two must wait even with one counter slot free. */
	if (writing)
		CHECK(eventfd_write(fd, MAXCOUNT - 1) == 0);
	pid = fork();
	CHECK(pid >= 0);
	if (pid == 0) {
		close(sync[0]);
		alarm(10);
		sigemptyset(&sa.sa_mask);
		CHECK(sigaction(SIGUSR1, &sa, NULL) == 0);
		if (writing)
			FAILS(eventfd_write(fd, 2), EINTR);
		else
			FAILS(eventfd_read(fd, &val), EINTR);
		CHECK(write(sync[1], "x", 1) == 1);
		if (writing)
			CHECK(eventfd_write(fd, 2) == 0);
		else
			CHECK(eventfd_read(fd, &val) == 0 && val == 1);
		_exit(0);
	}
	close(sync[1]);
	wait_blocked(pid, writing);
	CHECK(kill(pid, SIGUSR1) == 0);
	CHECK(read(sync[0], &c, 1) == 1);
	close(sync[0]);
	wait_blocked(pid, writing);
	if (writing)
		CHECK(eventfd_read(fd, &val) == 0 && val == MAXCOUNT - 1);
	else
		CHECK(eventfd_write(fd, 1) == 0);
	reap(pid);
	if (writing)
		CHECK(eventfd_read(fd, &val) == 0 && val == 2);
	close(fd);
}

static void
sharing(void)
{
	union {
		struct cmsghdr align;
		char buf[CMSG_SPACE(sizeof(int))];
	} control;
	char byte = 0, arg[32];
	struct iovec iov = { &byte, 1 };
	struct msghdr msg = { 0 };
	struct cmsghdr *cm;
	int fd, copy, pair[2], received;
	eventfd_t val;
	pid_t pid;

	fd = eventfd(1, EFD_CLOEXEC);
	CHECK(fd >= 0 && fcntl(fd, F_GETFD) == FD_CLOEXEC);
	copy = dup(fd);
	CHECK(copy >= 0 && fcntl(copy, F_GETFD) == 0);
	CHECK(eventfd_write(copy, 2) == 0);
	close(copy);
	snprintf(arg, sizeof(arg), "%d", fd);
	pid = fork();
	CHECK(pid >= 0);
	if (pid == 0) {
		int mib[] = { CTL_KERN, KERN_PROC, KERN_PROC_PATHNAME, -1 };
		char prog[PATH_MAX];
		size_t len = sizeof(prog);

		CHECK(eventfd_write(fd, 4) == 0);
		CHECK(sysctl(mib, 4, prog, &len, NULL, 0) == 0);
		execl(prog, prog, arg, (char *)NULL);
		err(1, "exec");
	}
	reap(pid);

	CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
	msg.msg_iov = &iov;
	msg.msg_iovlen = 1;
	msg.msg_control = control.buf;
	msg.msg_controllen = sizeof(control.buf);
	cm = CMSG_FIRSTHDR(&msg);
	cm->cmsg_level = SOL_SOCKET;
	cm->cmsg_type = SCM_RIGHTS;
	cm->cmsg_len = CMSG_LEN(sizeof(fd));
	memcpy(CMSG_DATA(cm), &fd, sizeof(fd));
	CHECK(sendmsg(pair[0], &msg, 0) == 1);
	close(fd);
	CHECK(recvmsg(pair[1], &msg, 0) == 1);
	cm = CMSG_FIRSTHDR(&msg);
	CHECK(cm != NULL && cm->cmsg_level == SOL_SOCKET &&
	    cm->cmsg_type == SCM_RIGHTS && cm->cmsg_len == CMSG_LEN(sizeof(fd)));
	memcpy(&received, CMSG_DATA(cm), sizeof(received));
	CHECK(eventfd_read(received, &val) == 0 && val == 7);
	close(received);
	close(pair[0]);
	close(pair[1]);
}

#define ITERATIONS 25000
#define BLOCKING_ITERATIONS 2000

static void *
writer(void *arg)
{
	int fd = *(int *)arg;
	int i;

	for (i = 0; i < ITERATIONS; ++i)
		CHECK(eventfd_write(fd, 1) == 0);
	return NULL;
}

static void *
reader(void *arg)
{
	const struct timespec timeout = { 10, 0 };
	struct kevent ev;
	eventfd_t val;
	int fd = *(int *)arg;
	int i, kq;

	kq = kqueue();
	CHECK(kq >= 0);
	change(kq, fd, EVFILT_READ, EV_ADD);
	for (i = 0; i < ITERATIONS; ) {
		CHECK(kevent(kq, NULL, 0, &ev, 1, &timeout) == 1);
		if (eventfd_read(fd, &val) == -1) {
			CHECK(errno == EAGAIN);	/* Another reader won. */
			continue;
		}
		CHECK(val == 1);
		++i;
	}
	close(kq);
	return NULL;
}

/*
 * Each write fills the counter and each read must drain it.  Race
 * multiple readers and writers at both sleep interlocks.
 */
static void *
fill(void *arg)
{
	int fd = *(int *)arg;
	int i;

	for (i = 0; i < BLOCKING_ITERATIONS; ++i)
		CHECK(eventfd_write(fd, MAXCOUNT) == 0);
	return NULL;
}

static void *
drain(void *arg)
{
	int fd = *(int *)arg;
	eventfd_t val;
	int i;

	for (i = 0; i < BLOCKING_ITERATIONS; ++i)
		CHECK(eventfd_read(fd, &val) == 0 && val == MAXCOUNT);
	return NULL;
}

static void
race(int flags, void *(*readfn)(void *), void *(*writefn)(void *))
{
	pthread_t readers[2], writers[2];
	eventfd_t val;
	int fd, i;

	fd = eventfd(0, flags);
	CHECK(fd >= 0);
	for (i = 0; i < 2; ++i) {
		CHECK(pthread_create(&readers[i], NULL, readfn, &fd) == 0);
		CHECK(pthread_create(&writers[i], NULL, writefn, &fd) == 0);
	}
	for (i = 0; i < 2; ++i) {
		CHECK(pthread_join(writers[i], NULL) == 0);
		CHECK(pthread_join(readers[i], NULL) == 0);
	}
	CHECK(fcntl(fd, F_SETFL, O_NONBLOCK) == 0);
	FAILS(eventfd_read(fd, &val), EAGAIN);
	close(fd);
}

static void
stress(void)
{
	struct rlimit limit;
	int fd, fds[64], i, n;

	race(EFD_SEMAPHORE | EFD_NONBLOCK, reader, writer);
	race(0, drain, fill);

	CHECK(getrlimit(RLIMIT_NOFILE, &limit) == 0);
	if (limit.rlim_cur > 64)
		limit.rlim_cur = 64;
	CHECK(setrlimit(RLIMIT_NOFILE, &limit) == 0);
	for (n = 0; n < 64; ++n) {
		fds[n] = eventfd(0, 0);
		if (fds[n] == -1)
			break;
	}
	CHECK(n > 0 && n < 64 && errno == EMFILE);
	while (n > 0)
		close(fds[--n]);
	for (i = 0; i < 100000; ++i) {
		fd = eventfd(0, 0);
		CHECK(fd >= 0 && close(fd) == 0);
	}
}

int
main(int argc, char **argv)
{
	if (argc == 2) {
		FAILS(fcntl(atoi(argv[1]), F_GETFD), EBADF);
		return 0;
	}
	alarm(60);
	counter();
	blocking(0);
	blocking(1);
	sharing();
	stress();
	printf("eventfd: passed\n");
	return 0;
}
