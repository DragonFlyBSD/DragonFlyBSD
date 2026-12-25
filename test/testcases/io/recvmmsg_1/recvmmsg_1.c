/*
 * Copyright (c) 2026 The DragonFly Project.  All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in
 *    the documentation and/or other materials provided with the
 *    distribution.
 * 3. Neither the name of The DragonFly Project nor the names of its
 *    contributors may be used to endorse or promote products derived
 *    from this software without specific, prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
 * FOR A PARTICULAR PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE
 * COPYRIGHT HOLDERS OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY OR CONSEQUENTIAL DAMAGES (INCLUDING,
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
 * AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT
 * OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int npass, nfail;

static void
ok(const char *name)
{
	printf("PASS %s\n", name);
	npass++;
}

static void
bad(const char *name)
{
	printf("FAIL %s\n", name);
	nfail++;
}

#define CHECK(cond, name) do { \
	if (cond) \
		ok(name); \
	else \
		bad(name); \
} while (0)

static double
nowsec(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ((double)ts.tv_sec + (double)ts.tv_nsec / 1e9);
}

static void
prep_msg(struct mmsghdr *m, struct iovec *iov, void *buf, size_t len)
{
	memset(m, 0, sizeof(*m));
	memset(iov, 0, sizeof(*iov));
	iov->iov_base = buf;
	iov->iov_len = len;
	m->msg_hdr.msg_iov = iov;
	m->msg_hdr.msg_iovlen = 1;
}

static volatile sig_atomic_t alrm_seen;

static int
tcp_pair(int *srvp, int *clip)
{
	struct sockaddr_in a;
	socklen_t alen;
	int ls, srv, cli;

	memset(&a, 0, sizeof(a));
	a.sin_family = AF_INET;
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	a.sin_port = 0;
	ls = socket(AF_INET, SOCK_STREAM, 0);
	if (ls < 0)
		return (-1);
	if (bind(ls, (struct sockaddr *)&a, sizeof(a)) < 0)
		return (-1);
	if (listen(ls, 1) < 0)
		return (-1);
	alen = sizeof(a);
	if (getsockname(ls, (struct sockaddr *)&a, &alen) < 0)
		return (-1);
	cli = socket(AF_INET, SOCK_STREAM, 0);
	if (cli < 0)
		return (-1);
	if (connect(cli, (struct sockaddr *)&a, sizeof(a)) < 0)
		return (-1);
	srv = accept(ls, NULL, NULL);
	if (srv < 0)
		return (-1);
	close(ls);
	*srvp = srv;
	*clip = cli;
	return (0);
}

static void
alrm_handler(int sig)
{
	alrm_seen = 1;
	(void)sig;
}

static void
install_alrm(int flags)
{
	struct sigaction sa;

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = alrm_handler;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = flags;
	sigaction(SIGALRM, &sa, NULL);
}

static int
count_fds(void)
{
	int fd, maxfd = (int)sysconf(_SC_OPEN_MAX);
	int n = 0;

	if (maxfd < 0 || maxfd > 65536)
		maxfd = 4096;
	for (fd = 0; fd < maxfd; fd++) {
		if (fcntl(fd, F_GETFD) != -1)
			n++;
	}
	return (n);
}

struct cancel_recv_arg {
	int fd;
};

static void *
cancel_recv_thread(void *arg)
{
	struct cancel_recv_arg *ca = arg;
	char b[8];
	struct iovec iov;
	struct mmsghdr m;

	prep_msg(&m, &iov, b, sizeof(b));
	if (recvmmsg(ca->fd, &m, 1, 0, NULL) == -1)
		return ((void *)(intptr_t)1);
	return ((void *)0);
}

struct cancel_send_arg {
	int fd;
	char *buf;
	size_t len;
};

static void *
cancel_send_thread(void *arg)
{
	struct cancel_send_arg *ca = arg;
	struct iovec iov;
	struct mmsghdr m;

	prep_msg(&m, &iov, ca->buf, ca->len);
	if (sendmmsg(ca->fd, &m, 1, 0) == -1)
		return ((void *)(intptr_t)1);
	return ((void *)0);
}

static int
send_fd(int s, int fd)
{
	struct msghdr msg;
	struct iovec iov;
	struct cmsghdr *cmsg;
	char buf[1] = { 'F' };
	char cms[CMSG_SPACE(sizeof(int))];

	memset(&msg, 0, sizeof(msg));
	iov.iov_base = buf;
	iov.iov_len = 1;
	msg.msg_iov = &iov;
	msg.msg_iovlen = 1;
	msg.msg_control = cms;
	msg.msg_controllen = sizeof(cms);
	cmsg = CMSG_FIRSTHDR(&msg);
	cmsg->cmsg_len = CMSG_LEN(sizeof(int));
	cmsg->cmsg_level = SOL_SOCKET;
	cmsg->cmsg_type = SCM_RIGHTS;
	memcpy(CMSG_DATA(cmsg), &fd, sizeof(int));
	return (sendmsg(s, &msg, 0) == 1 ? 0 : -1);
}

int
main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);

	char buf[64][64];
	struct mmsghdr msgs[64];
	struct iovec iovs[64];
	struct timespec ts;
	socklen_t alen;
	struct sockaddr_in sin, txpeer;
	double t0, dt;
	int i, r, sv[2], tx, rx, p[2];
	int saved_errno, before_fds;

	/* Basic UDP with msg_name. */
	rx = socket(AF_INET, SOCK_DGRAM, 0);
	tx = socket(AF_INET, SOCK_DGRAM, 0);
	if (rx < 0 || tx < 0) {
		perror("socket");
		return (1);
	}
	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	sin.sin_port = 0;
	if (bind(rx, (struct sockaddr *)&sin, sizeof(sin)) < 0)
		return (1);
	alen = sizeof(sin);
	if (getsockname(rx, (struct sockaddr *)&sin, &alen) < 0)
		return (1);
	{
		struct sockaddr_in txaddr;
		memset(&txaddr, 0, sizeof(txaddr));
		txaddr.sin_family = AF_INET;
		txaddr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		txaddr.sin_port = 0;
		if (bind(tx, (struct sockaddr *)&txaddr, sizeof(txaddr)) < 0)
			return (1);
		alen = sizeof(txpeer);
		if (getsockname(tx, (struct sockaddr *)&txpeer, &alen) < 0)
			return (1);
	}
	for (i = 0; i < 3; i++) {
		snprintf(buf[i], sizeof(buf[i]), "udp%d", i);
		if (sendto(tx, buf[i], strlen(buf[i]), 0,
		    (struct sockaddr *)&sin, sizeof(sin)) < 0)
			return (1);
	}
	memset(msgs, 0, sizeof(msgs));
	{
		struct sockaddr_in src[3];
		for (i = 0; i < 3; i++) {
			memset(&src[i], 0, sizeof(src[i]));
			prep_msg(&msgs[i], &iovs[i], buf[16 + i],
			    sizeof(buf[0]));
			msgs[i].msg_hdr.msg_name = &src[i];
			msgs[i].msg_hdr.msg_namelen = sizeof(src[i]);
		}
		r = recvmmsg(rx, msgs, 3, 0, NULL);
		CHECK(r == 3, "recvmmsg UDP returns 3");
		CHECK(msgs[0].msg_len == 4 && msgs[1].msg_len == 4 &&
		    msgs[2].msg_len == 4, "recvmmsg UDP msg_len values");
		for (i = 0; i < 3; i++) {
			if (msgs[i].msg_hdr.msg_namelen !=
			    sizeof(struct sockaddr_in) ||
			    src[i].sin_family != AF_INET ||
			    src[i].sin_port != txpeer.sin_port ||
			    memcmp(buf[16 + i], buf[i], 4) != 0)
				break;
		}
		CHECK(i == 3, "recvmmsg UDP data and source address");
	}
	close(tx);
	close(rx);

	/* AF_UNIX datagram basic. */
	if (socketpair(AF_UNIX, SOCK_DGRAM, 0, sv) < 0)
		return (1);
	for (i = 0; i < 3; i++) {
		snprintf(buf[i], sizeof(buf[i]), "unix%d", i);
		if (send(sv[0], buf[i], 5, 0) != 5)
			return (1);
	}
	memset(msgs, 0, sizeof(msgs));
	for (i = 0; i < 3; i++)
		prep_msg(&msgs[i], &iovs[i], buf[10 + i], sizeof(buf[0]));
	r = recvmmsg(sv[1], msgs, 3, 0, NULL);
	CHECK(r == 3 && msgs[0].msg_len == 5 && msgs[2].msg_len == 5,
	    "recvmmsg AF_UNIX dgram returns 3");
	for (i = 0; i < 3; i++) {
		if (memcmp(buf[10 + i], buf[i], 5) != 0)
			break;
	}
	CHECK(i == 3, "recvmmsg AF_UNIX dgram data");
	close(sv[0]);
	close(sv[1]);

	/* Blocking wait for data. */
	if (socketpair(AF_UNIX, SOCK_DGRAM, 0, sv) < 0)
		return (1);
	{
		pid_t pid;

		pid = fork();
		if (pid == 0) {
			close(sv[0]);
			usleep(100000);
			send(sv[1], "ab", 2, 0);
			send(sv[1], "cd", 2, 0);
			_exit(0);
		}
		close(sv[1]);
		for (i = 0; i < 2; i++)
			prep_msg(&msgs[i], &iovs[i], buf[i], sizeof(buf[0]));
		t0 = nowsec();
		r = recvmmsg(sv[0], msgs, 2, 0, NULL);
		dt = nowsec() - t0;
		waitpid(pid, NULL, 0);
		CHECK(r == 2 && msgs[0].msg_len == 2 && msgs[1].msg_len == 2,
		    "recvmmsg blocking receives 2");
		CHECK(dt >= 0.07 && dt < 2.0,
		    "recvmmsg blocking waited for sender");
		CHECK(memcmp(buf[0], "ab", 2) == 0 &&
		    memcmp(buf[1], "cd", 2) == 0,
		    "recvmmsg blocking data order");
		close(sv[0]);
	}

	/* Non-blocking receiver. */
	if (socketpair(AF_UNIX, SOCK_DGRAM, 0, sv) < 0)
		return (1);
	if (fcntl(sv[1], F_SETFL, O_NONBLOCK) < 0)
		return (1);
	for (i = 0; i < 4; i++)
		prep_msg(&msgs[i], &iovs[i], buf[i], sizeof(buf[0]));
	r = recvmmsg(sv[1], msgs, 4, 0, NULL);
	CHECK(r == -1 && (errno == EAGAIN || errno == EWOULDBLOCK),
	    "recvmmsg non-blocking empty EAGAIN");
	send(sv[0], "xx", 2, 0);
	send(sv[0], "yy", 2, 0);
	r = recvmmsg(sv[1], msgs, 4, 0, NULL);
	CHECK(r == 2 && msgs[0].msg_len == 2 && msgs[1].msg_len == 2,
	    "recvmmsg non-blocking returns available");
	r = recvmmsg(sv[1], msgs, 4, 0, NULL);
	CHECK(r == -1 && (errno == EAGAIN || errno == EWOULDBLOCK),
	    "recvmmsg non-blocking drains then EAGAIN");
	ts.tv_sec = 1;
	ts.tv_nsec = 0;
	t0 = nowsec();
	r = recvmmsg(sv[1], msgs, 4, 0, &ts);
	dt = nowsec() - t0;
	CHECK(r == -1 && (errno == EAGAIN || errno == EWOULDBLOCK) &&
	    dt < 0.3, "recvmmsg non-blocking ignores timeout wait");
	close(sv[0]);
	close(sv[1]);

	/* Timeouts. */
	if (socketpair(AF_UNIX, SOCK_DGRAM, 0, sv) < 0)
		return (1);
	before_fds = count_fds();
	for (i = 0; i < 2; i++)
		prep_msg(&msgs[i], &iovs[i], buf[i], sizeof(buf[0]));
	ts.tv_sec = 0;
	ts.tv_nsec = 200000000L;
	t0 = nowsec();
	r = recvmmsg(sv[0], msgs, 2, 0, &ts);
	dt = nowsec() - t0;
	CHECK(r == 0, "recvmmsg timeout no data returns 0");
	CHECK(dt >= 0.15 && dt < 1.5, "recvmmsg timeout duration");

	send(sv[0], "one", 3, 0);
	for (i = 0; i < 2; i++)
		prep_msg(&msgs[i], &iovs[i], buf[i], sizeof(buf[0]));
	ts.tv_sec = 0;
	ts.tv_nsec = 300000000L;
	t0 = nowsec();
	r = recvmmsg(sv[1], msgs, 2, 0, &ts);
	dt = nowsec() - t0;
	CHECK(r == 1 && msgs[0].msg_len == 3 && memcmp(buf[0], "one", 3) == 0,
	    "recvmmsg timeout partial returns 1");
	CHECK(dt >= 0.2 && dt < 2.0, "recvmmsg timeout waited for second");

	ts.tv_sec = 0;
	ts.tv_nsec = 0;
	for (i = 0; i < 2; i++)
		prep_msg(&msgs[i], &iovs[i], buf[i], sizeof(buf[0]));
	t0 = nowsec();
	r = recvmmsg(sv[0], msgs, 2, 0, &ts);
	dt = nowsec() - t0;
	CHECK(r == 0 && dt < 0.5, "recvmmsg zero timeout empty returns 0");
	send(sv[0], "aa", 2, 0);
	send(sv[0], "bb", 2, 0);
	for (i = 0; i < 2; i++)
		prep_msg(&msgs[i], &iovs[i], buf[i], sizeof(buf[0]));
	r = recvmmsg(sv[1], msgs, 2, 0, &ts);
	CHECK(r == 2 && msgs[0].msg_len == 2 && msgs[1].msg_len == 2,
	    "recvmmsg zero timeout drains available");

	send(sv[0], "tn", 2, 0);
	for (i = 0; i < 2; i++)
		prep_msg(&msgs[i], &iovs[i], buf[i], sizeof(buf[0]));
	ts.tv_sec = 0;
	ts.tv_nsec = 1;
	r = recvmmsg(sv[1], msgs, 2, 0, &ts);
	CHECK(r == 1 && msgs[0].msg_len == 2 &&
	    memcmp(buf[0], "tn", 2) == 0,
	    "recvmmsg tiny timeout returns queued data");

	ts.tv_sec = -1;
	ts.tv_nsec = 0;
	CHECK(recvmmsg(sv[0], msgs, 1, 0, &ts) == -1 && errno == EINVAL,
	    "recvmmsg negative tv_sec EINVAL");
	ts.tv_sec = 0;
	ts.tv_nsec = 1000000000L;
	CHECK(recvmmsg(sv[0], msgs, 1, 0, &ts) == -1 && errno == EINVAL,
	    "recvmmsg tv_nsec >= 1e9 EINVAL");
	ts.tv_sec = 0;
	ts.tv_nsec = -1;
	CHECK(recvmmsg(sv[0], msgs, 1, 0, &ts) == -1 && errno == EINVAL,
	    "recvmmsg negative tv_nsec EINVAL");
	CHECK(recvmmsg(sv[0], msgs, 1, 0, (struct timespec *)1) == -1 &&
	    errno == EFAULT, "recvmmsg bad timeout pointer EFAULT");
	ts.tv_sec = -1;
	ts.tv_nsec = 0;
	CHECK(recvmmsg(sv[0], msgs, 0, 0, &ts) == -1 && errno == EINVAL,
	    "recvmmsg invalid timeout with vlen 0 EINVAL");
	ts.tv_sec = 0;
	ts.tv_nsec = 0;
	CHECK(recvmmsg(sv[0], msgs, 0, 0, &ts) == 0,
	    "recvmmsg vlen 0 returns 0");
	CHECK(recvmmsg(sv[0], msgs, 0, 0, NULL) == 0,
	    "recvmmsg vlen 0 NULL timeout returns 0");
	CHECK(count_fds() == before_fds,
	    "recvmmsg timeout calls do not leak descriptors");

	/* MSG_WAITFORONE. */
	send(sv[0], "mf", 2, 0);
	send(sv[0], "mg", 2, 0);
	for (i = 0; i < 3; i++)
		prep_msg(&msgs[i], &iovs[i], buf[i], sizeof(buf[0]));
	ts.tv_sec = 1;
	ts.tv_nsec = 0;
	t0 = nowsec();
	r = recvmmsg(sv[1], msgs, 3, MSG_WAITFORONE, &ts);
	dt = nowsec() - t0;
	CHECK(r == 2 && msgs[0].msg_len == 2 && msgs[1].msg_len == 2,
	    "recvmmsg MSG_WAITFORONE returns available");
	CHECK(dt < 0.5, "recvmmsg MSG_WAITFORONE does not wait");
	for (i = 0; i < 2; i++)
		prep_msg(&msgs[i], &iovs[i], buf[i], sizeof(buf[0]));
	ts.tv_sec = 0;
	ts.tv_nsec = 200000000L;
	t0 = nowsec();
	r = recvmmsg(sv[1], msgs, 2, MSG_WAITFORONE, &ts);
	dt = nowsec() - t0;
	CHECK(r == 0 && dt >= 0.15, "recvmmsg MSG_WAITFORONE empty timeout");

	/* Bad descriptors and pointers. */
	CHECK(recvmmsg(-1, msgs, 1, 0, NULL) == -1 && errno == EBADF,
	    "recvmmsg bad fd EBADF");
	if (pipe(p) != 0)
		return (1);
	CHECK(recvmmsg(p[1], msgs, 1, 0, NULL) == -1 && errno == ENOTSOCK,
	    "recvmmsg non-socket ENOTSOCK");
	CHECK(recvmmsg(p[1], NULL, 0, 0, NULL) == -1 && errno == ENOTSOCK,
	    "recvmmsg non-socket vlen 0 ENOTSOCK");
	CHECK(recvmmsg(-1, NULL, 0, 0, NULL) == -1 && errno == EBADF,
	    "recvmmsg bad fd vlen 0 EBADF");
	close(p[0]);
	close(p[1]);
	prep_msg(&msgs[0], &iovs[0], buf[0], sizeof(buf[0]));
	CHECK(recvmmsg(sv[0], NULL, 1, 0, NULL) == -1 && errno == EFAULT,
	    "recvmmsg NULL mmsg EFAULT");
	CHECK(recvmmsg(sv[0], (struct mmsghdr *)1, 1, 0, NULL) == -1 &&
	    errno == EFAULT, "recvmmsg bad mmsg pointer EFAULT");
	prep_msg(&msgs[0], &iovs[0], buf[0], sizeof(buf[0]));
	msgs[0].msg_hdr.msg_iovlen = 1025;
	CHECK(recvmmsg(sv[0], msgs, 1, 0, NULL) == -1 &&
	    errno == EMSGSIZE, "recvmmsg iovlen > UIO_MAXIOV EMSGSIZE");
	prep_msg(&msgs[0], &iovs[0], buf[0], sizeof(buf[0]));
	msgs[0].msg_hdr.msg_iovlen = -1;
	CHECK(recvmmsg(sv[0], msgs, 1, 0, NULL) == -1 &&
	    errno == EMSGSIZE, "recvmmsg negative iovlen EMSGSIZE");
	{
		int esv[2];

		if (socketpair(AF_UNIX, SOCK_DGRAM, 0, esv) != 0)
			return (1);
		send(esv[0], "bi", 2, 0);
		prep_msg(&msgs[0], &iovs[0], (void *)1, 1);
		CHECK(recvmmsg(esv[1], msgs, 1, 0, NULL) == -1 &&
		    errno == EFAULT, "recvmmsg bad iov_base EFAULT");
		close(esv[0]);
		close(esv[1]);
	}

	/* A message is consumed before a bad msg_name pointer fails. */
	send(sv[0], "nm", 2, 0);
	prep_msg(&msgs[0], &iovs[0], buf[0], sizeof(buf[0]));
	msgs[0].msg_hdr.msg_name = (void *)1;
	msgs[0].msg_hdr.msg_namelen = sizeof(struct sockaddr_in);
	CHECK(recvmmsg(sv[1], msgs, 1, 0, NULL) == -1 && errno == EFAULT,
	    "recvmmsg bad msg_name EFAULT");

	/* Bad msg_control pointer with an actual SCM_RIGHTS message. */
	{
		int fd = open("/dev/null", O_RDONLY);
		if (fd >= 0 && send_fd(sv[0], fd) == 0) {
			prep_msg(&msgs[0], &iovs[0], buf[0], sizeof(buf[0]));
			msgs[0].msg_hdr.msg_control = (void *)1;
			msgs[0].msg_hdr.msg_controllen =
			    CMSG_SPACE(sizeof(int));
			CHECK(recvmmsg(sv[1], msgs, 1, 0, NULL) == -1 &&
			    errno == EFAULT,
			    "recvmmsg bad msg_control EFAULT");
		} else {
			bad("send_fd setup");
		}
		if (fd >= 0)
			close(fd);
	}

	/* Successful SCM_RIGHTS passing with recvmmsg. */
	{
		int pfd[2], rfd;
		char rbuf[8] = { 0 };
		char cbuf[CMSG_SPACE(sizeof(int))];
		struct cmsghdr *cmsg;

		if (pipe(pfd) != 0)
			return (1);
		if (send_fd(sv[0], pfd[0]) == 0) {
			prep_msg(&msgs[0], &iovs[0], rbuf, sizeof(rbuf));
			memset(cbuf, 0, sizeof(cbuf));
			msgs[0].msg_hdr.msg_control = cbuf;
			msgs[0].msg_hdr.msg_controllen = sizeof(cbuf);
			r = recvmmsg(sv[1], msgs, 1, 0, NULL);
			CHECK(r == 1 && msgs[0].msg_len == 1 &&
			    rbuf[0] == 'F',
			    "recvmmsg SCM_RIGHTS receives message");
			rfd = -1;
			cmsg = CMSG_FIRSTHDR(&msgs[0].msg_hdr);
			if (cmsg != NULL &&
			    cmsg->cmsg_level == SOL_SOCKET &&
			    cmsg->cmsg_type == SCM_RIGHTS &&
			    cmsg->cmsg_len >= CMSG_LEN(sizeof(int)))
				memcpy(&rfd, CMSG_DATA(cmsg), sizeof(rfd));
			CHECK(rfd >= 0, "recvmmsg SCM_RIGHTS fd received");
			if (rfd >= 0) {
				char c;

				CHECK(write(pfd[1], "z", 1) == 1 &&
				    read(rfd, &c, 1) == 1 && c == 'z',
				    "recvmmsg SCM_RIGHTS fd usable");
				close(rfd);
			}
		} else {
			bad("recvmmsg SCM_RIGHTS send_fd");
		}
		close(pfd[0]);
		close(pfd[1]);
	}

	/* Guard page on mmsg. */
	send(sv[0], "gp", 2, 0);
	{
		long ps = sysconf(_SC_PAGESIZE);
		char *map = mmap(NULL, 2 * (size_t)ps, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE, -1, 0);
		struct mmsghdr *badm;

		if (map == MAP_FAILED) {
			bad("recvmmsg mmap guard page");
		} else {
			mprotect(map + ps, (size_t)ps, PROT_NONE);
			badm = (struct mmsghdr *)(map + ps - 8);
			CHECK(recvmmsg(sv[1], badm, 1, 0, NULL) == -1 &&
			    errno == EFAULT,
			    "recvmmsg guard page EFAULT");
			munmap(map, 2 * (size_t)ps);
		}
	}
	/* The datagram was not consumed by the failed copyin. */
	prep_msg(&msgs[0], &iovs[0], buf[0], sizeof(buf[0]));
	r = recvmmsg(sv[1], msgs, 1, 0, NULL);
	CHECK(r == 1 && msgs[0].msg_len == 2 && memcmp(buf[0], "gp", 2) == 0,
	    "recvmmsg guard page datagram still queued");

	/* Partial success does not store EFAULT in so_rerror. */
	send(sv[0], "part1", 5, 0);
	prep_msg(&msgs[0], &iovs[0], buf[0], sizeof(buf[0]));
	prep_msg(&msgs[1], &iovs[1], buf[1], sizeof(buf[1]));
	msgs[1].msg_hdr.msg_iov = (void *)1;
	r = recvmmsg(sv[1], msgs, 2, 0, NULL);
	CHECK(r == 1 && msgs[0].msg_len == 5 &&
	    memcmp(buf[0], "part1", 5) == 0,
	    "recvmmsg partial failure returns 1");
	prep_msg(&msgs[0], &iovs[0], buf[0], sizeof(buf[0]));
	r = recvmmsg(sv[1], msgs, 1, MSG_DONTWAIT, NULL);
	CHECK(r == -1 && (errno == EAGAIN || errno == EWOULDBLOCK),
	    "recvmmsg partial EFAULT not stored");

	/* Partial caller errors (EMSGSIZE, EINVAL) are not stored. */
	send(sv[0], "pe", 2, 0);
	prep_msg(&msgs[0], &iovs[0], buf[0], sizeof(buf[0]));
	prep_msg(&msgs[1], &iovs[1], buf[1], sizeof(buf[1]));
	msgs[1].msg_hdr.msg_iovlen = 1025;
	r = recvmmsg(sv[1], msgs, 2, 0, NULL);
	CHECK(r == 1 && msgs[0].msg_len == 2 &&
	    memcmp(buf[0], "pe", 2) == 0,
	    "recvmmsg partial EMSGSIZE returns 1");
	prep_msg(&msgs[0], &iovs[0], buf[0], sizeof(buf[0]));
	r = recvmmsg(sv[1], msgs, 1, MSG_DONTWAIT, NULL);
	CHECK(r == -1 && (errno == EAGAIN || errno == EWOULDBLOCK),
	    "recvmmsg partial EMSGSIZE not stored");

	send(sv[0], "pi", 2, 0);
	prep_msg(&msgs[0], &iovs[0], buf[0], sizeof(buf[0]));
	prep_msg(&msgs[1], &iovs[1], buf[1], sizeof(buf[1]));
	iovs[1].iov_len = (size_t)1 << 63;
	r = recvmmsg(sv[1], msgs, 2, 0, NULL);
	CHECK(r == 1 && msgs[0].msg_len == 2 &&
	    memcmp(buf[0], "pi", 2) == 0,
	    "recvmmsg partial EINVAL returns 1");
	prep_msg(&msgs[0], &iovs[0], buf[0], sizeof(buf[0]));
	r = recvmmsg(sv[1], msgs, 1, MSG_DONTWAIT, NULL);
	CHECK(r == -1 && (errno == EAGAIN || errno == EWOULDBLOCK),
	    "recvmmsg partial EINVAL not stored");

	/* Partial success stores a TCP receive error in so_error. */
	{
		int tsrv, tcli;
		pid_t cpid;
		struct linger ling;

		if (tcp_pair(&tsrv, &tcli) < 0)
			return (1);
		if (send(tcli, "T", 1, 0) != 1)
			return (1);
		prep_msg(&msgs[0], &iovs[0], buf[0], sizeof(buf[0]));
		prep_msg(&msgs[1], &iovs[1], buf[1], sizeof(buf[1]));
		cpid = fork();
		if (cpid == 0) {
			close(tsrv);
			usleep(100000);
			memset(&ling, 0, sizeof(ling));
			ling.l_onoff = 1;
			ling.l_linger = 0;
			setsockopt(tcli, SOL_SOCKET, SO_LINGER, &ling,
			    sizeof(ling));
			close(tcli);
			_exit(0);
		}
		close(tcli);
		r = recvmmsg(tsrv, msgs, 2, 0, NULL);
		waitpid(cpid, NULL, 0);
		CHECK(r == 1 && msgs[0].msg_len == 1 && buf[0][0] == 'T',
		    "recvmmsg TCP partial error returns 1");
		prep_msg(&msgs[0], &iovs[0], buf[0], sizeof(buf[0]));
		r = recvmmsg(tsrv, msgs, 1, 0, NULL);
		CHECK(r == -1 && errno == ECONNRESET,
		    "recvmmsg TCP partial error returned next call");
		close(tsrv);
	}

	/* Signals. */
	install_alrm(0);
	for (i = 0; i < 1; i++)
		prep_msg(&msgs[i], &iovs[i], buf[i], sizeof(buf[0]));
	t0 = nowsec();
	alarm(1);
	r = recvmmsg(sv[0], msgs, 1, 0, NULL);
	saved_errno = errno;
	alarm(0);
	dt = nowsec() - t0;
	CHECK(r == -1 && saved_errno == EINTR,
	    "recvmmsg signal no data EINTR");
	CHECK(dt >= 0.5 && dt < 3.0, "recvmmsg signal duration");

	send(sv[0], "sig", 3, 0);
	for (i = 0; i < 2; i++)
		prep_msg(&msgs[i], &iovs[i], buf[i], sizeof(buf[0]));
	t0 = nowsec();
	alarm(1);
	r = recvmmsg(sv[1], msgs, 2, 0, NULL);
	saved_errno = errno;
	alarm(0);
	dt = nowsec() - t0;
	CHECK(r == 1 && msgs[0].msg_len == 3,
	    "recvmmsg signal after one message returns 1");
	CHECK(dt >= 0.5 && dt < 3.0, "recvmmsg signal after one message wait");
	prep_msg(&msgs[0], &iovs[0], buf[0], sizeof(buf[0]));
	r = recvmmsg(sv[1], msgs, 1, MSG_DONTWAIT, NULL);
	CHECK(r == -1 && (errno == EAGAIN || errno == EWOULDBLOCK),
	    "recvmmsg partial EINTR not stored");

	/* SA_RESTART restarts a blocking recvmmsg. */
	{
		int rsv[2];
		pid_t cpid;
		struct itimerval itv;

		if (socketpair(AF_UNIX, SOCK_DGRAM, 0, rsv) < 0)
			return (1);
		install_alrm(SA_RESTART);
		alrm_seen = 0;
		cpid = fork();
		if (cpid == 0) {
			close(rsv[0]);
			usleep(300000);
			send(rsv[1], "ar", 2, 0);
			_exit(0);
		}
		close(rsv[1]);
		prep_msg(&msgs[0], &iovs[0], buf[0], sizeof(buf[0]));
		memset(&itv, 0, sizeof(itv));
		itv.it_value.tv_usec = 100000;
		setitimer(ITIMER_REAL, &itv, NULL);
		t0 = nowsec();
		r = recvmmsg(rsv[0], msgs, 1, 0, NULL);
		dt = nowsec() - t0;
		memset(&itv, 0, sizeof(itv));
		setitimer(ITIMER_REAL, &itv, NULL);
		waitpid(cpid, NULL, 0);
		CHECK(r == 1 && msgs[0].msg_len == 2 &&
		    memcmp(buf[0], "ar", 2) == 0,
		    "recvmmsg SA_RESTART returns data");
		CHECK(alrm_seen && dt >= 0.25 && dt < 2.0,
		    "recvmmsg SA_RESTART restarted after signal");
		close(rsv[0]);
		install_alrm(0);
	}

	/* SA_RESTART with a timeout returns EINTR, not restart. */
	{
		int rsv[2];
		pid_t cpid;
		struct itimerval itv;

		if (socketpair(AF_UNIX, SOCK_DGRAM, 0, rsv) < 0)
			return (1);
		install_alrm(SA_RESTART);
		alrm_seen = 0;
		cpid = fork();
		if (cpid == 0) {
			close(rsv[0]);
			usleep(600000);
			send(rsv[1], "rt", 2, 0);
			_exit(0);
		}
		close(rsv[1]);
		prep_msg(&msgs[0], &iovs[0], buf[0], sizeof(buf[0]));
		memset(&itv, 0, sizeof(itv));
		itv.it_value.tv_usec = 100000;
		setitimer(ITIMER_REAL, &itv, NULL);
		ts.tv_sec = 1;
		ts.tv_nsec = 0;
		t0 = nowsec();
		r = recvmmsg(rsv[0], msgs, 1, 0, &ts);
		dt = nowsec() - t0;
		memset(&itv, 0, sizeof(itv));
		setitimer(ITIMER_REAL, &itv, NULL);
		waitpid(cpid, NULL, 0);
		CHECK(r == -1 && errno == EINTR && alrm_seen && dt < 0.4,
		    "recvmmsg SA_RESTART with timeout returns EINTR");
		close(rsv[0]);
		install_alrm(0);
	}
	close(sv[0]);
	close(sv[1]);
	r = recvfrom(sv[0], buf[0], sizeof(buf[0]), MSG_DONTWAIT, NULL,
	    NULL);
	CHECK(r == -1 && errno == EBADF,
	    "recvmmsg stale descriptor after close EBADF");

	/* Thread cancellation points. */
	{
		pthread_t th;
		struct cancel_recv_arg ca;
		struct cancel_send_arg sa;
		void *ret;
		char *big;
		int csv[2], sndbuf = 4096;

		if (socketpair(AF_UNIX, SOCK_DGRAM, 0, csv) < 0)
			return (1);
		ca.fd = csv[0];
		if (pthread_create(&th, NULL, cancel_recv_thread, &ca) != 0) {
			bad("recvmmsg pthread_create");
		} else {
			usleep(100000);
			pthread_cancel(th);
			pthread_join(th, &ret);
			CHECK(ret == PTHREAD_CANCELED,
			    "recvmmsg thread cancellation");
		}
		close(csv[0]);
		close(csv[1]);

		if (socketpair(AF_UNIX, SOCK_STREAM, 0, csv) < 0)
			return (1);
		setsockopt(csv[0], SOL_SOCKET, SO_SNDBUF, &sndbuf,
		    sizeof(sndbuf));
		big = malloc(1 << 20);
		if (big == NULL)
			return (1);
		memset(big, 'x', 1 << 20);
		sa.fd = csv[0];
		sa.buf = big;
		sa.len = 1 << 20;
		if (pthread_create(&th, NULL, cancel_send_thread, &sa) != 0) {
			bad("sendmmsg pthread_create");
		} else {
			usleep(100000);
			pthread_cancel(th);
			pthread_join(th, &ret);
			CHECK(ret == PTHREAD_CANCELED,
			    "sendmmsg thread cancellation");
		}
		free(big);
		close(csv[0]);
		close(csv[1]);
	}

	/* Large vlen cap at 1024. */
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) < 0 || pipe(p) != 0)
		return (1);
	{
		static struct mmsghdr bigm[2048];
		static struct iovec bigiov[2048];
		static char bigbuf[2048];
		pid_t pid;
		int status;

		pid = fork();
		if (pid == 0) {
			char z[1100], ch;
			int sent = 0;

			close(sv[1]);
			close(p[1]);
			memset(z, 'z', sizeof(z));
			while (sent < (int)sizeof(z)) {
				r = send(sv[0], z + sent, sizeof(z) - sent, 0);
				if (r <= 0)
					_exit(2);
				sent += r;
			}
			read(p[0], &ch, 1);
			close(sv[0]);
			_exit(0);
		}
		close(sv[0]);
		close(p[0]);
		for (i = 0; i < 2048; i++) {
			bigbuf[i] = 'q';
			prep_msg(&bigm[i], &bigiov[i], &bigbuf[i], 1);
		}
		ts.tv_sec = 0;
		ts.tv_nsec = 500000000L;
		r = recvmmsg(sv[1], bigm, 2000, 0, &ts);
		CHECK(r == 1024, "recvmmsg large vlen capped at 1024");
		for (i = 0; i < 1024; i++) {
			if (bigm[i].msg_len != 1)
				break;
		}
		CHECK(i == 1024, "recvmmsg large vlen msg_len first 1024");
		ts.tv_sec = 0;
		ts.tv_nsec = 200000000L;
		r = recvmmsg(sv[1], bigm, 200, 0, &ts);
		CHECK(r == 76, "recvmmsg large vlen remaining 76");
		write(p[1], "x", 1);
		close(p[1]);
		waitpid(pid, &status, 0);
		CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0,
		    "recvmmsg large vlen sender completed");
		close(sv[1]);
	}

	/* Stress: sendmmsg/recvmmsg ping-pong on 2 processes, 2 vCPUs. */
	if (socketpair(AF_UNIX, SOCK_DGRAM, 0, sv) < 0)
		return (1);
	{
		enum { NSTRESS = 4000, BATCH = 16 };
		pid_t pid;
		int status;

		pid = fork();
		if (pid == 0) {
			struct mmsghdr cm[BATCH];
			struct iovec ci[BATCH];
			uint32_t cbuf[BATCH];
			struct timespec ct;
			int got = 0;

			close(sv[0]);
			while (got < NSTRESS) {
				for (i = 0; i < BATCH; i++)
					prep_msg(&cm[i], &ci[i], &cbuf[i],
					    sizeof(cbuf[i]));
				ct.tv_sec = 5;
				ct.tv_nsec = 0;
				r = recvmmsg(sv[1], cm, BATCH, 0, &ct);
				if (r <= 0)
					_exit(2);
				for (i = 0; i < r; i++) {
					if (cm[i].msg_len != sizeof(uint32_t) ||
					    cbuf[i] != (uint32_t)got)
						_exit(3);
					got++;
				}
			}
			close(sv[1]);
			_exit(0);
		}
		close(sv[1]);
		{
			struct mmsghdr sm[BATCH];
			struct iovec si[BATCH];
			uint32_t sbuf[BATCH];
			int sent = 0;

			while (sent < NSTRESS) {
				int cnt = NSTRESS - sent;
				if (cnt > BATCH)
					cnt = BATCH;
				for (i = 0; i < cnt; i++) {
					sbuf[i] = (uint32_t)(sent + i);
					prep_msg(&sm[i], &si[i], &sbuf[i],
					    sizeof(sbuf[i]));
				}
				r = sendmmsg(sv[0], sm, (unsigned int)cnt, 0);
				if (r > 0) {
					sent += r;
					continue;
				}
				if (r == -1 && (errno == EAGAIN ||
				    errno == EWOULDBLOCK || errno == ENOBUFS)) {
					usleep(1000);
					continue;
				}
				break;
			}
			close(sv[0]);
			waitpid(pid, &status, 0);
			CHECK(sent == NSTRESS, "mmsg stress sent all");
			CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0,
			    "mmsg stress received and verified all");
		}
	}

	printf("SUMMARY pass=%d fail=%d\n", npass, nfail);
	return (nfail != 0);
}
