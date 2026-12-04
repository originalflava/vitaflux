#pragma once
#include <psp2/types.h>
#define SCE_O_RDONLY 1
#define SCE_O_WRONLY 2
#define SCE_O_CREAT 0x200
#define SCE_O_TRUNC 0x400
#define SCE_O_APPEND 0x100
SceUID sceIoOpen(const char *, int, SceMode); int sceIoClose(SceUID); int sceIoRead(SceUID, void *, SceSize);
int sceIoWrite(SceUID, const void *, SceSize); int sceIoRemove(const char *);
#define SCE_SEEK_SET 0
#define SCE_SEEK_CUR 1
#define SCE_SEEK_END 2
int sceIoRename(const char *, const char *); SceOff sceIoLseek(SceUID, SceOff, int);
