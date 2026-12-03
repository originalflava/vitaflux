/*
 * kernel.c - vitaflux.skprx: the only part of vitaflux that touches the display.
 *
 * It does one thing: scale the three diagonal entries of the display's IFTU
 * colour-conversion matrix (red, green, blue gains) for the handheld screen,
 * and put the original values back when asked.
 *
 * Safety rules:
 *  - module_start touches no hardware: it creates one idle thread, nothing else.
 *  - No hooks, no injections, no brightness or panel-table changes.
 *  - Hardware is touched only after a request from the vitaflux Quick Menu
 *    plugin (which waits ~15 s after SceShell starts), only while the handheld
 *    screen is the active display, only at vblank, and only if the registers
 *    look like the system's own native matrix (diagonal, 0.5..1.5).
 *  - Only matrix registers 0, 4 and 8 are written. Offsets, clamps, enable
 *    bits and every other register are left alone.
 *  - The values found are remembered and restored exactly on "off". If the
 *    system rewrites the matrix (e.g. after resume), its new values become
 *    the baseline.
 *  - No FPU: built with -mgeneral-regs-only (a single VFP instruction in kernel
 *    code at boot crashes the Vita).
 *
 * Register layout (IFTU at 0xE5020000, two planes 0x1000 apart): plane + 0x100
 * is 1 when that plane's colour conversion is active, plane + 0x130 holds two
 * offset registers, a 3x3 row-major matrix (row 0 = red), then four clamp
 * registers. Matrix entries are 12-bit two's complement, 512 = 1.0.
 */
#include <psp2kern/kernel/cpu.h>
#include <psp2kern/kernel/modulemgr.h>
#include <psp2kern/kernel/sysmem.h>
#include <psp2kern/kernel/threadmgr.h>
#include <psp2kern/display.h>
#include <stdint.h>

#include "vitaflux_kernel.h"

#define IFTU_PADDR 0xE5020000u
#define IFTU_MAP_SIZE 0x3000u
#define IFTU_GLOBAL_ENABLE (0x2000u / 4u)
#define PLANE_CSC_ACTIVE(p) (((p) * 0x1000u + 0x100u) / 4u)
#define PLANE_MATRIX(p) (((p) * 0x1000u + 0x130u) / 4u + 2u)
#define CSC_MASK 0xFFFu
#define NATIVE_MIN 256 /* 0.5 */
#define NATIVE_MAX 768 /* 1.5 */

static SceUID g_sema = -1, g_thread = -1, g_block = -1;
static volatile uint32_t *g_regs;
static volatile int g_stop;
static volatile int g_req[3] = {VF_GAIN_ONE, VF_GAIN_ONE, VF_GAIN_ONE};
static volatile unsigned g_req_seq, g_done_seq;
static volatile int g_status = VF_STATUS_IDLE;
static int g_owned[2];
static uint32_t g_base[2][3], g_last[2][3];

static int32_t csc_decode(uint32_t v) {
    int32_t x = (int32_t)(v & CSC_MASK);
    return (x & 0x800) ? x - 4096 : x;
}

static uint32_t csc_encode(int32_t v) {
    if (v < -2048) v = -2048;
    if (v > 2047) v = 2047;
    return (uint32_t)v & CSC_MASK;
}

static int handheld_active(void) { return ksceDisplayGetPrimaryHead() == 0; }

static int map_registers(void) {
    if (g_regs) return 0;
    SceKernelAllocMemBlockKernelOpt opt;
    for (unsigned i = 0; i < sizeof opt; i++) ((char *)&opt)[i] = 0;
    opt.size = sizeof opt;
    opt.attr = SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_PADDR;
    opt.paddr = IFTU_PADDR;
    g_block = ksceKernelAllocMemBlock("VitaFluxIftu", SCE_KERNEL_MEMBLOCK_TYPE_KERNEL_IO_RW, IFTU_MAP_SIZE, &opt);
    if (g_block < 0) return g_block;
    void *base = 0;
    if (ksceKernelGetMemBlockBase(g_block, &base) < 0 || !base) {
        ksceKernelFreeMemBlock(g_block);
        g_block = -1;
        return -1;
    }
    g_regs = (volatile uint32_t *)base;
    return 0;
}

/* Wait for the start of a vblank, but never forever (screen may be asleep). */
static int wait_vblank(void) {
    int before = ksceDisplayGetVcountInternal(0);
    if (before < 0) return -1;
    for (int i = 0; i < 50; i++) {
        ksceKernelDelayThread(1000);
        if (!handheld_active()) return -1;
        int now = ksceDisplayGetVcountInternal(0);
        if (now < 0) return -1;
        if (now != before) return 0;
    }
    return -1;
}

/* 0 = done, -1 = plane not active (skip), -2 = unexpected matrix (refuse). */
static int apply_plane(unsigned p, const int gain[3], int identity) {
    volatile uint32_t *r = g_regs;
    if (!(r[IFTU_GLOBAL_ENABLE] & 1u) || r[PLANE_CSC_ACTIVE(p)] != 1u) return -1;
    if (identity && !g_owned[p]) return 0; /* nothing of ours to undo */

    volatile uint32_t *m = r + PLANE_MATRIX(p);
    uint32_t cur[9];
    for (int i = 0; i < 9; i++) cur[i] = m[i];
    for (int row = 0; row < 3; row++)
        for (int col = 0; col < 3; col++)
            if (row != col && (cur[row * 3 + col] & CSC_MASK) != 0) return -2;
    uint32_t diag[3] = {cur[0], cur[4], cur[8]};

    /* Baseline per channel: everything on first use; afterwards only channels
     * the system rewrote (e.g. after resume). Channels still holding our last
     * value keep their original baseline, so tints never compound. */
    uint32_t base[3];
    for (int ch = 0; ch < 3; ch++) {
        int adopt = !g_owned[p] || diag[ch] != g_last[p][ch];
        base[ch] = adopt ? diag[ch] : g_base[p][ch];
        int32_t d = csc_decode(base[ch]);
        if (adopt && ((base[ch] & ~CSC_MASK) || d < NATIVE_MIN || d > NATIVE_MAX)) return -2;
    }
    for (int ch = 0; ch < 3; ch++) g_base[p][ch] = base[ch];

    uint32_t target[3];
    for (int ch = 0; ch < 3; ch++)
        target[ch] = identity ? g_base[p][ch]
                              : csc_encode(csc_decode(g_base[p][ch]) * gain[ch] / VF_GAIN_ONE);
    for (int ch = 0; ch < 3; ch++)
        if (diag[ch] != target[ch]) m[ch * 4] = target[ch];
#ifndef VF_HOST_TEST
    __asm__ volatile("dsb sy" ::: "memory");
#endif

    g_owned[p] = !identity;
    for (int ch = 0; ch < 3; ch++) g_last[p][ch] = target[ch];
    return 0;
}

static int worker(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    while (!g_stop) {
        if (g_done_seq == g_req_seq) {
            ksceKernelWaitSema(g_sema, 1, NULL);
            continue;
        }
        unsigned seq = g_req_seq;
        int gain[3] = {g_req[0], g_req[1], g_req[2]};
        int identity = gain[0] == VF_GAIN_ONE && gain[1] == VF_GAIN_ONE && gain[2] == VF_GAIN_ONE;

        if (identity && !g_owned[0] && !g_owned[1]) {
            g_status = VF_STATUS_OFF;
            g_done_seq = seq;
            continue;
        }
        if (!handheld_active()) { /* asleep or on HDMI: try again later */
            g_status = VF_STATUS_DEFERRED;
            ksceKernelDelayThread(500000);
            continue;
        }
        if (map_registers() < 0) {
            g_status = VF_STATUS_IO_ERROR;
            g_done_seq = seq;
            continue;
        }
        if (wait_vblank() < 0) {
            g_status = VF_STATUS_DEFERRED;
            ksceKernelDelayThread(500000);
            continue;
        }
        int done = 0, refused = 0;
        for (unsigned p = 0; p < 2; p++) {
            int rc = apply_plane(p, gain, identity);
            if (rc == 0) done++;
            else if (rc == -2) refused++;
        }
        if (done) g_status = identity ? VF_STATUS_OFF : VF_STATUS_ON;
        else g_status = refused ? VF_STATUS_UNSUPPORTED : VF_STATUS_DEFERRED;
        if (done || refused) g_done_seq = seq;
        else ksceKernelDelayThread(500000);
    }
    return 0;
}

/* ---------- syscalls ---------- */

int vitafluxSetGains(int r, int g, int b) {
    int state, ret = -1;
    ENTER_SYSCALL(state);
    int max = r > g ? (r > b ? r : b) : (g > b ? g : b);
    if (r >= 0 && g >= 0 && b >= 0 && r <= VF_GAIN_ONE && g <= VF_GAIN_ONE && b <= VF_GAIN_ONE &&
        max >= VF_GAIN_FLOOR && g_sema >= 0) {
        g_req[0] = r;
        g_req[1] = g;
        g_req[2] = b;
        g_req_seq++; /* also forces a re-check, e.g. after resume */
        ksceKernelSignalSema(g_sema, 1);
        ret = 0;
    }
    EXIT_SYSCALL(state);
    return ret;
}

int vitafluxGetStatus(void) {
    int state;
    ENTER_SYSCALL(state);
    int s = g_status | (g_owned[0] || g_owned[1] ? VF_STATUS_TINTED_FLAG : 0) |
            (g_done_seq != g_req_seq ? VF_STATUS_PENDING_FLAG : 0) | (VF_API_VERSION << 16);
    EXIT_SYSCALL(state);
    return s;
}

/* ---------- module ---------- */

int module_start(SceSize argc, const void *args);
void _start() __attribute__((weak, alias("module_start")));

int module_start(SceSize argc, const void *args) {
    (void)argc;
    (void)args;
    g_sema = ksceKernelCreateSema("VitaFluxReq", 0, 0, 1, NULL);
    if (g_sema < 0) return SCE_KERNEL_START_FAILED;
    g_thread = ksceKernelCreateThread("VitaFluxWorker", worker, 0x3C, 0x2000, 0, 0, NULL);
    if (g_thread < 0 || ksceKernelStartThread(g_thread, 0, NULL) < 0) {
        if (g_thread >= 0) ksceKernelDeleteThread(g_thread);
        ksceKernelDeleteSema(g_sema);
        g_thread = g_sema = -1;
        return SCE_KERNEL_START_FAILED;
    }
    return SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize argc, const void *args) {
    (void)argc;
    (void)args;
    g_stop = 1;
    if (g_sema >= 0) ksceKernelSignalSema(g_sema, 1);
    if (g_thread >= 0) {
        SceUInt timeout = 2000000;
        ksceKernelWaitThreadEnd(g_thread, NULL, &timeout);
        ksceKernelDeleteThread(g_thread);
    }
    /* Best effort: put the native matrix back. */
    if (g_regs)
        for (unsigned p = 0; p < 2; p++)
            if (g_owned[p])
                for (int ch = 0; ch < 3; ch++) g_regs[PLANE_MATRIX(p) + ch * 4] = g_base[p][ch];
    if (g_block >= 0) ksceKernelFreeMemBlock(g_block);
    if (g_sema >= 0) ksceKernelDeleteSema(g_sema);
    return SCE_KERNEL_STOP_SUCCESS;
}
