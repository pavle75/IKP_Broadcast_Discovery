#include "Logger.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

namespace 
{ 
    bool g_quiet = false;
}

void SetQuietMode(bool quiet)
{
    g_quiet = quiet; 
}

static void WriteLog(const char* level, const char* format, va_list args) 
{
    if (!format || (g_quiet && strcmp(level, "INFO") == 0))
        return;
    printf("[%s] ", level);
    vprintf(format, args);
    printf("\n");
}

void LogInfo(const char* fmt, ...) 
{ 
    va_list args; va_start(args, fmt);
    WriteLog("INFO", fmt, args);
    va_end(args);
}

void LogWarn(const char* fmt, ...) 
{ 
    va_list args;
    va_start(args, fmt);
    WriteLog("WARN", fmt, args);
    va_end(args); 
}

void LogError(const char* fmt, ...)
{ 
    va_list args; 
    va_start(args, fmt);
    WriteLog("ERROR", fmt, args);
    va_end(args); 
}
