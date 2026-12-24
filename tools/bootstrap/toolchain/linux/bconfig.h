#include_next "bconfig.h"
/* Use the C++ declarations provided by glibc. */
#ifdef __cplusplus
#undef HAVE_DECL_BASENAME
#define HAVE_DECL_BASENAME 1
#undef HAVE_DECL_STRVERSCMP
#define HAVE_DECL_STRVERSCMP 1
#endif
