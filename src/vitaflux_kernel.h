/* vitaflux_kernel.h - syscalls exported by vitaflux.skprx (library VitaFluxKernel). */
#ifndef VITAFLUX_KERNEL_H
#define VITAFLUX_KERNEL_H

#define VF_API_VERSION 2
#define VF_GAIN_ONE 1000  /* permille: 1000 = channel unchanged */
#define VF_GAIN_FLOOR 300 /* the brightest channel may not go below 30% */

/* Low byte of vitafluxGetStatus() */
enum {
    VF_STATUS_IDLE = 0,        /* nothing requested yet */
    VF_STATUS_ON = 1,          /* tint applied */
    VF_STATUS_OFF = 2,         /* native colours (restored or never changed) */
    VF_STATUS_DEFERRED = 3,    /* screen asleep / not the handheld display: will retry */
    VF_STATUS_UNSUPPORTED = 4, /* matrix registers didn't look native: refused, untouched */
    VF_STATUS_IO_ERROR = 5,    /* could not map the display registers */
};
/* Bits 24..31: backlight table state (vitafluxSetBacklight).
 * Status layout: bits 0-7 VF_STATUS_*, bit 8 tinted, bit 9 pending,
 * bits 16-23 VF_API_VERSION, bits 24-31 VF_BL_*. */
enum {
    VF_BL_IDLE = 0,        /* never requested */
    VF_BL_ON = 1,          /* lowered table in place */
    VF_BL_OFF = 2,         /* Sony's table restored / untouched */
    VF_BL_UNAVAILABLE = 3, /* no SceLcd (OLED model / PS TV) */
    VF_BL_NOT_FOUND = 4,   /* table not found or not unique: nothing written */
    VF_BL_INJECT_FAILED = 5,
};
#define VF_BL_FLOOR 4          /* lowest backlight level ever written (of 255) */
#define VF_BL_MIN_PERMILLE 300 /* scale limit for vitafluxSetBacklight */
#define VF_STATUS_TINTED_FLAG 0x100  /* our gains are on screen */
#define VF_STATUS_PENDING_FLAG 0x200 /* a request is waiting for vblank */

#ifdef __cplusplus
extern "C" {
#endif
/* Queue per-channel gains (permille, 0..1000, max channel >= VF_GAIN_FLOOR).
 * 1000/1000/1000 restores the native matrix. 0 = queued, -1 = invalid. */
int vitafluxSetGains(int r, int g, int b);
/* VF_STATUS_* | flags | (VF_API_VERSION << 16) | (VF_BL_* << 24) */
int vitafluxGetStatus(void);
/* Scale Sony's LCD backlight table (permille, VF_BL_MIN_PERMILLE..1000;
 * 1000 restores Sony's table). Only ever lowers levels. 0 queued, -1 invalid. */
int vitafluxSetBacklight(int permille);
#ifdef __cplusplus
}
#endif
#endif
