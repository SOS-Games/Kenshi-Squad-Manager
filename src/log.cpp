#include "log.h"

#include <Debug.h>

#include <stdarg.h>
#include <stdio.h>

namespace ksm
{
namespace
{

bool g_debugLogging = false;

void WriteLine(void (*sink)(const char*), const char* level, const char* message)
{
    char line[1024];
    if (!sink || !level || !message)
    {
        return;
    }
#if defined(_MSC_VER) && _MSC_VER < 1900
    _snprintf(line, sizeof(line) - 1, "Kenshi-Squad-Manager %s: %s", level, message);
#else
    snprintf(line, sizeof(line), "Kenshi-Squad-Manager %s: %s", level, message);
#endif
    line[sizeof(line) - 1] = 0;
    sink(line);
}

}

void SetDebugLogging(bool enabled)
{
    g_debugLogging = enabled;
}

bool DebugLoggingEnabled()
{
    return g_debugLogging;
}

void Logf(LogLevel level, const char* fmt, ...)
{
    if (!fmt)
    {
        return;
    }
    if (level == LOG_DEBUG && !g_debugLogging)
    {
        return;
    }

    char message[768];
    va_list args;
    va_start(args, fmt);
#if defined(_MSC_VER) && _MSC_VER < 1900
    _vsnprintf(message, sizeof(message) - 1, fmt, args);
#else
    vsnprintf(message, sizeof(message), fmt, args);
#endif
    message[sizeof(message) - 1] = 0;
    va_end(args);

    if (level == LOG_ERROR || level == LOG_WARN)
    {
        WriteLine(&ErrorLog, level == LOG_ERROR ? "ERROR" : "WARN", message);
    }
    else
    {
        WriteLine(&DebugLog, level == LOG_DEBUG ? "DEBUG" : "INFO", message);
    }
}

}
