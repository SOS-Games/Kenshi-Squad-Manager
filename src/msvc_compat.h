#pragma once

// KenshiLib 0.5.0 headers use the C++11 override specifier. The VS2010
// toolset that matches Kenshi's ABI does not know that keyword. Empty
// macros keep those headers parseable. Newer MSVC leaves the keywords alone.
#if defined(_MSC_VER) && _MSC_VER < 1700
#define override
#define final
#ifndef nullptr
#define nullptr 0
#endif
#endif
