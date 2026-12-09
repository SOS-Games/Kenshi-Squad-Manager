#pragma once

namespace ksm
{

enum LogLevel
{
    LOG_INFO,
    LOG_WARN,
    LOG_ERROR,
    LOG_DEBUG
};

void SetDebugLogging(bool enabled);
bool DebugLoggingEnabled();
void Logf(LogLevel level, const char* fmt, ...);

}
