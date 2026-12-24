/* Look up loaded images through dyld on Darwin. */
#include_next "config.h"
#undef HAVE_DL_ITERATE_PHDR
#undef HAVE_KERN_PROC
#undef HAVE_KERN_PROC_ARGS
#undef HAVE_LINK_H
#define HAVE_MACH_O_DYLD_H 1
