#include "stdafx.h"
#include "PersistentItemRegistry.h"
#include <cmath>

// Authoritative native item registry.
PersistentItemRegistry g_persistentItemRegistry;

bool PersistentItemRegistry::Validate(
    const PersistentItemInstance& item)
{
    if (IsPersistentGUIDEmpty(item.instanceGUID))
        return false;

    if (IsPersistentGUIDEmpty(item.definitionGUID))
        return false;

    const ItemLocation& location = item.location;

    switch (location.type)
    {
    case ItemLocationType::World:

        return item.quantity > 0 &&
            !IsPersistentGUIDEmpty(location.levelGUID) &&
            IsPersistentGUIDEmpty(location.containerGUID) &&
            location.slot == -1 &&
            std::isfinite(location.x) &&
            std::isfinite(location.y) &&
            std::isfinite(location.z) &&
            std::isfinite(location.rx) &&
            std::isfinite(location.ry) &&
            std::isfinite(location.rz);

    case ItemLocationType::Container:

        return item.quantity > 0 &&
            !IsPersistentGUIDEmpty(location.containerGUID) &&
            IsPersistentGUIDEmpty(location.levelGUID) &&
            location.slot >= 0;

    case ItemLocationType::Destroyed:

        return item.quantity == 0 &&
            IsPersistentGUIDEmpty(location.levelGUID) &&
            IsPersistentGUIDEmpty(location.containerGUID) &&
            location.slot == -1;

    default:

        return false;
    }
}

bool PersistentItemRegistry::Register(
    const PersistentItemInstance& item)
{
    if (!Validate(item))
        return false;

    return m_items.emplace(
        item.instanceGUID, item).second;
}

const PersistentItemInstance* PersistentItemRegistry::Find(
    const GUID& instanceGUID) const
{
    auto it = m_items.find(instanceGUID);

    if (it == m_items.end())
        return nullptr;

    return &it->second;
}

bool PersistentItemRegistry::Contains(
    const GUID& instanceGUID) const
{
    return m_items.find(instanceGUID) != m_items.end();
}

std::size_t PersistentItemRegistry::Count() const
{
    return m_items.size();
}

void PersistentItemRegistry::Clear()
{
    m_items.clear();
}

bool RunPersistentItemRegistrySelfTest()
{
    PersistentItemRegistry registry;

    PersistentItemInstance cheese;

    if (!GeneratePersistentGUID(cheese.instanceGUID) ||
        !GeneratePersistentGUID(cheese.definitionGUID) ||
        !GeneratePersistentGUID(cheese.location.levelGUID))
    {
        return false;
    }

    cheese.quantity = 1;
    cheese.location.x = 100.0f;
    cheese.location.y = 50.0f;
    cheese.location.z = 200.0f;

    // Register the first cheese.
    if (!registry.Register(cheese))
        return false;

    // Duplicate identity must be rejected.
    if (registry.Register(cheese))
        return false;

    // Verify lookup.
    const auto* found = registry.Find(cheese.instanceGUID);

    if (!found ||
        found->quantity != 1 ||
        found->location.x != 100.0f ||
        !IsEqualGUID(found->definitionGUID,
            cheese.definitionGUID))
    {
        return false;
    }

    // Second cheese: same definition, different instance.
    PersistentItemInstance secondCheese = cheese;

    if (!GeneratePersistentGUID(secondCheese.instanceGUID))
        return false;

    if (!registry.Register(secondCheese))
        return false;

    if (registry.Count() != 2)
        return false;

    // Reject invalid identity.
    PersistentItemInstance invalidCheese = cheese;
    invalidCheese.instanceGUID = GUID{};

    if (registry.Register(invalidCheese))
        return false;

    // Unknown GUID lookup.
    if (registry.Contains(GUID{}))
        return false;

    // Register a destroyed item.
    PersistentItemInstance consumedCheese = cheese;

    if (!GeneratePersistentGUID(consumedCheese.instanceGUID))
        return false;

    consumedCheese.quantity = 0;
    consumedCheese.location = ItemLocation{};
    consumedCheese.location.type = ItemLocationType::Destroyed;

    if (!registry.Register(consumedCheese))
        return false;

    // Destroyed identity cannot be registered again.
    PersistentItemInstance resurrectedCheese = cheese;
    resurrectedCheese.instanceGUID = consumedCheese.instanceGUID;

    if (registry.Register(resurrectedCheese))
        return false;

    if (registry.Count() != 3)
        return false;

    // Explicit session reset.
    registry.Clear();

    return registry.Count() == 0 &&
        !registry.Contains(cheese.instanceGUID);
}