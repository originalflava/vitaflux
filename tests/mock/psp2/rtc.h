#pragma once
#include <psp2/types.h>
typedef struct { unsigned short year, month, day, hour, minute, second; unsigned int microsecond; } SceDateTime;
int sceRtcGetCurrentClockLocalTime(SceDateTime *time);
