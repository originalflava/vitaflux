/* nl_cfgio.c - see nl_cfgio.h */
#include <psp2/io/fcntl.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/threadmgr.h>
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
static const char *s_tmp = NL_CFG_TMP_QM;

void nl_cfg_set_tmp(const char *tmp_path) {
    if (tmp_path) s_tmp = tmp_path;
}

/* <0 no file, else bytes read (buf NUL-terminated). */
static int read_file(const char *path, char *buf) {
    buf[0] = 0;
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return -1;
    int n = sceIoRead(fd, buf, NL_CFG_MAX - 1);
    sceIoClose(fd);
    if (n < 0) n = 0;
    buf[n] = 0;
    return n;
}

static void parse(nl_config *c, const char *text) {
    c->rev = 0; /* a file without rev= predates revisions */
    nl_config_parse(c, text);
    nl_config_migrate(c);
}

int nl_cfg_load(nl_config *c, char *raw, int raw_size) {
    char *buf = s_in;
    int result = NL_CFG_NONE;
    nl_config_default(c);
    for (int attempt = 0; attempt < 5; attempt++) {
        if (attempt) sceKernelDelayThread(20000);
        int main_n = read_file(NL_CFG_PATH, buf);
        if (main_n >= 0 && nl_config_text_complete(buf)) {
            result = NL_CFG_LOADED;
            break;
        }
        /* Between a save's remove and rename, the whole file is in a temp file. */
        if (read_file(NL_CFG_TMP_QM, buf) >= 0 && nl_config_text_complete(buf)) {
            result = NL_CFG_LOADED;
            break;
        }
        if (read_file(NL_CFG_TMP_SETTINGS, buf) >= 0 && nl_config_text_complete(buf)) {
            result = NL_CFG_LOADED;
            break;
        }
        if (main_n < 0) {
            /* No config yet: an old build's file, or nothing (defaults). */
            if (read_file(NL_CFG_LEGACY_PATH, buf) >= 0) result = NL_CFG_LOADED;
            else buf[0] = 0;
            break;
        }
        read_file(NL_CFG_PATH, buf);
        result = NL_CFG_PARTIAL; /* cut short (being written?): look again */
    }
    if (buf[0]) parse(c, buf);
    copy_text(raw, raw_size, buf);
    return result;
}

int nl_cfg_save(const nl_config *c, char *raw, int raw_size) {
    char *buf = s_out;
    int n = nl_config_format(c, buf, NL_CFG_MAX);
    if (n <= 0) return -1;
    SceUID fd = sceIoOpen(s_tmp, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0) return fd;
    int w = sceIoWrite(fd, buf, (SceSize)n);
    sceIoClose(fd);
    if (w != n) {
        sceIoRemove(s_tmp); /* never rename a short file into place */
        return -1;
    }
    if (sceIoRename(s_tmp, NL_CFG_PATH) < 0) {
        /* Rename may refuse to replace an existing file: remove it first.
         * Readers fall back to the temp file in between. */
        sceIoRemove(NL_CFG_PATH);
        if (sceIoRename(s_tmp, NL_CFG_PATH) < 0) return -1;
    }
    copy_text(raw, raw_size, buf);
    return 0;
}

int nl_cfg_update(const char *key, int value, const nl_config *base, nl_config *out, char *raw,
                  int raw_size) {
    nl_config c;
    if (nl_cfg_load(&c, 0, 0) == NL_CFG_PARTIAL && base) c = *base;
    if (nl_config_set(&c, key, value) < 0) return -1;
    int r = nl_cfg_save(&c, raw, raw_size);
    if (r >= 0 && out) *out = c;
    return r;
}

void nl_log_rotate(const char *path, const char *old_path, int max_bytes) {
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return;
    SceOff size = sceIoLseek(fd, 0, SCE_SEEK_END);
    sceIoClose(fd);
    if (size <= max_bytes) return;
    sceIoRemove(old_path);
    if (sceIoRename(path, old_path) < 0) sceIoRemove(path);
}
