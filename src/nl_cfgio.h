/* nl_cfgio.h - shared config file I/O for both plugins (Vita only). */
#ifndef NL_CFGIO_H
#define NL_CFGIO_H
#include "nl_core.h"

#define NL_CFG_PATH "ux0:data/vitaflux.cfg"
/* Older builds kept it on ur0:, which the Settings app may not be able to
 * reach. Read once as a fallback; every save goes to NL_CFG_PATH. */
#define NL_CFG_LEGACY_PATH "ur0:data/vitaflux.cfg"
/* Saves write a whole new file here first, then rename it over NL_CFG_PATH,
 * so a reader (or a power cut) never sees a half-written config. One temp
 * file per plugin, so the two can't write into the same one. */
#define NL_CFG_TMP_QM "ux0:data/vitaflux.cfg.qm"
#define NL_CFG_TMP_SETTINGS "ux0:data/vitaflux.cfg.set"
#define NL_CFG_MAX 2048

enum {
    NL_CFG_PARTIAL = -1, /* file there but cut short: *c is a best-effort parse */
    NL_CFG_NONE = 0,     /* no file: *c is the defaults */
    NL_CFG_LOADED = 1,   /* whole file read */
};

/* Which temp file this plugin saves through (default NL_CFG_TMP_QM). */
void nl_cfg_set_tmp(const char *tmp_path);
/* Not reentrant: serialise calls. */
/* Loads defaults + file. Optionally returns the raw text (NUL-terminated).
 * Returns NL_CFG_*. A file caught mid-save is re-read a few times first. */
int nl_cfg_load(nl_config *c, char *raw, int raw_size);
/* Writes c. Optionally returns the text written. 0 ok, <0 error. */
int nl_cfg_save(const nl_config *c, char *raw, int raw_size);
/* Read-modify-write of one key. If the file can't be read whole, starts from
 * *base when given (the caller's current settings) instead of defaults.
 * On success *out holds the new config. */
int nl_cfg_update(const char *key, int value, const nl_config *base, nl_config *out, char *raw,
                  int raw_size);
/* If the log at path is over max_bytes, move it to old_path (replacing it). */
void nl_log_rotate(const char *path, const char *old_path, int max_bytes);

#endif
