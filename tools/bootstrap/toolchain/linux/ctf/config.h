/* glibc passes the qsort_r context last. */
#include_next "config.h"
#undef HAVE_QSORT_R_COMPAR_LAST
#define HAVE_QSORT_R_ARG_LAST 1
#define HAVE_ENDIAN_H 1
