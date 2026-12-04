/* Host simulation of src/kernel.c against a fake IFTU register block.
 * Run: VITA_HEADERS=/path/to/vita-headers/include tests/run_tests.sh */
int printf(const char *, ...);

#include <stdint.h>
#include <psp2kern/kernel/sysmem.h>
#include <psp2kern/kernel/threadmgr.h>
static uint32_t fake[0x3000 / 4];
static int mcmp(const uint32_t *a, const uint32_t *b) { for (unsigned i = 0; i < 0x3000 / 4; i++) if (a[i] != b[i]) return 1; return 0; }
static void mcpy(uint32_t *a, const uint32_t *b) { for (unsigned i = 0; i < 0x3000 / 4; i++) a[i] = b[i]; }
static int head = 0, vcount = 0;
int ksceDisplayGetPrimaryHead(void) { return head; }
int ksceDisplayGetVcountInternal(int d) { (void)d; return vcount++; }
SceUID ksceKernelAllocMemBlock(const char *n, SceKernelMemBlockType t, SceSize s, SceKernelAllocMemBlockKernelOpt *o) { (void)n; (void)t; (void)s; return o && o->paddr == 0xE5020000u ? 7 : -1; }
int ksceKernelGetMemBlockBase(SceUID u, void **b) { (void)u; *b = fake; return 0; }
int ksceKernelFreeMemBlock(SceUID u) { (void)u; return 0; }
int ksceKernelDelayThread(SceUInt us) { (void)us; return 0; }
SceUID ksceKernelCreateSema(const char *n, SceUInt a, int i, int m, SceKernelSemaOptParam *o) { (void)n;(void)a;(void)i;(void)m;(void)o; return 3; }
int ksceKernelSignalSema(SceUID s, int n) { (void)s; (void)n; return 0; }
int ksceKernelWaitSema(SceUID s, int n, SceUInt *t) { (void)s; (void)n; (void)t; return 0; }
int ksceKernelDeleteSema(SceUID s) { (void)s; return 0; }
SceUID ksceKernelCreateThread(const char *n, SceKernelThreadEntry e, int p, SceSize s, SceUInt a, int c, const SceKernelThreadOptParam *o) { (void)n;(void)e;(void)p;(void)s;(void)a;(void)c;(void)o; return 9; }
int ksceKernelStartThread(SceUID t, SceSize a, void *p) { (void)t;(void)a;(void)p; return 0; }
int ksceKernelDeleteThread(SceUID t) { (void)t; return 0; }
static int thread_end_rc = 0;
int ksceKernelWaitThreadEnd(SceUID t, int *s, SceUInt *to) { (void)t;(void)s;(void)to; return thread_end_rc; }
/* ---- fake SceLcd for the backlight tests ---- */
#include <taihen.h>
static uint8_t lcd_text[0x2000];          /* fake SceLcd text segment */
static size_t lcd_mapped = sizeof lcd_text;
static int lcd_present = 1, lcd_sets, lcd_cur = 0x8000;
static uint8_t lcd_saved[64]; static uint32_t lcd_inj_off; static size_t lcd_inj_len; static int lcd_injected;
static SceUInt32 f_lcd_get(void) { return (SceUInt32)lcd_cur; }
static int f_lcd_set(SceUInt32 v) { lcd_cur = (int)v; lcd_sets++; return 0; }
int taiGetModuleInfoForKernel(SceUID pid, const char *m, tai_module_info_t *i) { (void)pid; (void)m; if (!lcd_present) return -1; i->modid = 0x77; return 0; }
int module_get_export_func(SceUID pid, const char *m, uint32_t l, uint32_t n, uintptr_t *f) {
    (void)pid; (void)m; (void)l; if (!lcd_present) return -1;
    *f = n == 0x3A6D6AC3 ? (uintptr_t)f_lcd_get : (uintptr_t)f_lcd_set; return 0; }
int module_get_offset(SceUID pid, SceUID modid, int seg, size_t off, uintptr_t *a) { (void)pid; (void)modid; (void)seg; *a = (uintptr_t)lcd_text + off; return 0; }
SceUID ksceKernelFindMemBlockByAddr(const void *a, SceSize s) { (void)s;
    uintptr_t x = (uintptr_t)a, b = (uintptr_t)lcd_text; return (x >= b && x < b + lcd_mapped) ? 5 : -1; }
static int inject_fail;
SceUID taiInjectDataForKernel(SceUID pid, SceUID modid, int seg, uint32_t off, const void *d, size_t n) {
    (void)pid; (void)modid; (void)seg; if (lcd_injected || inject_fail) return -1;
    for (size_t i = 0; i < n; i++) { lcd_saved[i] = lcd_text[off + i]; lcd_text[off + i] = ((const uint8_t *)d)[i]; }
    lcd_inj_off = off; lcd_inj_len = n; lcd_injected = 1; return 0x1234; }
int taiInjectReleaseForKernel(SceUID u) { (void)u; for (size_t i = 0; i < lcd_inj_len; i++) lcd_text[lcd_inj_off + i] = lcd_saved[i]; lcd_injected = 0; return 0; }
static const uint8_t sony_table[17] = {31, 37, 43, 50, 58, 67, 77, 88, 100, 114, 129, 147, 166, 182, 203, 227, 255};
#include "kernel.c"
static void run_bl(void) { backlight_step(); } /* one backlight request, as the worker does it */
static void lcd_reset(void) {
    for (unsigned i = 0; i < sizeof lcd_text; i++) lcd_text[i] = (uint8_t)(i * 37u + 11u);
    g_lcd_state = 0; g_bl_inject = -1; lcd_injected = 0; g_bl_status = VF_BL_IDLE; g_bl_req = 1000; lcd_mapped = sizeof lcd_text; }

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
static void native(unsigned p, uint32_t r, uint32_t g, uint32_t b) {
    uint32_t *m = fake + PLANE_MATRIX(p); for (int z = 0; z < 9; z++) m[z] = 0; m[0] = r; m[4] = g; m[8] = b;
    fake[PLANE_CSC_ACTIVE(p)] = 1; }
/* drive the worker's colour step until done or it asks to wait */
static void run_once(void) {
    for (int guard = 0; guard < 5; guard++)
        if (gains_step() != STEP_AGAIN) return;
}
int main(void) {
    CHECK(module_start(0, 0) == 0);
    fake[IFTU_GLOBAL_ENABLE] = 1; native(0, 512, 512, 512); native(1, 480, 500, 520);
    fake[PLANE_MATRIX(0) - 2] = 11; fake[PLANE_MATRIX(0) + 9] = 1023;   /* offsets/clamps: must never change */
    uint32_t snap[0x3000 / 4]; mcpy(snap, fake);
    /* identity before anything: no writes at all */
    CHECK(vitafluxSetGains(1000, 1000, 1000) == 0); run_once();
    CHECK(mcmp(snap, fake) == 0 && (vitafluxGetStatus() & 0xFF) == VF_STATUS_OFF);
    /* invalid input rejected */
    CHECK(vitafluxSetGains(1001, 0, 0) == -1 && vitafluxSetGains(-1, 500, 500) == -1 && vitafluxSetGains(200, 200, 200) == -1);
    /* tint */
    CHECK(vitafluxSetGains(1000, 793, 527) == 0); run_once();
    CHECK(fake[PLANE_MATRIX(0)] == 512 && fake[PLANE_MATRIX(0) + 4] == 406 && fake[PLANE_MATRIX(0) + 8] == 269);
    CHECK(fake[PLANE_MATRIX(1)] == 480 && fake[PLANE_MATRIX(1) + 4] == 396 && fake[PLANE_MATRIX(1) + 8] == 274);
    CHECK((vitafluxGetStatus() & 0x1FF) == (VF_STATUS_ON | VF_STATUS_TINTED_FLAG) && ((vitafluxGetStatus() >> 16) & 0xFF) == 2);
    for (unsigned i = 0; i < 0x3000 / 4; i++) {           /* only the 6 diagonal registers changed */
        int diag = 0; for (unsigned p = 0; p < 2; p++) for (int c = 0; c < 3; c++) if (i == PLANE_MATRIX(p) + c * 4) diag = 1;
        if (!diag) CHECK(fake[i] == snap[i]); }
    /* stronger tint uses the ORIGINAL baseline, not the tinted values */
    CHECK(vitafluxSetGains(750, 594, 395) == 0); run_once();
    CHECK(fake[PLANE_MATRIX(0)] == 384 && fake[PLANE_MATRIX(0) + 4] == 304 && fake[PLANE_MATRIX(0) + 8] == 202);
    /* system rewrites plane 0 (e.g. resume): re-send adopts the new native value */
    fake[PLANE_MATRIX(0) + 4] = 520;
    CHECK(vitafluxSetGains(750, 594, 395) == 0); run_once();
    CHECK(fake[PLANE_MATRIX(0) + 4] == 308 && fake[PLANE_MATRIX(1) + 4] == 297);
    /* off: exact restore */
    CHECK(vitafluxSetGains(1000, 1000, 1000) == 0); run_once();
    CHECK(fake[PLANE_MATRIX(1)] == 480 && fake[PLANE_MATRIX(1) + 4] == 500 && fake[PLANE_MATRIX(1) + 8] == 520);
    CHECK(fake[PLANE_MATRIX(0)] == 512 && fake[PLANE_MATRIX(0) + 4] == 520 && fake[PLANE_MATRIX(0) + 8] == 512);
    CHECK((vitafluxGetStatus() & 0x1FF) == VF_STATUS_OFF);
    /* unexpected matrix: refused, nothing written */
    native(0, 512, 512, 512); fake[PLANE_MATRIX(0) + 1] = 5; native(1, 900, 512, 512);
    mcpy(snap, fake);
    CHECK(vitafluxSetGains(1000, 800, 500) == 0); run_once();
    CHECK(mcmp(snap, fake) == 0 && (vitafluxGetStatus() & 0xFF) == VF_STATUS_UNSUPPORTED);
    /* plane inactive: skipped; HDMI / asleep: deferred, nothing written */
    native(0, 512, 512, 512); fake[PLANE_CSC_ACTIVE(1)] = 0;
    head = 1; mcpy(snap, fake);
    CHECK(vitafluxSetGains(1000, 800, 500) == 0); run_once();
    CHECK(mcmp(snap, fake) == 0 && (vitafluxGetStatus() & 0x2FF) == (VF_STATUS_DEFERRED | VF_STATUS_PENDING_FLAG));
    head = 0; run_once();
    CHECK(fake[PLANE_MATRIX(0) + 4] == 409 && fake[PLANE_MATRIX(0) + 8] == 256);
    /* turning off while a tinted plane is inactive: not done until it is restored */
    CHECK(vitafluxSetGains(1000, 1000, 1000) == 0); run_once();          /* clean slate */
    native(0, 512, 512, 512); native(1, 480, 500, 520);
    CHECK(vitafluxSetGains(1000, 800, 500) == 0); run_once();
    CHECK(g_owned[0] && g_owned[1]);
    fake[PLANE_CSC_ACTIVE(1)] = 0;
    CHECK(vitafluxSetGains(1000, 1000, 1000) == 0); run_once();
    CHECK(fake[PLANE_MATRIX(0) + 4] == 512 && fake[PLANE_MATRIX(1) + 4] == 400);   /* plane 1 still tinted */
    CHECK((vitafluxGetStatus() & 0x3FF) == (VF_STATUS_OFF | VF_STATUS_TINTED_FLAG | VF_STATUS_PENDING_FLAG));
    run_once(); CHECK(g_done_seq != g_req_seq);                          /* keeps retrying */
    fake[PLANE_CSC_ACTIVE(1)] = 1; run_once();
    CHECK(fake[PLANE_MATRIX(1)] == 480 && fake[PLANE_MATRIX(1) + 4] == 500 && fake[PLANE_MATRIX(1) + 8] == 520);
    CHECK((vitafluxGetStatus() & 0x3FF) == VF_STATUS_OFF);
    /* ... and a plane the system rewrote meanwhile (off-diagonal set) is let go */
    CHECK(vitafluxSetGains(1000, 800, 500) == 0); run_once();
    fake[PLANE_CSC_ACTIVE(1)] = 0; CHECK(vitafluxSetGains(1000, 1000, 1000) == 0); run_once();
    fake[PLANE_MATRIX(1) + 1] = 7; fake[PLANE_CSC_ACTIVE(1)] = 1; run_once();
    CHECK(g_done_seq == g_req_seq && !g_owned[1] && fake[PLANE_MATRIX(1) + 1] == 7);
    native(1, 480, 500, 520);
    /* ---- backlight table ---- */
    lcd_reset(); for (int i = 0; i < 17; i++) lcd_text[0x1B48 + i] = sony_table[i];
    uint8_t before[sizeof lcd_text]; for (unsigned i = 0; i < sizeof lcd_text; i++) before[i] = lcd_text[i];
    CHECK(vitafluxSetBacklight(299) == -1 && vitafluxSetBacklight(1001) == -1);
    CHECK(vitafluxSetBacklight(500) == 0); lcd_sets = 0; run_bl();
    CHECK(g_lcd_state == 1 && g_lcd_off == 0x1B48 && g_bl_status == VF_BL_ON && lcd_sets == 1 && lcd_cur == 0x8000);
    { int ok = 1, prev = 0; for (int i = 0; i < 17; i++) { int v = lcd_text[0x1B48 + i];
        if (v < VF_BL_FLOOR || v > sony_table[i] || v < prev) ok = 0; prev = v; }
      CHECK(ok && lcd_text[0x1B48] == 15 && lcd_text[0x1B48 + 16] == 127); }
    { int other = 0; for (unsigned i = 0; i < sizeof lcd_text; i++) if ((i < 0x1B48 || i >= 0x1B48 + 17) && lcd_text[i] != before[i]) other = 1;
      CHECK(!other); }                                                   /* nothing else touched */
    CHECK(((unsigned)vitafluxGetStatus() >> 24) == VF_BL_ON && ((vitafluxGetStatus() >> 16) & 0xFF) == 2);
    CHECK(vitafluxSetBacklight(300) == 0); run_bl();                     /* change level: re-inject from Sony's bytes */
    CHECK(lcd_text[0x1B48] == 9 && lcd_text[0x1B48 + 16] == 76 && g_bl_status == VF_BL_ON);
    CHECK(vitafluxSetBacklight(1000) == 0); run_bl();                    /* restore */
    { int same = 1; for (unsigned i = 0; i < sizeof lcd_text; i++) if (lcd_text[i] != before[i]) same = 0; CHECK(same && g_bl_status == VF_BL_OFF); }
    lcd_cur = 0; lcd_sets = 0; CHECK(vitafluxSetBacklight(400) == 0); run_bl();   /* screen off: table set, no brightness write */
    CHECK(lcd_sets == 0 && g_bl_status == VF_BL_ON); vitafluxSetBacklight(1000); run_bl(); lcd_cur = 0x8000;
    /* refuses: no table, two tables, table split over an unmapped page, no SceLcd */
    lcd_reset(); for (unsigned i = 0; i < sizeof lcd_text; i++) before[i] = lcd_text[i];
    vitafluxSetBacklight(500); run_bl();
    { int same = 1; for (unsigned i = 0; i < sizeof lcd_text; i++) if (lcd_text[i] != before[i]) same = 0; CHECK(same && g_bl_status == VF_BL_NOT_FOUND); }
    lcd_reset(); for (int i = 0; i < 17; i++) { lcd_text[0x400 + i] = sony_table[i]; lcd_text[0x1B48 + i] = sony_table[i]; }
    vitafluxSetBacklight(500); run_bl(); CHECK(g_bl_status == VF_BL_NOT_FOUND && lcd_text[0x1B48] == 31 && lcd_text[0x400] == 31);
    lcd_reset(); for (int i = 0; i < 17; i++) lcd_text[0xFF8 + i] = sony_table[i];   /* crosses into page 2 */
    vitafluxSetBacklight(500); run_bl(); CHECK(g_bl_status == VF_BL_ON && g_lcd_off == 0xFF8); vitafluxSetBacklight(1000); run_bl();
    lcd_reset(); for (int i = 0; i < 17; i++) lcd_text[0xFF8 + i] = sony_table[i]; lcd_mapped = 0x1000;  /* page 2 unmapped */
    vitafluxSetBacklight(500); run_bl(); CHECK(g_bl_status == VF_BL_NOT_FOUND);
    lcd_reset(); lcd_present = 0; vitafluxSetBacklight(500); run_bl(); CHECK(g_bl_status == VF_BL_UNAVAILABLE); lcd_present = 1;
    /* failed injection: Sony's table back and re-read */
    lcd_reset(); for (int i = 0; i < 17; i++) lcd_text[0x1B48 + i] = sony_table[i];
    vitafluxSetBacklight(600); run_bl(); CHECK(g_bl_status == VF_BL_ON);
    inject_fail = 1; lcd_sets = 0; vitafluxSetBacklight(400); run_bl();
    CHECK(g_bl_status == VF_BL_INJECT_FAILED && g_bl_inject == -1 && lcd_sets == 1);
    CHECK(lcd_text[0x1B48] == 31 && lcd_text[0x1B48 + 16] == 255);       /* Sony's bytes */
    inject_fail = 0; vitafluxSetBacklight(1000); run_bl();
    /* unload restores the table too */
    lcd_reset(); for (int i = 0; i < 17; i++) lcd_text[0x1B48 + i] = sony_table[i]; vitafluxSetBacklight(400); run_bl();
    CHECK(lcd_text[0x1B48] != 31);

    /* unload while the worker won't stop: refuse, keep everything */
    CHECK(vitafluxSetGains(1000, 800, 500) == 0); run_once();
    thread_end_rc = -1; CHECK(module_stop(0, 0) == SCE_KERNEL_STOP_FAIL); thread_end_rc = 0;
    CHECK(g_regs && g_sema >= 0 && fake[PLANE_MATRIX(0) + 4] == 409);
    /* unload restores what is still ours, leaves what the system rewrote */
    fake[PLANE_MATRIX(1) + 4] = 333;
    CHECK(module_stop(0, 0) == SCE_KERNEL_STOP_SUCCESS);
    CHECK(fake[PLANE_MATRIX(0) + 4] == 512 && fake[PLANE_MATRIX(0) + 8] == 512);
    CHECK(fake[PLANE_MATRIX(1) + 4] == 333);
    CHECK(lcd_text[0x1B48] == 31 && lcd_text[0x1B48 + 16] == 255);
    printf("%d checks, %d failed\n", checks, fails); return fails != 0; }
