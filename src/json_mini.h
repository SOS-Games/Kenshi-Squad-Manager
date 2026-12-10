#pragma once

// Tiny JSON object reader for mod-config.json.
// Objects, arrays, strings, numbers, and bools are skipped or returned as
// raw spans. There is no DOM, so this stays valid C++ for the VS2010 toolset.

#include <string>
#include <vector>

namespace ksm
{

bool IsJsonObject(const char* begin, const char* end);
bool ParseObject(const char* begin, const char* end);
bool FindField(const char* begin, const char* end, const char* key, const char** valueBegin, const char** valueEnd);
bool ParseBool(const char* begin, const char* end, bool* out);
bool ParseNumber(const char* begin, const char* end, double* out);
// Replaces *out with the strings in a JSON array. The span is the array only.
bool ParseStringArray(const char* begin, const char* end, std::vector<std::string>* out);

}
