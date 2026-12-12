#pragma once

#include <Windows.h>
#include <objbase.h>
#include <string>
#include <cstdio>

#pragma comment(lib, "Ole32.lib")

// Opt-in detailed persistence traces; integrity checks and error reports remain active.
constexpr bool kPersistentVerboseDiagnostics = false;

inline bool IsPersistentGUIDEmpty(const GUID& guid)
{
    return IsEqualGUID(guid, GUID{});
}

inline bool GeneratePersistentGUID(GUID& guid)
{ 
    guid = GUID{};
    return SUCCEEDED(CoCreateGuid(&guid));
}

inline bool EnsurePersistentGUID(GUID& guid)
{
    if (!IsPersistentGUIDEmpty(guid))
        return true;

    return GeneratePersistentGUID(guid);
}

inline std::string PersistentGUIDToString(const GUID& guid)
{
    if (IsPersistentGUIDEmpty(guid))
        return "";

    char buffer[37];

    snprintf(buffer, sizeof(buffer),
        "%08lx-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x",
        (unsigned long)guid.Data1,
        (unsigned int)guid.Data2,
        (unsigned int)guid.Data3,
        (unsigned int)guid.Data4[0],
        (unsigned int)guid.Data4[1],
        (unsigned int)guid.Data4[2],
        (unsigned int)guid.Data4[3],
        (unsigned int)guid.Data4[4],
        (unsigned int)guid.Data4[5],
        (unsigned int)guid.Data4[6],
        (unsigned int)guid.Data4[7]);

    return std::string(buffer);
}
//Malformed string protection
inline bool PersistentGUIDFromString(
    const std::string& value, GUID& guid)
{
    guid = GUID{};

    if (value.size() != 36)
        return false;

    for (size_t i = 0; i < value.size(); ++i)
    {
        char c = value[i];

        if (i == 8 || i == 13 || i == 18 || i == 23)
        {
            if (c != '-')
                return false;
        }
        else
        {
            bool isHex =
                (c >= '0' && c <= '9') ||
                (c >= 'a' && c <= 'f') ||
                (c >= 'A' && c <= 'F');

            if (!isHex)
                return false;
        }
    }

    wchar_t buffer[39] = {};
    buffer[0] = L'{';

    for (size_t i = 0; i < 36; ++i)
        buffer[i + 1] = static_cast<wchar_t>(value[i]);

    buffer[37] = L'}';

    GUID parsed = {};

    if (FAILED(CLSIDFromString(buffer, &parsed)))
        return false;

    if (IsPersistentGUIDEmpty(parsed))
        return false;

    guid = parsed;
    return true;
}

struct PersistentGUIDHash
{
    std::size_t operator()(const GUID& guid) const noexcept
    {
        // FNV-1a hash across the native GUID bytes.
        const auto* bytes =
            reinterpret_cast<const unsigned char*>(&guid);

        std::uint64_t hash = 14695981039346656037ULL;

        for (std::size_t i = 0; i < sizeof(GUID); ++i)
        {
            hash ^= bytes[i];
            hash *= 1099511628211ULL;
        }

        return static_cast<std::size_t>(hash);
    }
};

struct PersistentGUIDEqual
{
    bool operator()(const GUID& lhs,
        const GUID& rhs) const noexcept
    {
        return IsEqualGUID(lhs, rhs);
    }
};