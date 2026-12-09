#include "json_mini.h"

#include <stdlib.h>
#include <string.h>

namespace ksm
{
namespace
{

bool IsWs(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

const char* SkipWs(const char* p, const char* end)
{
    while (p < end && IsWs(*p))
    {
        ++p;
    }
    return p;
}

bool ParseStringBounds(const char* p, const char* end, const char** stringEnd, const char** after)
{
    if (p >= end || *p != '"')
    {
        return false;
    }
    ++p;
    while (p < end)
    {
        if (*p == '\\')
        {
            if (p + 1 >= end)
            {
                return false;
            }
            p += 2;
            continue;
        }
        if (*p == '"')
        {
            *stringEnd = p;
            *after = p + 1;
            return true;
        }
        ++p;
    }
    return false;
}

bool KeyEquals(const char* begin, const char* end, const char* key)
{
    while (begin < end && *key)
    {
        if (*begin != *key)
        {
            return false;
        }
        ++begin;
        ++key;
    }
    return begin == end && *key == 0;
}

bool SkipValue(const char* p, const char* end, const char** after)
{
    p = SkipWs(p, end);
    if (p >= end)
    {
        return false;
    }

    if (*p == '"')
    {
        const char* stringEnd = 0;
        return ParseStringBounds(p, end, &stringEnd, after);
    }

    if (*p == '{' || *p == '[')
    {
        const char open = *p;
        const char close = (open == '{') ? '}' : ']';
        int depth = 0;
        bool inString = false;
        bool escape = false;
        const char* c = p;
        for (; c < end; ++c)
        {
            if (inString)
            {
                if (escape)
                {
                    escape = false;
                    continue;
                }
                if (*c == '\\')
                {
                    escape = true;
                    continue;
                }
                if (*c == '"')
                {
                    inString = false;
                }
                continue;
            }
            if (*c == '"')
            {
                inString = true;
                continue;
            }
            if (*c == open)
            {
                ++depth;
            }
            else if (*c == close)
            {
                --depth;
                if (depth == 0)
                {
                    *after = c + 1;
                    return true;
                }
            }
        }
        return false;
    }

    const char* c = p;
    while (c < end && *c != ',' && *c != '}' && *c != ']' && !IsWs(*c))
    {
        ++c;
    }
    if (c == p)
    {
        return false;
    }
    *after = c;
    return true;
}

}

bool IsJsonObject(const char* begin, const char* end)
{
    if (!begin || !end || begin > end)
    {
        return false;
    }
    const char* p = SkipWs(begin, end);
    const char* after = 0;
    if (!SkipValue(p, end, &after))
    {
        return false;
    }
    if (p >= end || *p != '{')
    {
        return false;
    }
    after = SkipWs(after, end);
    return after == end;
}

bool ParseObject(const char* begin, const char* end)
{
    if (!begin || !end || begin >= end)
    {
        return false;
    }

    const char* p = SkipWs(begin, end);
    if (p >= end || *p != '{')
    {
        return false;
    }
    ++p;

    while (p < end)
    {
        p = SkipWs(p, end);
        if (p >= end)
        {
            return false;
        }
        if (*p == '}')
        {
            return SkipWs(p + 1, end) == end;
        }
        if (*p == ',')
        {
            ++p;
            continue;
        }
        if (*p != '"')
        {
            return false;
        }

        const char* keyEnd = 0;
        const char* afterKey = 0;
        if (!ParseStringBounds(p, end, &keyEnd, &afterKey))
        {
            return false;
        }
        afterKey = SkipWs(afterKey, end);
        if (afterKey >= end || *afterKey != ':')
        {
            return false;
        }

        const char* value = SkipWs(afterKey + 1, end);
        const char* valueAfter = 0;
        if (!SkipValue(value, end, &valueAfter))
        {
            return false;
        }
        p = valueAfter;
    }
    return false;
}

bool FindField(const char* begin, const char* end, const char* key, const char** valueBegin, const char** valueEnd)
{
    if (!begin || !end || !key || !valueBegin || !valueEnd || begin >= end)
    {
        return false;
    }

    const char* p = SkipWs(begin, end);
    if (p >= end || *p != '{')
    {
        return false;
    }
    ++p;

    while (p < end)
    {
        p = SkipWs(p, end);
        if (p >= end)
        {
            return false;
        }
        if (*p == '}')
        {
            return false;
        }
        if (*p == ',')
        {
            ++p;
            continue;
        }
        if (*p != '"')
        {
            return false;
        }

        const char* keyEnd = 0;
        const char* afterKey = 0;
        if (!ParseStringBounds(p, end, &keyEnd, &afterKey))
        {
            return false;
        }
        const char* keyBegin = p + 1;
        afterKey = SkipWs(afterKey, end);
        if (afterKey >= end || *afterKey != ':')
        {
            return false;
        }

        const char* value = SkipWs(afterKey + 1, end);
        const char* valueAfter = 0;
        if (!SkipValue(value, end, &valueAfter))
        {
            return false;
        }

        if (KeyEquals(keyBegin, keyEnd, key))
        {
            *valueBegin = value;
            *valueEnd = valueAfter;
            return true;
        }
        p = valueAfter;
    }
    return false;
}

bool ParseBool(const char* begin, const char* end, bool* out)
{
    if (!begin || !end || !out)
    {
        return false;
    }
    begin = SkipWs(begin, end);
    while (end > begin && IsWs(*(end - 1)))
    {
        --end;
    }
    const size_t length = static_cast<size_t>(end - begin);
    if (length == 4 && memcmp(begin, "true", 4) == 0)
    {
        *out = true;
        return true;
    }
    if (length == 5 && memcmp(begin, "false", 5) == 0)
    {
        *out = false;
        return true;
    }
    return false;
}

bool ParseNumber(const char* begin, const char* end, double* out)
{
    if (!begin || !end || !out || begin >= end)
    {
        return false;
    }
    begin = SkipWs(begin, end);
    while (end > begin && IsWs(*(end - 1)))
    {
        --end;
    }
    if (begin >= end)
    {
        return false;
    }

    char buffer[64];
    const size_t length = static_cast<size_t>(end - begin);
    if (length == 0 || length >= sizeof(buffer))
    {
        return false;
    }
    memcpy(buffer, begin, length);
    buffer[length] = 0;

    char* consumed = 0;
    const double value = strtod(buffer, &consumed);
    if (!consumed || consumed == buffer || *consumed != 0)
    {
        return false;
    }
    *out = value;
    return true;
}

}
