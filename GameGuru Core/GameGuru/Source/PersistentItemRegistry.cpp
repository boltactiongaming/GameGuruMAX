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

bool PersistentItemRegistry::CommitMutation(
    const PersistentItemInstance& candidate)
{
    auto it = m_items.find(candidate.instanceGUID);

    if (it == m_items.end())
        return false;

    const auto& current = it->second;

    // Destroyed items cannot be resurrected.
    if (current.location.type ==
        ItemLocationType::Destroyed)
    {
        return false;
    }

    // Definition identity cannot change.
    if (!IsEqualGUID(
        current.definitionGUID,
        candidate.definitionGUID))
    {
        return false;
    }

    // Validate before changing the stored record.
    if (!Validate(candidate))
        return false;

    // Commit the transaction.
    it->second = candidate;

    return true;
}

bool PersistentItemRegistry::MoveToContainer(
    const GUID& instanceGUID,
    const GUID& containerGUID,
    int slot)
{
    const auto* current = Find(instanceGUID);

    if (!current)
        return false;

    PersistentItemInstance candidate = *current;

    // Clear the previous location.
    candidate.location = ItemLocation{};

    candidate.location.type =
        ItemLocationType::Container;

    candidate.location.containerGUID = containerGUID;
    candidate.location.slot = slot;

    return CommitMutation(candidate);
}

bool PersistentItemRegistry::MoveToWorld(
    const GUID& instanceGUID,
    const GUID& levelGUID,
    float x, float y, float z,
    float rx, float ry, float rz)
{
    const auto* current = Find(instanceGUID);

    if (!current)
        return false;

    PersistentItemInstance candidate = *current;

    // Clear the previous location.
    candidate.location = ItemLocation{};

    candidate.location.type =
        ItemLocationType::World;

    candidate.location.levelGUID = levelGUID;

    candidate.location.x = x;
    candidate.location.y = y;
    candidate.location.z = z;

    candidate.location.rx = rx;
    candidate.location.ry = ry;
    candidate.location.rz = rz;

    return CommitMutation(candidate);
}

bool PersistentItemRegistry::SetQuantity(
    const GUID& instanceGUID,
    int quantity)
{
    const auto* current = Find(instanceGUID);

    if (!current || quantity <= 0)
        return false;

    PersistentItemInstance candidate = *current;

    candidate.quantity = quantity;

    return CommitMutation(candidate);
}

bool PersistentItemRegistry::Destroy(
    const GUID& instanceGUID)
{
    const auto* current = Find(instanceGUID);

    if (!current)
        return false;

    PersistentItemInstance candidate = *current;

    candidate.quantity = 0;

    candidate.location = ItemLocation{};

    candidate.location.type =
        ItemLocationType::Destroyed;

    return CommitMutation(candidate);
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


bool RunPersistentItemTransactionSelfTest()
{
    PersistentItemRegistry registry;
    PersistentItemInstance cheese;

    GUID containerGUID = {};
    GUID secondContainerGUID = {};
    GUID secondLevelGUID = {};

    if (!GeneratePersistentGUID(cheese.instanceGUID) ||
        !GeneratePersistentGUID(cheese.definitionGUID) ||
        !GeneratePersistentGUID(cheese.location.levelGUID) ||
        !GeneratePersistentGUID(containerGUID) ||
        !GeneratePersistentGUID(secondContainerGUID) ||
        !GeneratePersistentGUID(secondLevelGUID))
    {
        return false;
    }

    cheese.quantity = 3;
    cheese.location.x = 100.0f;
    cheese.location.y = 50.0f;
    cheese.location.z = 200.0f;

    const GUID id = cheese.instanceGUID;

    if (!registry.Register(cheese))
        return false;

    // TEST 1: Pickup.
    if (!registry.MoveToContainer(id, containerGUID, 4))
        return false;

    const auto* found = registry.Find(id);

    if (!found ||
        found->location.type != ItemLocationType::Container ||
        !IsEqualGUID(found->location.containerGUID, containerGUID) ||
        !IsPersistentGUIDEmpty(found->location.levelGUID) ||
        found->location.slot != 4 ||
        found->quantity != 3)
    {
        return false;
    }

    // TEST 2: Reject invalid container.
    if (registry.MoveToContainer(id, GUID{}, 5))
        return false;

    // TEST 3: Reject invalid slot.
    if (registry.MoveToContainer(id, containerGUID, -1))
        return false;

    // Verify failed transactions preserved state.
    found = registry.Find(id);

    if (!found ||
        found->location.type != ItemLocationType::Container ||
        found->location.slot != 4 ||
        !IsEqualGUID(found->location.containerGUID, containerGUID))
    {
        return false;
    }

    // TEST 4: Transfer between containers.
    if (!registry.MoveToContainer(id, secondContainerGUID, 2))
        return false;

    found = registry.Find(id);

    if (!found ||
        !IsEqualGUID(found->location.containerGUID,
            secondContainerGUID) ||
        found->location.slot != 2)
    {
        return false;
    }

    // TEST 5: Partial consumption.
    if (!registry.SetQuantity(id, 2))
        return false;

    // TEST 6: Reject invalid quantities.
    if (registry.SetQuantity(id, 0) ||
        registry.SetQuantity(id, -1))
    {
        return false;
    }

    found = registry.Find(id);

    if (!found || found->quantity != 2)
        return false;

    // TEST 7: Drop in a different level.
    if (!registry.MoveToWorld(
        id, secondLevelGUID,
        500.0f, 60.0f, 700.0f,
        0.0f, 180.0f, 0.0f))
    {
        return false;
    }

    found = registry.Find(id);

    if (!found ||
        found->location.type != ItemLocationType::World ||
        !IsEqualGUID(found->location.levelGUID, secondLevelGUID) ||
        !IsPersistentGUIDEmpty(found->location.containerGUID) ||
        found->location.slot != -1 ||
        found->location.x != 500.0f ||
        found->location.y != 60.0f ||
        found->location.z != 700.0f ||
        found->location.ry != 180.0f ||
        found->quantity != 2)
    {
        return false;
    }

    // TEST 8: Reject invalid world destination.
    if (registry.MoveToWorld(
        id, GUID{},
        0.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 0.0f))
    {
        return false;
    }

    found = registry.Find(id);

    if (!found ||
        !IsEqualGUID(found->location.levelGUID, secondLevelGUID) ||
        found->location.x != 500.0f)
    {
        return false;
    }

    // TEST 9: Destroy.
    if (!registry.Destroy(id))
        return false;

    found = registry.Find(id);

    if (!found ||
        found->location.type != ItemLocationType::Destroyed ||
        found->quantity != 0 ||
        !IsPersistentGUIDEmpty(found->location.levelGUID) ||
        !IsPersistentGUIDEmpty(found->location.containerGUID) ||
        found->location.slot != -1)
    {
        return false;
    }

    // TEST 10: Reject resurrection.
    if (registry.MoveToContainer(id, containerGUID, 1) ||
        registry.MoveToWorld(
            id, secondLevelGUID,
            0.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 0.0f) ||
        registry.SetQuantity(id, 1) ||
        registry.Destroy(id) ||
        registry.Register(cheese))
    {
        return false;
    }

    // TEST 11: Reject unknown item.
    if (registry.Destroy(GUID{}) ||
        registry.SetQuantity(GUID{}, 1) ||
        registry.MoveToContainer(GUID{}, containerGUID, 0) ||
        registry.MoveToWorld(
            GUID{}, secondLevelGUID,
            0.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 0.0f))
    {
        return false;
    }

    // TEST 12: Identity and record count preservation.
    found = registry.Find(id);

    if (!found ||
        !IsEqualGUID(found->instanceGUID, cheese.instanceGUID) ||
        !IsEqualGUID(found->definitionGUID, cheese.definitionGUID) ||
        found->location.type != ItemLocationType::Destroyed ||
        found->quantity != 0 ||
        registry.Count() != 1)
    {
        return false;
    }

    return true;
}
