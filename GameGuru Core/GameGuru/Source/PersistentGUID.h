#pragma once

#include <Windows.h>
#include <objbase.h>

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