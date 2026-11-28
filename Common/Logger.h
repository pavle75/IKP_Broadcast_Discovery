#ifndef COMMON_LOGGER_H
#define COMMON_LOGGER_H

void LogInfo(const char* fmt, ...);
void LogWarn(const char* fmt, ...);
void LogError(const char* fmt, ...);
void SetQuietMode(bool quiet);

#endif
