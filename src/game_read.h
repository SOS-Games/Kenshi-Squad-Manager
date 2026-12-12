#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Read fields at the offsets KenshiLib prints in its headers.
// Method calls go through KenshiLib. These helpers are only for plain data
// members whose byte offset is documented on the game object itself, so the
// read does not depend on how this compiler lays out std::string or boost.

namespace ksm
{

inline unsigned int ReadU32(const void* base, size_t offset)
{
    unsigned int value = 0;
    if (!base)
    {
        return 0;
    }
    memcpy(&value, static_cast<const char*>(base) + offset, sizeof(value));
    return value;
}

inline int ReadI32(const void* base, size_t offset)
{
    int value = 0;
    if (!base)
    {
        return 0;
    }
    memcpy(&value, static_cast<const char*>(base) + offset, sizeof(value));
    return value;
}

inline void WriteI32(void* base, size_t offset, int value)
{
    if (!base)
    {
        return;
    }
    memcpy(static_cast<char*>(base) + offset, &value, sizeof(value));
}

inline float ReadFloat(const void* base, size_t offset)
{
    float value = 0.0f;
    if (!base)
    {
        return 0.0f;
    }
    memcpy(&value, static_cast<const char*>(base) + offset, sizeof(value));
    return value;
}

inline unsigned char ReadU8(const void* base, size_t offset)
{
    if (!base)
    {
        return 0;
    }
    return *(static_cast<const unsigned char*>(base) + offset);
}

inline void* ReadPtr(const void* base, size_t offset)
{
    void* value = 0;
    if (!base)
    {
        return 0;
    }
    memcpy(&value, static_cast<const char*>(base) + offset, sizeof(value));
    return value;
}

// lektor<T> in KenshiLib v0.5.0 Include/kenshi/util/lektor.h:
// Ogre::STLAllocator base is 8 bytes (virtual destructor), then
// uint32 count, uint32 maxSize, T* stuff. CombatClass field spacing
// (attackersH at 0x1F8, next field at 0x210) confirms the object is 0x18 bytes.
template <typename T>
struct LektorView
{
    T* data;
    unsigned int count;
};

template <typename T>
LektorView<T> ViewLektor(const void* lektorObject)
{
    LektorView<T> view;
    view.data = 0;
    view.count = 0;
    if (!lektorObject)
    {
        return view;
    }

    const unsigned int count = ReadU32(lektorObject, 0x8);
    const unsigned int capacity = ReadU32(lektorObject, 0xC);
    T* data = static_cast<T*>(ReadPtr(lektorObject, 0x10));
    if (!data || count == 0 || count > 512 || capacity < count)
    {
        return view;
    }

    view.data = data;
    view.count = count;
    return view;
}

}
