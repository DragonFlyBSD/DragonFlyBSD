/*
 * Copyright (c) 2026 DragonFly Project.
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
 * 3. Neither the name of the copyright holder nor the names of its
 *    contributors may be used to endorse or promote products derived
 *    from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
 * FOR A PARTICULAR PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE
 * COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS
 * OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
 * AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
 * ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * rvn - Ravenports bootstrap stub for DragonFly BSD
 *
 * If /raven/sbin/rvn is installed, exec it with the original arguments.
 * Otherwise, with the user's confirmation, download and install rvn from
 * the Ravenports repository and exit.  The original command is not run
 * after a bootstrap.
 *
 * Build: cc -O2 -o rvn rvn.c -larchive -lfetch
 *        (add -lssl -lcrypto if libfetch needs them at link time)
 */
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <sys/param.h>

#include <archive.h>
#include <archive_entry.h>
#include <err.h>
#include <errno.h>
#include <fetch.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#define REPOSITE   "https://www.ravenports.com/repository"
#define DFMASTER   "https://avalon.dragonflybsd.org/ravenports"
#define RVN_SBIN   "/raven/sbin"
#define RVN        RVN_SBIN "/rvn"
#define CERT_DIR   "/raven/share/certs"
#define CERT_FILE  CERT_DIR "/ca-root-nss.crt"
#define FPRINT_DIR "/raven/etc/rvn/fingerprints/ravenports"
#define REPO_DIR   "/raven/etc/rvn/repos"
#define LOCAL_CONF "/raven/etc/rvn.conf"

static const char confirmation_message[] =
"The Ravenports package management tool is not yet installed on your system.\n"
"Do you want to fetch and install it now? [y/N]: ";

static const char insecure_message[] =
"Retry WITHOUT verifying the server certificate?\n"
"(the download cannot be authenticated) [y/N]: ";

/* ---------- helpers ---------- */

/*
 * Read one key on a terminal, or one line from redirected input.
 * Return 1 only if 'y' or 'Y' key is pressed.
 */
static int
ask_yes(const char *msg)
{
	struct termios saved, mode;
	unsigned char key;
	ssize_t n;
	int rc;

	if (!isatty(STDIN_FILENO)) {
	    int c, first;

	    fputs(msg, stdout);
	    fflush(stdout);
	    first = c = getchar();
	    while (c != '\n' && c != EOF)
		c = getchar();
	    return first == 'y' || first == 'Y';
	}

	if (tcgetattr(STDIN_FILENO, &saved) == -1) {
	    perror("tcgetattr");
	    return 0;
	}

	mode = saved;
	mode.c_lflag &= ~(ICANON | ECHO);
	mode.c_cc[VMIN] = 1;
	mode.c_cc[VTIME] = 0;

	if (tcsetattr(STDIN_FILENO, TCSANOW, &mode) == -1) {
	    perror("tcsetattr");
	    return 0;
	}

	fputs(msg, stdout);
	fflush(stdout);

	do {
	    n = read(STDIN_FILENO, &key, 1);
	} while (n == -1 && errno == EINTR);

	do {
	    rc = tcsetattr(STDIN_FILENO, TCSANOW, &saved);
	} while (rc == -1 && errno == EINTR);

	if (rc == -1) {
	    perror("restoring terminal settings");
	    return 0;
	}

	putchar('\n');
	fflush(stdout);
	return n == 1 && (key == 'y' || key == 'Y');
}

static void *
fetch_mem(const char *url, size_t *len)
{
	FILE *f;
	char *buf = NULL, tmp[8192];
	size_t n, total = 0;

	f = fetchGetURL(url, "");
	if (f == NULL && strncmp(url, "https://", 8) == 0 &&
	    getenv("SSL_NO_VERIFY_PEER") == NULL) {
		warnx("secure fetch of %s failed: %s", url, fetchLastErrString);
		warnx("if the system has CA certificates in a non-default "
		    "location, set SSL_CA_CERT_FILE (or SSL_CA_CERT_PATH) "
		    "and run this again");
		if (!ask_yes(insecure_message))
			exit(1);
		setenv("SSL_NO_VERIFY_PEER", "1", 1);
		f = fetchGetURL(url, "");
	}
	if (f == NULL)
		errx(1, "fetch %s: %s", url, fetchLastErrString);

	while ((n = fread(tmp, 1, sizeof(tmp), f)) > 0) {
		if ((buf = realloc(buf, total + n + 1)) == NULL)
			err(1, "realloc");
		memcpy(buf + total, tmp, n);
		total += n;
	}
	if (ferror(f))
		errx(1, "read error fetching %s", url);
	fclose(f);
	if (buf == NULL)
		errx(1, "empty response from %s", url);
	buf[total] = '\0';
	*len = total;
	return buf;
}

static void
mkpath(const char *path)
{
	char *s = strdup(path), *p;

	if (s == NULL)
		err(1, "strdup");
	for (p = s + 1; *p; p++) {
		if (*p == '/') {
			*p = '\0';
			if (mkdir(s, 0755) != 0 && access(s, F_OK) != 0)
				err(1, "mkdir %s", s);
			*p = '/';
		}
	}
	if (mkdir(s, 0755) != 0 && access(s, F_OK) != 0)
		err(1, "mkdir %s", s);
	free(s);
}

static void
write_text(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if (f == NULL || fputs(text, f) == EOF || fclose(f) != 0)
		err(1, "write %s", path);
}

static void
run(const char *const argv[])
{
	int st;
	pid_t pid = fork();

	if (pid < 0)
		err(1, "fork");
	if (pid == 0) {
		execv(argv[0], __DECONST(char *const *, argv));
		_exit(127);
	}
	if (waitpid(pid, &st, 0) < 0)
		err(1, "waitpid");
	if (!WIFEXITED(st) || WEXITSTATUS(st) != 0)
		errx(1, "command failed: %s %s", argv[0],
		    argv[1] ? argv[1] : "");
}

/* ---------- ABI selection ---------- */

static char *
get_abi(void)
{
	struct utsname u;
	char want[32];
	char *inv, *line, *save, *abi = NULL, *last = NULL;
	int maj = 0, min = 0;
	size_t len;

	if (uname(&u) != 0)
		err(1, "uname");
	if (sscanf(u.release, "%d.%d", &maj, &min) != 2)
		errx(1, "cannot parse release '%s'", u.release);
	if (min % 2)			/* odd (development) rounds up */
		min++;
	snprintf(want, sizeof(want), "%d.%d", maj, min);

	inv = fetch_mem(REPOSITE "/inventory.txt", &len);

	for (line = strtok_r(inv, "\n", &save); line != NULL;
	    line = strtok_r(NULL, "\n", &save)) {
		char *f[5], *tok, *s2;
		int nf = 0;

		for (tok = strtok_r(line, " \t", &s2); tok != NULL && nf < 5;
		    tok = strtok_r(NULL, " \t", &s2))
			f[nf++] = tok;
		if (nf < 5 || strcmp(f[0], "DragonFly") != 0 ||
		    strcmp(f[4], "rvn") != 0)
			continue;
		free(last);
		last = strdup(f[3]);
		if (strcmp(f[1], want) == 0) {
			free(abi);
			abi = strdup(f[3]);
		}
	}
	free(inv);

	if (abi == NULL) {		/* no exact match: newest listed */
		abi = last;
		last = NULL;
	}
	free(last);
	if (abi == NULL)
		errx(1, "no DragonFly rvn entry in inventory");
	return abi;
}

/* ---------- installation steps ---------- */

static void
create_tree(void)
{
	mkpath(FPRINT_DIR "/trusted");
	mkpath(REPO_DIR);
	mkpath(RVN_SBIN);
	mkpath(CERT_DIR);
	puts("Created /raven directory hierarchy");
}

static void
create_fingerprint(void)
{
	write_text(FPRINT_DIR "/trusted/Alpha-fingerprint",
	    "function: \"blake3\"\n"
	    "fingerprint: \"adcb0aeb115a8ca66e4cce5ad1d500ad235cc2eab0a14fdb8bb74f786b896c97\"\n");
	puts("Installed Alpha fingerprint file");
}

static void
create_repo_conf(void)
{
	/* ${ABI} is expanded by rvn itself, not by us */
	write_text(REPO_DIR "/raven.conf",
	    "DFMaster: {\n"
	    "    url            : " DFMASTER "/${ABI}\n"
	    "    enabled        : true\n"
	    "    master         : true\n"
	    "    signature_type : fingerprints\n"
	    "    fingerprints   : " FPRINT_DIR "\n"
	    "    priority       : 20\n"
	    "}\n"
	    "\n"
	    "Raven: {\n"
	    "    url            : " REPOSITE "/${ABI}\n"
	    "    enabled        : true\n"
	    "    master         : false\n"
	    "    signature_type : fingerprints\n"
	    "    fingerprints   : " FPRINT_DIR "\n"
	    "    priority       : 10\n"
	    "}\n");
	puts("Installed Remote Ravenports Repository configuration");
}

static void
extract_entry(struct archive *a, const char *dest, mode_t mode)
{
	char tmp[1024];
	const void *buf;
	size_t size;
	int64_t off;
	FILE *f;

	snprintf(tmp, sizeof(tmp), "%s.new", dest);
	if ((f = fopen(tmp, "w")) == NULL)
		err(1, "open %s", tmp);
	while (archive_read_data_block(a, &buf, &size, &off) == ARCHIVE_OK)
		if (fwrite(buf, 1, size, f) != size)
			err(1, "write %s", tmp);
	if (fclose(f) != 0 || chmod(tmp, mode) != 0 || rename(tmp, dest) != 0)
		err(1, "install %s", dest);
}

static void
install_rvn(const char *abi)
{
	char url[1024];
	void *tgz;
	size_t len;
	struct archive *a;
	struct archive_entry *e;
	int got_rvn = 0;

	snprintf(url, sizeof(url), "%s/%s/rvn.tgz", REPOSITE, abi);
	tgz = fetch_mem(url, &len);

	a = archive_read_new();
	archive_read_support_format_tar(a);
	archive_read_support_filter_gzip(a);
	if (archive_read_open_memory(a, tgz, len) != ARCHIVE_OK)
		errx(1, "cannot read rvn archive: %s", archive_error_string(a));

	while (archive_read_next_header(a, &e) == ARCHIVE_OK) {
		const char *name = archive_entry_pathname(e);

		if (strcmp(name, "rvn") == 0 || strcmp(name, "./rvn") == 0) {
			extract_entry(a, RVN, 0755);
			got_rvn = 1;
		} else if (strcmp(name, "ca-root-nss.crt") == 0 ||
		    strcmp(name, "./ca-root-nss.crt") == 0) {
			extract_entry(a, CERT_FILE, 0644);
		}
	}
	archive_read_free(a);
	free(tgz);

	if (!got_rvn)
		errx(1, "rvn binary not found in archive");
	puts("Installed rvn binary at " RVN_SBIN);
	puts("Installed NSS CA root certificate at " CERT_DIR);
}

/*
 * If rvn's own idea of the ABI differs from the one we downloaded,
 * create a custom rvn.conf defining the download ABI using
 * rvn.conf.sample as a template.
 */
static void
override_rvn_conf(const char *abi)
{
	FILE *p, *in, *out;
	char calc[256], buf[4096];
	size_t n;

	if ((p = popen(RVN " config abi", "r")) == NULL ||
	    fgets(calc, sizeof(calc), p) == NULL) {
		warnx("could not determine rvn's calculated ABI");
		if (p != NULL)
			pclose(p);
		return;
	}
	pclose(p);
	calc[strcspn(calc, "\r\n")] = '\0';
	if (strcmp(calc, abi) == 0)
		return;

	if ((out = fopen(LOCAL_CONF, "w")) == NULL)
		err(1, "open " LOCAL_CONF);
	fprintf(out, "ABI: %s\n", abi);

	if ((in = fopen(LOCAL_CONF ".sample", "r")) == NULL) {
		warnx(LOCAL_CONF ".sample not found; " LOCAL_CONF
		    " contains only the ABI setting");
	} else {
		while ((n = fread(buf, 1, sizeof(buf), in)) > 0)
			if (fwrite(buf, 1, n, out) != n)
				err(1, "write " LOCAL_CONF);
		fclose(in);
	}
	if (fclose(out) != 0)
		err(1, "write " LOCAL_CONF);
}

/* ---------- bootstrap driver ---------- */

static void
bootstrap(void)
{
	char *abi, abiopt[256];

	if (geteuid() != 0)
		errx(1, "rvn is not installed; run as root to bootstrap it");

	if (!ask_yes(confirmation_message))
		exit(1);

	abi = get_abi();
	snprintf(abiopt, sizeof(abiopt), "abi=%s", abi);

	create_tree();
	create_fingerprint();
	create_repo_conf();
	install_rvn(abi);

	/* the no-verify decision applies to the bootstrap downloads only */
	unsetenv("SSL_NO_VERIFY_PEER");

	run((const char *const[]){ RVN, "-o", abiopt, "catalog", "--force", NULL });
	unlink(LOCAL_CONF);
	run((const char *const[]){ RVN, "-o", abiopt, "install", "-y",
	    "rvn~set", "nss~caroot~std", NULL });
	override_rvn_conf(abi);

	puts("Ravenports bootstrap is complete.");
	puts("");
	puts("You can begin installing binary packages directly now.");
	puts("To build your own packages, run 'rvn install ravenports'");
	free(abi);
}

int
main(int argc, char **argv)
{
	(void)argc;

	if (access(RVN, X_OK) != 0) {
		bootstrap();
		return 0;
	}
	execv(RVN, argv);
	err(1, "exec %s", RVN);
}
