/* Let gas/as.h provide the prototype missing from Darwin string.h. */
#include_next "config.h"
#undef HAVE_DECL_MEMPCPY
#define HAVE_DECL_MEMPCPY 0
