/* nl_cfgio.c - see nl_cfgio.h */
#include <psp2/io/fcntl.h>
#include <psp2/kernel/clib.h>
#include "nl_cfgio.h"

static void copy_text(char *dst, int size, const char *src) {
    if (!dst || size <= 0) return;
    int i = 0;
    for (; i < size - 1 && src[i]; i++) dst[i] = src[i];
    dst[i] = 0;
}

/* Static, not on the caller's stack (UI callbacks run on threads we don't own).
 * Not reentrant: callers serialise (the Quick Menu plugin holds its mutex). */
static char s_in[NL_CFG_MAX], s_out[NL_CFG_MAX];

void nl_cfg_load(nl_config *c, char *raw, int raw_size) {
    char *buf = s_in;
    buf[0] = 0;
    nl_config_default(c);
    SceUID fd = sceIoOpen(NL_CFG_PATH, SCE_O_RDONLY, 0);
    if (fd < 0) fd = sceIoOpen(NL_CFG_LEGACY_PATH, SCE_O_RDONLY, 0);
    if (fd >= 0) {
        int n = sceIoRead(fd, buf, NL_CFG_MAX - 1);
        sceIoClose(fd);
        buf[n > 0 ? n : 0] = 0;
        c->rev = 0; /* a file without rev= predates revisions */
        nl_config_parse(c, buf);
        nl_config_migrate(c);
    }
    copy_text(raw, raw_size, buf);
}

int nl_cfg_save(const nl_config *c, char *raw, int raw_size) {
    char *buf = s_out;
    int n = nl_config_format(c, buf, NL_CFG_MAX);
    if (n <= 0) return -1;
    SceUID fd = sceIoOpen(NL_CFG_PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0) return fd;
    int w = sceIoWrite(fd, buf, (SceSize)n);
    sceIoClose(fd);
    copy_text(raw, raw_size, buf);
    return w == n ? 0 : -1;
}

int nl_cfg_update(const char *key, int value, nl_config *out, char *raw, int raw_size) {
    nl_config c;
    nl_cfg_load(&c, 0, 0);
    if (nl_config_set(&c, key, value) < 0) return -1;
    int r = nl_cfg_save(&c, raw, raw_size);
    if (r >= 0 && out) *out = c;
    return r;
}
