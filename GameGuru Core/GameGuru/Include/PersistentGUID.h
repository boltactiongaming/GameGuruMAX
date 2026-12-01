#pragma once

#include <Windows.h>
#include <objbase.h>
#include <string>
#include <cstdio>

#pragma comment(lib, "Ole32.lib")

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