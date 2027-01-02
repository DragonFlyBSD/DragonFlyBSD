#pragma once
#include <stddef.h>
#include <stdint.h>
#include <sys/time.h>
#ifdef __linux__
#include_next <libutil.h>
#define MAXFRAG 8
#define MAXPHYS (128 * 1024)
#define DEV_BSHIFT 9
#define DEV_BSIZE (1 << DEV_BSHIFT)
#else
#include <util.h>

/* DragonFly sys/stat.h flag used by the distribution directory tree. */
#define UF_XLINK 0x00000100
#endif

void *emalloc(size_t);
void *ecalloc(size_t, size_t);
void *erealloc(void *, size_t);
char *estrdup(const char *);
char *estrndup(const char *, size_t);
size_t estrlcpy(char *, const char *, size_t);
size_t estrlcat(char *, const char *, size_t);
long long strsuftoll(const char *, const char *, long long, long long);
long long strsuftollx(const char *, const char *, long long, long long, char *, size_t);
