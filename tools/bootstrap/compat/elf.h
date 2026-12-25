/* Expand nested ELF name macros before token pasting on Darwin. */
#include <sys/cdefs.h>
#undef __CONCAT
#define __CONCAT1(x, y) x ## y
#define __CONCAT(x, y) __CONCAT1(x, y)
