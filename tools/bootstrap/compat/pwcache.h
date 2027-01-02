#ifndef DFLY_BOOTSTRAP_PWCACHE_H
#define DFLY_BOOTSTRAP_PWCACHE_H

/* Include host declarations before renaming the account lookup functions. */
#include <sys/types.h>
#include <grp.h>
#include <pwd.h>
#ifdef __linux__
#include <libutil.h>
#include "linux/defs.h"

/* The reset callbacks are optional in pwcache. */
#define setgroupent	NULL
#define setpassent	NULL
#else
#include <util.h>
#endif

#define NELEM(a)	(sizeof(a) / sizeof((a)[0]))
#define _DIAGASSERT	assert
#define EMBED_LIB_SRC	1

/* Use the tree's account cache for lookups against the staged databases. */
#define user_from_uid	dfly_user_from_uid
#define group_from_gid	dfly_group_from_gid

const char *user_from_uid(uid_t, int);
const char *group_from_gid(gid_t, int);
int uid_from_user(const char *, uid_t *);
int gid_from_group(const char *, gid_t *);
int pwcache_userdb(int (*)(int), void (*)(void),
    struct passwd *(*)(const char *), struct passwd *(*)(uid_t));
int pwcache_groupdb(int (*)(int), void (*)(void),
    struct group *(*)(const char *), struct group *(*)(gid_t));

#endif
