#include <sys/auxv.h>
#define issetugid() (getauxval(AT_SECURE) != 0)
#define rounddown2(x, y) ((x) & ~((y) - 1))
#define _open open
#define _close close
#define _read read
#define _write write
#define _fcntl fcntl
#define _fstat fstat
#define _sigprocmask sigprocmask
#define _unlink unlink
