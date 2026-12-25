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

#include <sys/param.h>
#include <stand.h>
#include <string.h>
#include "bootstrap.h"
#include "dloader.h"

/*
 * The first line of nextboot.conf is overwritten in place with this.
 * Both markers are 21 bytes; the trailing space pads the shorter one.
 * A longer first line is padded with spaces, so only that line is
 * touched.
 */
static char nextboot_marker[] = "nextboot_enable=\"NO\" ";

#define NEXTBOOT_BUFSZ	1024

/*
 * Set by command_menu() when the boot is unattended: the countdown ran
 * out or Enter was pressed.  Any other key is a manual choice, which
 * consumes the entry without applying it.
 */
int nextboot_autoboot;

/*
 * Parse one "var=value" line.  The value may be quoted.  Returns 0 and
 * fills in name and value, or -1 if the line is not an assignment.
 */
static int
nextboot_parse_line(char *line, char **namep, char **valuep)
{
	char *end, *eq, *name, *p, *value;

	p = line;
	while (*p == ' ' || *p == '\t')
		++p;
	if (*p == '\0' || *p == '\n' || *p == '#')
		return (-1);

	eq = strchr(p, '=');
	if (eq == NULL)
		return (-1);
	name = p;
	*eq = '\0';
	value = eq + 1;

	end = name + strlen(name);
	while (end > name && (end[-1] == ' ' || end[-1] == '\t'))
		*--end = '\0';
	if (*name == '\0')
		return (-1);

	while (*value == ' ' || *value == '\t')
		++value;
	end = value + strlen(value);
	while (end > value && (end[-1] == '\n' || end[-1] == '\r' ||
	    end[-1] == ' ' || end[-1] == '\t')) {
		*--end = '\0';
	}
	if (*value == '"') {
		if (end - value < 2 || end[-1] != '"')
			return (-1);
		end[-1] = '\0';
		++value;
	}

	*namep = name;
	*valuep = value;
	return (0);
}

/*
 * A name has to survive the trip to the kernel environment, so only
 * accept the characters a loader.conf variable can have.
 */
static int
nextboot_name_ok(const char *name)
{
	for (; *name != '\0'; ++name) {
		if ((*name >= 'A' && *name <= 'Z') ||
		    (*name >= 'a' && *name <= 'z') ||
		    (*name >= '0' && *name <= '9') ||
		    *name == '_' || *name == '.') {
			continue;
		}
		return (0);
	}
	return (1);
}

static void
nextboot_file_path(const char *base, char *path, size_t pathsz)
{
	snprintf(path, pathsz, "%snextboot.conf", base);
}

/*
 * Read the entry from ${base}nextboot.conf.
 */
static int
nextboot_file_read(const char *base, char *buf, size_t bufsz, size_t *lenp,
    int *truncp, const char **srcp)
{
	static char path[MAXPATHLEN];
	size_t len;
	int c, error, fd, n;

	nextboot_file_path(base, path, sizeof(path));
	fd = open(path, O_RDONLY);
	if (fd < 0) {
		error = errno;
		if (error != ENOENT)
			printf("nextboot: cannot open %s: %s\n", path,
			    strerror(error));
		return (error);
	}

	len = 0;
	while (len < bufsz) {
		n = read(fd, buf + len, bufsz - len);
		if (n < 0) {
			error = errno;
			printf("nextboot: cannot read %s: %s\n", path,
			    strerror(error));
			close(fd);
			return (error);
		}
		if (n == 0)
			break;
		len += n;
	}
	c = 0;
	*truncp = 0;
	if (len == bufsz && read(fd, &c, 1) == 1)
		*truncp = 1;	/* the file continues past the buffer */
	close(fd);
	buf[len] = '\0';
	*lenp = len;
	*srcp = path;
	return (0);
}

static int
nextboot_file_consume(const char *base, size_t len_first)
{
	static char path[MAXPATHLEN];
	static char first[NEXTBOOT_BUFSZ + 1];
	int error, fd;

	nextboot_file_path(base, path, sizeof(path));
	if (len_first < sizeof(nextboot_marker) - 1) {
		printf("nextboot: %s: first line must be "
		    "nextboot_enable=\"YES\", ignoring\n", path);
		return (EINVAL);
	}
	memcpy(first, nextboot_marker, sizeof(nextboot_marker) - 1);
	memset(first + sizeof(nextboot_marker) - 1, ' ',
	    len_first - (sizeof(nextboot_marker) - 1));

	fd = open(path, O_RDWR);
	if (fd < 0) {
		printf("nextboot: cannot open %s for writing: %s, ignoring\n",
		    path, strerror(errno));
		return (errno);
	}
	if (write(fd, first, len_first) < 0) {
		error = errno;
		printf("nextboot: cannot consume %s: %s, ignoring\n", path,
		    strerror(error));
		close(fd);
		return (error);
	}
	close(fd);
	return (0);
}

int
nextboot_file_armed(const char *base, char *path, size_t pathsz)
{
	static char buf[NEXTBOOT_BUFSZ + 1];
	char *name, *nl, *value;
	int fd, n;

	nextboot_file_path(base, path, pathsz);
	fd = open(path, O_RDONLY);
	if (fd < 0)
		return (0);
	n = read(fd, buf, NEXTBOOT_BUFSZ);
	close(fd);
	if (n <= 0)
		return (0);
	buf[n] = '\0';
	nl = strchr(buf, '\n');
	if (nl != NULL)
		*nl = '\0';
	return (nextboot_parse_line(buf, &name, &value) == 0 &&
	    strcmp(name, "nextboot_enable") == 0 &&
	    (strcmp(value, "YES") == 0 || strcmp(value, "yes") == 0));
}

/*
 * The entry is read before the loader configuration, so that the target
 * directory is known when dloader.rc builds the menu and before any
 * kernel directory is entered.  It is validated and consumed before
 * "default_kernel" is set: an entry that cannot be consumed, or whose
 * target is invalid, must not select a kernel.
 */
static char nextboot_base[MAXPATHLEN];
static char nextboot_dir[MAXPATHLEN];
static char nextboot_bound[64];
static char nextboot_conf[NEXTBOOT_BUFSZ + 1];
static int nextboot_state;	/* 0 not read, 1 selected, 2 done */

static int
nextboot_read(char *buf, size_t bufsz, size_t *lenp, int *truncp,
    const char **srcp)
{
	if (archsw.arch_nextboot_read != NULL)
		return (archsw.arch_nextboot_read(nextboot_base, buf, bufsz,
		    lenp, truncp, srcp));
	return (nextboot_file_read(nextboot_base, buf, bufsz, lenp, truncp,
	    srcp));
}

static int
nextboot_consume(size_t len_first)
{
	if (archsw.arch_nextboot_consume != NULL)
		return (archsw.arch_nextboot_consume(len_first));
	return (nextboot_file_consume(nextboot_base, len_first));
}

/*
 * Discard the entry.  If it cannot be consumed it stays armed, which is
 * reported; nothing is applied either way.
 */
static void
nextboot_discard(size_t len_first)
{
	if (nextboot_consume(len_first) != 0)
		printf("nextboot: the entry stays armed\n");
}

static int
nextboot_conf_add(const char *name, const char *value)
{
	size_t len;

	len = strlen(nextboot_conf);
	if (len + strlen(name) + strlen(value) + 2 >= sizeof(nextboot_conf))
		return (-1);
	snprintf(nextboot_conf + len, sizeof(nextboot_conf) - len, "%s=%s\n",
	    name, value);
	return (0);
}

/*
 * The kernel directory name is appended to ${base} and is used in menu
 * commands, so only accept what a directory name can contain.
 */
static int
nextboot_kernel_ok(const char *name)
{
	if (*name == '\0')
		return (0);
	for (; *name != '\0'; ++name) {
		if ((*name >= 'A' && *name <= 'Z') ||
		    (*name >= 'a' && *name <= 'z') ||
		    (*name >= '0' && *name <= '9') ||
		    *name == '.' || *name == '_' || *name == '-') {
			continue;
		}
		return (0);
	}
	return (1);
}

/*
 * Compare the directory the menu really entered with the validated one;
 * DirBase has a trailing slash.
 */
static int
nextboot_same_dir(const char *dir)
{
	size_t len;

	len = strlen(DirBase);
	while (len > 1 && DirBase[len - 1] == '/')
		--len;
	return (strncmp(dir, DirBase, len) == 0 && dir[len] == '\0');
}

/*
 * Read, bind and validate the entry, then select its kernel directory.
 */
void
nextboot_reserve(void)
{
	static char buf[NEXTBOOT_BUFSZ + 1];
	static char kpath[MAXPATHLEN];
	static char fpath[MAXPATHLEN];
	char *kernel, *name, *nl, *p, *part, *value;
	const char *bound, *src;
	size_t len, len_first;
	struct stat st;
	unsigned char magic[4];
	int error, fd, too_long, truncated;

	if (nextboot_state != 0)
		return;
	nextboot_state = 2;	/* only try once */
	if (getenv("nextboot_enable") != NULL &&
	    strcmp(getenv("nextboot_enable"), "NO") == 0) {
		return;
	}

	/*
	 * The identifier of the partition this boot is bound to is also
	 * exported for the running system, so ask for it even when there
	 * is no entry.
	 */
	bound = NULL;
	if (archsw.arch_nextboot_partition != NULL) {
		bound = archsw.arch_nextboot_partition();
		if (bound != NULL)
			snprintf(nextboot_bound, sizeof(nextboot_bound), "%s",
			    bound);
	}

	p = getenv("base");
	snprintf(nextboot_base, sizeof(nextboot_base), "%s",
	    p != NULL ? p : "/");

	src = NULL;
	truncated = 0;
	error = nextboot_read(buf, NEXTBOOT_BUFSZ, &len, &truncated, &src);
	if (error != 0)
		return;

	/*
	 * Only the first line decides whether nextboot is enabled.  It is
	 * cut off here and skipped by the assignment loop below.
	 */
	nl = strchr(buf, '\n');
	if (nl != NULL) {
		*nl = '\0';
		p = nl + 1;
		len_first = nl - buf;
	} else {
		p = buf + strlen(buf);
		len_first = strlen(buf);
	}
	if (nextboot_parse_line(buf, &name, &value) != 0 ||
	    strcmp(name, "nextboot_enable") != 0 ||
	    (strcmp(value, "YES") != 0 && strcmp(value, "yes") != 0)) {
		return;
	}

	/*
	 * The loader applies only what fits into the buffer: drop the
	 * line the read stopped in.
	 */
	if (truncated) {
		printf("nextboot: %s: longer than %d bytes, "
		    "ignoring the rest\n", src, NEXTBOOT_BUFSZ);
		nl = strrchr(p, '\n');
		if (nl != NULL)
			*nl = '\0';
		else
			*p = '\0';
	}

	/*
	 * The entry is one unit: collect it first, then decide.
	 */
	kernel = NULL;
	part = NULL;
	too_long = 0;
	nextboot_conf[0] = '\0';
	while (*p != '\0') {
		nl = strchr(p, '\n');
		if (nl != NULL)
			*nl = '\0';
		if (nextboot_parse_line(p, &name, &value) == 0) {
			if (!nextboot_name_ok(name)) {
				printf("nextboot: ignoring line with bad name\n");
			} else if (strcmp(name, "nextboot_enable") == 0) {
				/* Used above. */
			} else if (strcmp(name, "kernel") == 0) {
				kernel = value;
			} else if (strcmp(name, "partition") == 0) {
				part = value;
			} else if (nextboot_conf_add(name, value) != 0) {
				too_long = 1;
			}
		} else if (*p != '\0' && *p != ' ' && *p != '\t' &&
		    *p != '#') {
			printf("nextboot: ignoring line without assignment\n");
		}
		if (nl == NULL)
			break;
		p = nl + 1;
	}

	/*
	 * An entry for another boot partition is not this boot's entry: it
	 * is left armed, for the boot it belongs to.  This is also the case
	 * for a boot device that has no partition identifier, such as
	 * installation media.
	 */
	if (archsw.arch_nextboot_partition != NULL) {
		if (part == NULL) {
			printf("nextboot: the entry is not bound to a boot "
			    "partition, ignoring it\n");
			return;
		}
		if (bound == NULL) {
			printf("nextboot: entry is for partition %s, this boot "
			    "device has no boot partition identifier, "
			    "ignoring it\n", part);
			return;
		}
		if (strcasecmp(part, bound) != 0) {
			printf("nextboot: entry is for partition %s, this boot "
			    "is %s, ignoring it\n", part, bound);
			return;
		}
	}

	if (too_long) {
		printf("nextboot: entry too long, discarded\n");
		nextboot_discard(len_first);
		return;
	}
	if (kernel != NULL && !nextboot_kernel_ok(kernel)) {
		printf("nextboot: bad kernel directory name \"%s\", entry "
		    "discarded\n", kernel);
		nextboot_discard(len_first);
		return;
	}

	/*
	 * Validate the whole entry before anything is applied: the kernel
	 * directory has to exist and hold a kernel.
	 */
	if (kernel != NULL) {
		snprintf(kpath, sizeof(kpath), "%s%s", nextboot_base, kernel);
	} else {
		p = getenv("default_kernel");
		snprintf(kpath, sizeof(kpath), "%s%s", nextboot_base,
		    p != NULL ? p : "kernel");
	}
	if (rel_stat(kpath, &st) != 0 || S_ISDIR(st.st_mode) == 0) {
		printf("nextboot: %s: not a directory, entry discarded\n",
		    kpath);
		nextboot_discard(len_first);
		return;
	}
	snprintf(fpath, sizeof(fpath), "%s/kernel", kpath);
	fd = rel_open(fpath, NULL, O_RDONLY);
	if (fd < 0) {
		printf("nextboot: %s: %s, entry discarded\n", fpath,
		    strerror(errno));
		nextboot_discard(len_first);
		return;
	}
	if (read(fd, magic, sizeof(magic)) != (ssize_t)sizeof(magic) ||
	    memcmp(magic, "\177ELF", sizeof(magic)) != 0) {
		close(fd);
		printf("nextboot: %s is not a kernel, entry discarded\n",
		    fpath);
		nextboot_discard(len_first);
		return;
	}
	close(fd);

	/*
	 * Consume the entry before selecting the kernel: if this fails, the
	 * boot is a normal one, so a kernel that does not come up cannot be
	 * selected again on every reset.
	 */
	if (nextboot_consume(len_first) != 0) {
		printf("nextboot: cannot consume the entry, not selecting "
		    "it\n");
		return;
	}
	setenv("nextboot_enable", "NO", 1);
	snprintf(nextboot_dir, sizeof(nextboot_dir), "%s", kpath);
	if (kernel != NULL)
		setenv("default_kernel", kernel, 1);
	nextboot_state = 1;
}

/*
 * Apply the selected entry's settings, before the kernel is loaded.
 */
void
nextboot_apply(void)
{
	char *p, *nl;
	const char *bound;

	if (nextboot_state != 1)
		return;
	nextboot_state = 2;

	/*
	 * currdev can still change after the entry was read; the settings
	 * must not go to another boot device.
	 */
	if (archsw.arch_nextboot_partition != NULL) {
		bound = archsw.arch_nextboot_partition();
		if (bound == NULL || strcmp(bound, nextboot_bound) != 0) {
			printf("nextboot: the boot device changed, entry "
			    "discarded\n");
			return;
		}
	}
	if (!nextboot_same_dir(nextboot_dir)) {
		printf("nextboot: the boot menu selected %s, not %s: entry "
		    "discarded; use ${default_kernel} in a custom "
		    "dloader.menu\n", DirBase, nextboot_dir);
		return;
	}
	if (!nextboot_autoboot) {
		printf("nextboot: manual choice, entry discarded\n");
		return;
	}

	/*
	 * Apply the var="value" lines.  Nothing else from the entry is
	 * executed.
	 */
	for (p = nextboot_conf; *p != '\0'; p = nl + 1) {
		nl = strchr(p, '\n');
		if (nl != NULL)
			*nl = '\0';
		dloader_set_var(p);
		if (nl == NULL)
			break;
	}
	printf("nextboot: one-shot boot of %s (entry consumed)\n",
	    nextboot_dir);
}
