#include <stdlib.h>

static inline void
srandomdev(void)
{
	srandom(arc4random());
}
