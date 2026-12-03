/* vitaflux_kernel.h - syscalls exported by vitaflux.skprx (library VitaFluxKernel). */
#ifndef VITAFLUX_KERNEL_H
#define VITAFLUX_KERNEL_H

#define VF_API_VERSION 1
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
#define VF_STATUS_TINTED_FLAG 0x100  /* our gains are on screen */
#define VF_STATUS_PENDING_FLAG 0x200 /* a request is waiting for vblank */

#ifdef __cplusplus
extern "C" {
#endif
/* Queue per-channel gains (permille, 0..1000, max channel >= VF_GAIN_FLOOR).
 * 1000/1000/1000 restores the native matrix. 0 = queued, -1 = invalid. */
int vitafluxSetGains(int r, int g, int b);
/* VF_STATUS_* | flags | (VF_API_VERSION << 16) */
int vitafluxGetStatus(void);
#ifdef __cplusplus
}
#endif
#endif
