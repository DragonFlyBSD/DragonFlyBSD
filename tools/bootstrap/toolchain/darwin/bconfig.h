#include_next "bconfig.h"
#include "stdio-compat.h"
/* Darwin has no posix_fallocate. */
#undef HAVE_POSIX_FALLOCATE
