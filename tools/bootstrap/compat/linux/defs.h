#include <sys/param.h>
#include <sys/sysmacros.h>
#include <limits.h>

#define st_atimespec st_atim
#define st_mtimespec st_mtim
#define st_ctimespec st_ctim
#define __pure __attribute__((__pure__))
#define __unused	__attribute__((__unused__))
#define EFTYPE		EINVAL
#define MAXBSIZE	65536
#define UID_MAX		UINT_MAX
#define GID_MAX		UINT_MAX
#define QUAD_MIN LLONG_MIN
#define QUAD_MAX LLONG_MAX
#define __printf0like(a, b) __printflike(a, b)
