#include_next "config.h"
/* Use the C++ declarations provided by glibc. */
#ifdef __cplusplus
#undef HAVE_DECL_BASENAME
#define HAVE_DECL_BASENAME 1
#undef HAVE_DECL_STRVERSCMP
#define HAVE_DECL_STRVERSCMP 1
#endif
/* Use Linux interfaces instead of BSD process sysctls. */
#undef HAVE_SYSCTL
#undef HAVE_SYS_SYSCTL_H
#undef HAVE_KERN_PROC
#undef HAVE_KERN_PROC_ARGS
