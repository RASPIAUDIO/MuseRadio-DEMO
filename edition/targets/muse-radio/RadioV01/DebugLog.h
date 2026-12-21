#pragma once

#include <stdarg.h>

int debugPrintf(const char* fmt, ...);
void debugLogInit();
void debugLogService();
#if ENABLE_MUSE_LMS
void museUsbConsole(bool enable);
#endif

