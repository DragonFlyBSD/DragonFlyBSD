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
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

static int
udp_pair(int *txp, int *rxp, struct sockaddr_in *addrp)
{
	struct sockaddr_in a;
	socklen_t alen;
	int rx, tx;

	memset(&a, 0, sizeof(a));
	a.sin_family = AF_INET;
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	a.sin_port = 0;
	rx = socket(AF_INET, SOCK_DGRAM, 0);
	if (rx < 0)
		return (-1);
	if (bind(rx, (struct sockaddr *)&a, sizeof(a)) < 0)
		return (-1);
	alen = sizeof(a);
	if (getsockname(rx, (struct sockaddr *)&a, &alen) < 0)
		return (-1);
	if (addrp)
		*addrp = a;
	tx = socket(AF_INET, SOCK_DGRAM, 0);
	if (tx < 0)
		return (-1);
	if (connect(tx, (struct sockaddr *)&a, sizeof(a)) < 0)
		return (-1);
	*txp = tx;
	*rxp = rx;
	return (0);
}

static void
set_msg(struct mmsghdr *m, struct iovec *iov, void *buf, size_t len)
{
	memset(m, 0, sizeof(*m));
	memset(iov, 0, sizeof(*iov));
	iov->iov_base = buf;
	iov->iov_len = len;
	m->msg_hdr.msg_iov = iov;
	m->msg_hdr.msg_iovlen = 1;
}

int
main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);

	char buf[2048][16];
	struct mmsghdr msgs[2048];
	struct iovec iovs[2048];
	struct sockaddr_in a;
	ssize_t n;
	int i, r, tx, rx, sv[2], p[2];

	/* Basic UDP sendmmsg. */
	if (udp_pair(&tx, &rx, NULL) < 0) {
		perror("udp_pair");
		return (1);
	}
	for (i = 0; i < 3; i++) {
		snprintf(buf[i], sizeof(buf[i]), "udp%d", i);
		set_msg(&msgs[i], &iovs[i], buf[i], strlen(buf[i]));
	}
	r = sendmmsg(tx, msgs, 3, 0);
	CHECK(r == 3, "sendmmsg UDP returns 3");
	CHECK(msgs[0].msg_len == 4 && msgs[1].msg_len == 4 &&
	    msgs[2].msg_len == 4, "sendmmsg UDP msg_len values");
	for (i = 0; i < 3; i++) {
		char rb[32];
		n = recv(rx, rb, sizeof(rb), 0);
		if (n != (ssize_t)strlen(buf[i]) ||
		    memcmp(rb, buf[i], (size_t)n) != 0) {
			break;
		}
	}
	CHECK(i == 3, "UDP datagrams received in order");
	close(tx);
	close(rx);

	/* Unconnected UDP with msg_name in each message. */
	if (udp_pair(&tx, &rx, &a) < 0)
		return (1);
	close(tx);
	tx = socket(AF_INET, SOCK_DGRAM, 0);
	for (i = 0; i < 2; i++) {
		snprintf(buf[i], sizeof(buf[i]), "name%d", i);
		set_msg(&msgs[i], &iovs[i], buf[i], strlen(buf[i]));
		msgs[i].msg_hdr.msg_name = &a;
		msgs[i].msg_hdr.msg_namelen = sizeof(a);
	}
	r = sendmmsg(tx, msgs, 2, 0);
	CHECK(r == 2 && msgs[0].msg_len == 5 && msgs[1].msg_len == 5,
	    "sendmmsg UDP msg_name");
	for (i = 0; i < 2; i++) {
		char rb[32];
		n = recv(rx, rb, sizeof(rb), 0);
		if (n != 5 || memcmp(rb, buf[i], 5) != 0)
			break;
	}
	CHECK(i == 2, "sendmmsg UDP msg_name received");
	close(tx);
	close(rx);

	/* AF_UNIX datagram. */
	if (socketpair(AF_UNIX, SOCK_DGRAM, 0, sv) < 0) {
		perror("socketpair");
		return (1);
	}
	for (i = 0; i < 4; i++) {
		snprintf(buf[i], sizeof(buf[i]), "unix%d", i);
		set_msg(&msgs[i], &iovs[i], buf[i], strlen(buf[i]));
	}
	r = sendmmsg(sv[0], msgs, 4, 0);
	CHECK(r == 4 && msgs[3].msg_len == 5,
	    "sendmmsg AF_UNIX dgram returns 4");
	for (i = 0; i < 4; i++) {
		char rb[32];
		n = recv(sv[1], rb, sizeof(rb), 0);
		if (n != 5 || memcmp(rb, buf[i], 5) != 0)
			break;
	}
	CHECK(i == 4, "sendmmsg AF_UNIX dgram received");
	close(sv[0]);
	close(sv[1]);

	/* Zero length and bad descriptors. */
	if (udp_pair(&tx, &rx, NULL) < 0)
		return (1);
	set_msg(&msgs[0], &iovs[0], "x", 1);
	CHECK(sendmmsg(tx, msgs, 0, 0) == 0, "sendmmsg vlen 0 returns 0");
	CHECK(sendmmsg(-1, msgs, 1, 0) == -1 && errno == EBADF,
	    "sendmmsg bad fd EBADF");
	if (pipe(p) != 0)
		return (1);
	CHECK(sendmmsg(p[1], msgs, 1, 0) == -1 && errno == ENOTSOCK,
	    "sendmmsg non-socket ENOTSOCK");
	CHECK(sendmmsg(-1, NULL, 0, 0) == -1 && errno == EBADF,
	    "sendmmsg bad fd vlen 0 EBADF");
	CHECK(sendmmsg(p[1], NULL, 0, 0) == -1 && errno == ENOTSOCK,
	    "sendmmsg non-socket vlen 0 ENOTSOCK");
	close(p[0]);
	close(p[1]);

	/* Bad pointers and limits. */
	set_msg(&msgs[0], &iovs[0], "z", 1);
	CHECK(sendmmsg(tx, NULL, 1, 0) == -1 && errno == EFAULT,
	    "sendmmsg NULL mmsg EFAULT");
	CHECK(sendmmsg(tx, (struct mmsghdr *)-1, 1, 0) == -1 &&
	    errno == EFAULT, "sendmmsg bad mmsg pointer EFAULT");
	set_msg(&msgs[0], &iovs[0], "z", 1);
	msgs[0].msg_hdr.msg_iov = NULL;
	CHECK(sendmmsg(tx, msgs, 1, 0) == -1 && errno == EFAULT,
	    "sendmmsg NULL iov EFAULT");
	set_msg(&msgs[0], &iovs[0], "z", 1);
	msgs[0].msg_hdr.msg_iovlen = 1025;
	CHECK(sendmmsg(tx, msgs, 1, 0) == -1 && errno == EMSGSIZE,
	    "sendmmsg iovlen > UIO_MAXIOV EMSGSIZE");
	set_msg(&msgs[0], &iovs[0], "z", 1);
	msgs[0].msg_hdr.msg_iovlen = -1;
	CHECK(sendmmsg(tx, msgs, 1, 0) == -1 && errno == EMSGSIZE,
	    "sendmmsg negative iovlen EMSGSIZE");
	set_msg(&msgs[0], &iovs[0], "z", 1);
	msgs[0].msg_hdr.msg_name = (void *)1;
	msgs[0].msg_hdr.msg_namelen = sizeof(a);
	CHECK(sendmmsg(tx, msgs, 1, 0) == -1 && errno == EFAULT,
	    "sendmmsg bad msg_name EFAULT");
	set_msg(&msgs[0], &iovs[0], "z", 1);
	msgs[0].msg_hdr.msg_control = (void *)1;
	msgs[0].msg_hdr.msg_controllen = sizeof(struct cmsghdr);
	CHECK(sendmmsg(tx, msgs, 1, 0) == -1 && errno == EFAULT,
	    "sendmmsg bad msg_control EFAULT");
	set_msg(&msgs[0], &iovs[0], "z", 1);
	msgs[0].msg_hdr.msg_control = msgs;
	msgs[0].msg_hdr.msg_controllen = sizeof(struct cmsghdr) - 1;
	CHECK(sendmmsg(tx, msgs, 1, 0) == -1 && errno == EINVAL,
	    "sendmmsg short msg_control EINVAL");

	/* mmsg element crossing into an unmapped page. */
	{
		long ps = sysconf(_SC_PAGESIZE);
		char *map = mmap(NULL, 2 * (size_t)ps, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE, -1, 0);
		struct mmsghdr *badm;

		if (map == MAP_FAILED) {
			bad("mmap guard page");
		} else {
			mprotect(map + ps, (size_t)ps, PROT_NONE);
			badm = (struct mmsghdr *)(map + ps - 8);
			CHECK(sendmmsg(tx, badm, 1, 0) == -1 &&
			    errno == EFAULT, "sendmmsg guard page EFAULT");
			munmap(map, 2 * (size_t)ps);
		}
	}

	/* Bad iov pointers and partial failure on AF_UNIX. */
	{
		int usv[2];

		if (socketpair(AF_UNIX, SOCK_DGRAM, 0, usv) < 0)
			return (1);
		set_msg(&msgs[0], &iovs[0], (void *)1, 1);
		CHECK(sendmmsg(usv[0], msgs, 1, 0) == -1 &&
		    errno == EFAULT, "sendmmsg bad iov_base EFAULT");
		set_msg(&msgs[0], &iovs[0], (void *)1, 4096);
		CHECK(sendmmsg(usv[0], msgs, 1, 0) == -1 &&
		    errno == EFAULT, "sendmmsg large bad iov_base EFAULT");

		/* Partial failure: first message sent, second bad pointer. */
		set_msg(&msgs[0], &iovs[0], "first", 5);
		set_msg(&msgs[1], &iovs[1], (void *)1, 1);
		r = sendmmsg(usv[0], msgs, 2, 0);
		CHECK(r == 1 && msgs[0].msg_len == 5,
		    "sendmmsg partial failure returns 1");
		{
			char rb[16];

			n = recv(usv[1], rb, sizeof(rb), 0);
			CHECK(n == 5 && memcmp(rb, "first", 5) == 0,
			    "sendmmsg partial failure first message sent");
		}
		set_msg(&msgs[0], &iovs[0], (void *)1, 1);
		CHECK(sendmmsg(usv[0], msgs, 1, 0) == -1 &&
		    errno == EFAULT, "sendmmsg first message failure EFAULT");
		close(usv[0]);
		close(usv[1]);
	}
	close(tx);
	close(rx);

	/* Non-blocking full queue. */
	if (socketpair(AF_UNIX, SOCK_DGRAM, 0, sv) < 0)
		return (1);
	if (fcntl(sv[0], F_SETFL, O_NONBLOCK) < 0)
		return (1);
	memset(buf[0], 'q', 1024);
	set_msg(&msgs[0], &iovs[0], buf[0], 1024);
	set_msg(&msgs[1], &iovs[1], buf[0], 1024);
	for (i = 0; i < 100000; i++) {
		if (send(sv[0], buf[0], 1024, 0) < 0)
			break;
	}
	CHECK(i < 100000 && (errno == EAGAIN || errno == EWOULDBLOCK ||
	    errno == ENOBUFS), "filled AF_UNIX dgram queue");
	r = sendmmsg(sv[0], msgs, 2, 0);
	CHECK(r == -1 && (errno == EAGAIN || errno == EWOULDBLOCK ||
	    errno == ENOBUFS), "sendmmsg non-blocking full queue error");
	close(sv[0]);
	close(sv[1]);

	/* Successful SCM_RIGHTS passing with sendmmsg. */
	{
		int pfd[2], rfd;
		char c;
		char cbuf[CMSG_SPACE(sizeof(int))];
		char rcbuf[CMSG_SPACE(sizeof(int))];
		char data = 'S', rdata = 0;
		struct cmsghdr *cmsg;
		struct mmsghdr sm;
		struct iovec si, ri;
		struct msghdr rmh;

		if (pipe(pfd) != 0)
			return (1);
		if (socketpair(AF_UNIX, SOCK_DGRAM, 0, sv) < 0)
			return (1);
		memset(&sm, 0, sizeof(sm));
		memset(&si, 0, sizeof(si));
		memset(cbuf, 0, sizeof(cbuf));
		si.iov_base = &data;
		si.iov_len = 1;
		sm.msg_hdr.msg_iov = &si;
		sm.msg_hdr.msg_iovlen = 1;
		sm.msg_hdr.msg_control = cbuf;
		sm.msg_hdr.msg_controllen = sizeof(cbuf);
		cmsg = CMSG_FIRSTHDR(&sm.msg_hdr);
		cmsg->cmsg_len = CMSG_LEN(sizeof(int));
		cmsg->cmsg_level = SOL_SOCKET;
		cmsg->cmsg_type = SCM_RIGHTS;
		memcpy(CMSG_DATA(cmsg), &pfd[0], sizeof(int));
		r = sendmmsg(sv[0], &sm, 1, 0);
		CHECK(r == 1 && sm.msg_len == 1,
		    "sendmmsg SCM_RIGHTS sends");
		memset(&rmh, 0, sizeof(rmh));
		memset(&ri, 0, sizeof(ri));
		memset(rcbuf, 0, sizeof(rcbuf));
		ri.iov_base = &rdata;
		ri.iov_len = 1;
		rmh.msg_iov = &ri;
		rmh.msg_iovlen = 1;
		rmh.msg_control = rcbuf;
		rmh.msg_controllen = sizeof(rcbuf);
		r = recvmsg(sv[1], &rmh, 0);
		CHECK(r == 1 && rdata == 'S',
		    "sendmmsg SCM_RIGHTS message received");
		rfd = -1;
		cmsg = CMSG_FIRSTHDR(&rmh);
		if (cmsg != NULL && cmsg->cmsg_level == SOL_SOCKET &&
		    cmsg->cmsg_type == SCM_RIGHTS &&
		    cmsg->cmsg_len >= CMSG_LEN(sizeof(int)))
			memcpy(&rfd, CMSG_DATA(cmsg), sizeof(rfd));
		CHECK(rfd >= 0, "sendmmsg SCM_RIGHTS fd received");
		if (rfd >= 0) {
			CHECK(write(pfd[1], "q", 1) == 1 &&
			    read(rfd, &c, 1) == 1 && c == 'q',
			    "sendmmsg SCM_RIGHTS fd usable");
			close(rfd);
		}
		close(pfd[0]);
		close(pfd[1]);
		close(sv[0]);
		close(sv[1]);
	}

	/* Short stream send stops the batch. */
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) < 0)
		return (1);
	{
		static char bigbuf[1 << 20];
		int sndbuf = 4096, drained;
		char drain[1024];

		setsockopt(sv[0], SOL_SOCKET, SO_SNDBUF, &sndbuf,
		    sizeof(sndbuf));
		if (fcntl(sv[0], F_SETFL, O_NONBLOCK) < 0)
			return (1);
		memset(buf[0], 'f', 1024);
		for (i = 0; i < 100000; i++) {
			if (send(sv[0], buf[0], 1024, 0) < 0)
				break;
		}
		CHECK(i < 100000 && (errno == EAGAIN ||
		    errno == EWOULDBLOCK), "filled AF_UNIX stream queue");
		drained = (int)recv(sv[1], drain, sizeof(drain), 0);
		CHECK(drained > 0, "drained AF_UNIX stream");
		memset(bigbuf, 'A', sizeof(bigbuf));
		set_msg(&msgs[0], &iovs[0], bigbuf, sizeof(bigbuf));
		set_msg(&msgs[1], &iovs[1], &buf[1][0], 1);
		msgs[0].msg_len = 0xdeadbeefU;
		msgs[1].msg_len = 0xdeadbeefU;
		r = sendmmsg(sv[0], msgs, 2, 0);
		CHECK(r == 1 && msgs[0].msg_len > 0 &&
		    msgs[0].msg_len < sizeof(bigbuf) &&
		    msgs[1].msg_len == 0xdeadbeefU,
		    "sendmmsg stops after short stream send");
	}
	close(sv[0]);
	close(sv[1]);

	/* Large vlen is capped at UIO_MAXIOV. */
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) < 0 || pipe(p) != 0)
		return (1);
	{
		pid_t pid;
		int status, count = -1;
		ssize_t got;

		pid = fork();
		if (pid == 0) {
			char c;
			int cnt = 0;

			close(sv[0]);
			close(p[0]);
			for (;;) {
				got = recv(sv[1], &c, 1, 0);
				if (got <= 0 || c == 'E')
					break;
				cnt++;
			}
			write(p[1], &cnt, sizeof(cnt));
			_exit(0);
		}
		close(sv[1]);
		close(p[1]);
		for (i = 0; i < 2048; i++) {
			buf[i][0] = 'a';
			set_msg(&msgs[i], &iovs[i], &buf[i][0], 1);
			msgs[i].msg_len = 0xdeadbeefU;
		}
		r = sendmmsg(sv[0], msgs, 2048, 0);
		{
			char e = 'E';

			send(sv[0], &e, 1, 0);
		}
		got = read(p[0], &count, sizeof(count));
		waitpid(pid, &status, 0);
		CHECK(r == 1024, "sendmmsg large vlen capped at 1024");
		CHECK(got == (ssize_t)sizeof(count) && count == 1024,
		    "sendmmsg sent exactly 1024 large vlen messages");
		for (i = 0; i < 1024; i++) {
			if (msgs[i].msg_len != 1)
				break;
		}
		CHECK(i == 1024, "sendmmsg large vlen msg_len first 1024");
		for (i = 1024; i < 2048; i++) {
			if (msgs[i].msg_len != 0xdeadbeefU)
				break;
		}
		CHECK(i == 2048, "sendmmsg large vlen did not touch rest");
		close(p[0]);
		close(sv[0]);
	}

	printf("SUMMARY pass=%d fail=%d\n", npass, nfail);
	return (nfail != 0);
}
