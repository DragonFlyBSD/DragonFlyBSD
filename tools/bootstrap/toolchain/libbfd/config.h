/* Retain the target BFD configuration without host procfs support. */
#include_next "config.h"
#undef HAVE_SYS_PROCFS_H
#undef HAVE_PRPSINFO_T
#undef HAVE_PRSTATUS_T
