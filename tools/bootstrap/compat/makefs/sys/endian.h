#define bswap16 __builtin_bswap16
#define bswap32 __builtin_bswap32
#define bswap64 __builtin_bswap64

#ifdef __linux__
#include_next <sys/endian.h>
#else
#include <libkern/OSByteOrder.h>
#define le16dec(p) OSReadLittleInt16(p, 0)
#define le32dec(p) OSReadLittleInt32(p, 0)
#define le16enc(p, v) OSWriteLittleInt16(p, 0, v)
#define le32enc(p, v) OSWriteLittleInt32(p, 0, v)
#define htole16 OSSwapHostToLittleInt16
#define le16toh OSSwapLittleToHostInt16
#endif
