#include <db.h>
#include <errno.h>

DB *
dbopen(const char *path, int flags, mode_t mode, DBTYPE type, const void *info)
{
	if (type != DB_HASH) {
		errno = EINVAL;
		return NULL;
	}
	return __hash_open(path, flags, mode, info, 0);
}
