#pragma once
#include <psp2/types.h>
typedef int (*SceKernelThreadEntry)(SceSize args, void *argp);
SceUID sceKernelCreateThread(const char *, SceKernelThreadEntry, int, SceSize, SceUInt, int, const void *);
int sceKernelStartThread(SceUID, SceSize, const void *); int sceKernelDeleteThread(SceUID);
int sceKernelWaitThreadEnd(SceUID, int *, SceUInt *); int sceKernelDelayThread(SceUInt);
SceUID sceKernelCreateSema(const char *, SceUInt, int, int, void *); int sceKernelDeleteSema(SceUID);
int sceKernelSignalSema(SceUID, int); int sceKernelWaitSema(SceUID, int, SceUInt *);
SceUID sceKernelCreateMutex(const char *, SceUInt, int, void *); int sceKernelDeleteMutex(SceUID);
int sceKernelLockMutex(SceUID, int, SceUInt *); int sceKernelUnlockMutex(SceUID, int);
int sceKernelExitDeleteThread(int status);
