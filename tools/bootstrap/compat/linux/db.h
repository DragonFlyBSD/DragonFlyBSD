/* The bootstrap tools only use DragonFly's hash database format. */
#include <stdint.h>
#define __DBINTERFACE_PRIVATE
#include "../../../../include/db.h"

DB *dbopen(const char *, int, mode_t, DBTYPE, const void *);
#include "getcap.h"
