#pragma once
#include <psp2/types.h>
#include <stdarg.h>
void *sceClibMemset(void *, int, SceSize); void *sceClibMemcpy(void *, const void *, SceSize);
int sceClibVsnprintf(char *, SceSize, const char *, va_list); int sceClibSnprintf(char *, SceSize, const char *, ...);
int sceClibStrcmp(const char *, const char *);
SceSize sceClibStrnlen(const char *, SceSize); int sceClibStrncmp(const char *, const char *, SceSize);
char *sceClibStrncpy(char *, const char *, SceSize);
