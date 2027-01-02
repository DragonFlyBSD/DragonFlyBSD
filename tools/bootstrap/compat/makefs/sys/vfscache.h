#pragma once
#ifdef __linux__
enum vtype { VNON, VREG, VDIR, VBLK, VCHR, VLNK, VSOCK, VFIFO, VBAD };
#else
#include <sys/vnode.h>
#endif
