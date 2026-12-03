/* nl_cfgio.h - shared config file I/O for both plugins (Vita only). */
#ifndef NL_CFGIO_H
#define NL_CFGIO_H
#include "nl_core.h"

#define NL_CFG_PATH "ux0:data/vitaflux.cfg"
/* Older builds kept it on ur0:, which the Settings app may not be able to
 * reach. Read once as a fallback; every save goes to NL_CFG_PATH. */
#define NL_CFG_LEGACY_PATH "ur0:data/vitaflux.cfg"
#define NL_CFG_MAX 2048

/* Not reentrant: serialise calls. */
/* Loads defaults + file. Optionally returns the raw text (NUL-terminated). */
void nl_cfg_load(nl_config *c, char *raw, int raw_size);
/* Writes c. Optionally returns the text written. 0 ok, <0 error. */
int nl_cfg_save(const nl_config *c, char *raw, int raw_size);
/* Read-modify-write of one key. On success *out holds the new config. */
int nl_cfg_update(const char *key, int value, nl_config *out, char *raw, int raw_size);

#endif
