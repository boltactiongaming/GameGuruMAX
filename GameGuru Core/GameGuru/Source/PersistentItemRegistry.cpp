#include "stdafx.h"
#include "PersistentItemRegistry.h"
#include <cmath>
#include <unordered_set>
#include <limits> // necessary for inv stacks and GUID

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
    if (m_integrityBlocked) return false;
    if (!Validate(item))
        return false;

    return m_items.emplace(
        item.instanceGUID, item).second;
}

bool PersistentItemRegistry::CommitMutation(
    const PersistentItemInstance& candidate)
{
    if (m_integrityBlocked) return false;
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


bool PersistentItemRegistry::MergeStacks(
    const GUID& destinationGUID,
    const GUID& sourceGUID)
{
    if (m_integrityBlocked) return false;
    // Cannot merge an instance into itself.
    if (IsEqualGUID(destinationGUID, sourceGUID))
        return false;

    auto destinationIt = m_items.find(destinationGUID);
    auto sourceIt = m_items.find(sourceGUID);

    if (destinationIt == m_items.end() ||
        sourceIt == m_items.end())
    {
        return false;
    }

    const auto& destination = destinationIt->second;
    const auto& source = sourceIt->second;

    // Both instances must be alive.
    if (destination.location.type ==
        ItemLocationType::Destroyed ||
        source.location.type ==
        ItemLocationType::Destroyed)
    {
        return false;
    }

    // Only identical item definitions can merge.
    if (!IsEqualGUID(
        destination.definitionGUID,
        source.definitionGUID))
    {
        return false;
    }

    if (destination.quantity <= 0 ||
        source.quantity <= 0)
    {
        return false;
    }

    // Prevent integer overflow.
    if (source.quantity >
        (std::numeric_limits<int>::max)() -
        destination.quantity)
    {
        return false;
    }

    // Prepare both candidate records.
    PersistentItemInstance newDestination = destination;
    PersistentItemInstance newSource = source;

    newDestination.quantity += source.quantity;

    // Retire the source identity permanently.
    newSource.quantity = 0;
    newSource.location = ItemLocation{};
    newSource.location.type =
        ItemLocationType::Destroyed;

    // Validate both before modifying either.
    if (!Validate(newDestination) ||
        !Validate(newSource))
    {
        return false;
    }

    // Commit both records.
    destinationIt->second = newDestination;
    sourceIt->second = newSource;

    return true;
}
bool PersistentItemRegistry::TransferQuantity(
    const GUID& sourceGUID,
    const GUID& destinationGUID,
    int quantity)
{
    if (m_integrityBlocked) return false;
    // Reject self-transfers and invalid quantities.
    if (IsEqualGUID(sourceGUID, destinationGUID) ||
        quantity <= 0)
    {
        return false;
    }

    auto sourceIt = m_items.find(sourceGUID);
    auto destinationIt = m_items.find(destinationGUID);

    if (sourceIt == m_items.end() ||
        destinationIt == m_items.end())
    {
        return false;
    }

    const auto& source = sourceIt->second;
    const auto& destination = destinationIt->second;

    // Both logical instances must be alive.
    if (source.location.type ==
        ItemLocationType::Destroyed ||
        destination.location.type ==
        ItemLocationType::Destroyed)
    {
        return false;
    }

    // Only identical item definitions can exchange quantity.
    if (!IsEqualGUID(
        source.definitionGUID,
        destination.definitionGUID))
    {
        return false;
    }

    // The source must retain a positive quantity.
    // Complete transfers must use MergeStacks or MoveToContainer.
    if (source.quantity <= 0 ||
        destination.quantity <= 0 ||
        quantity >= source.quantity)
    {
        return false;
    }

    // Prevent destination quantity overflow.
    if (quantity >
        (std::numeric_limits<int>::max)() -
        destination.quantity)
    {
        return false;
    }

    // Prepare both candidate records.
    PersistentItemInstance newSource = source;
    PersistentItemInstance newDestination = destination;

    newSource.quantity -= quantity;
    newDestination.quantity += quantity;

    // Validate both candidates before modifying either.
    if (!Validate(newSource) ||
        !Validate(newDestination))
    {
        return false;
    }

    // Commit both records.
    // Neither identity nor location changes.
    sourceIt->second = newSource;
    destinationIt->second = newDestination;

    return true;
}

bool PersistentItemRegistry::SplitStack(
    const GUID& sourceGUID,
    const GUID& newInstanceGUID,
    int quantity,
    const ItemLocation& destination)
{
    if (m_integrityBlocked) return false;
    // A split requires a genuinely new identity.
    if (IsPersistentGUIDEmpty(newInstanceGUID) ||
        Contains(newInstanceGUID))
    {
        return false;
    }

    auto sourceIt = m_items.find(sourceGUID);

    if (sourceIt == m_items.end())
        return false;

    const auto& source = sourceIt->second;

    if (source.location.type ==
        ItemLocationType::Destroyed)
    {
        return false;
    }

    // A complete stack transfer is not a split.
    if (quantity <= 0 ||
        quantity >= source.quantity)
    {
        return false;
    }

    if (destination.type ==
        ItemLocationType::Destroyed)
    {
        return false;
    }

    // Prepare the updated source.
    PersistentItemInstance newSource = source;
    newSource.quantity -= quantity;

    // Prepare the new logical instance.
    PersistentItemInstance newItem = source;

    newItem.instanceGUID = newInstanceGUID;
    newItem.quantity = quantity;
    newItem.location = destination;

    // Validate both before committing.
    if (!Validate(newSource) ||
        !Validate(newItem))
    {
        return false;
    }

    // Insert first. If insertion fails, the original
    // source remains completely unchanged.
    if (!m_items.emplace(
        newItem.instanceGUID, newItem).second)
    {
        return false;
    }

    // Insertion may rehash the unordered_map,
    // invalidating the original iterator.
    sourceIt = m_items.find(newSource.instanceGUID);

    sourceIt->second = newSource;

    return true;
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
    m_integrityBlocked = false;
}

// Stable-boundary validation, not an inventory mutation. A temporary duplicate
// slot may exist during a legacy HUD swap; audit only after it is complete.
bool PersistentItemRegistry::AuditIntegrity() const
{
    if (m_integrityBlocked) return false;
    try
    {
        std::unordered_map<GUID, std::unordered_set<int>, PersistentGUIDHash, PersistentGUIDEqual> slots;
        for (const auto& pair : m_items)
        {
            const auto& item = pair.second;
            if (!IsEqualGUID(pair.first, item.instanceGUID) || !Validate(item)) return false;
            if (item.location.type == ItemLocationType::Container &&
                !slots[item.location.containerGUID].insert(item.location.slot).second) return false;
        }
        return true;
    }
    catch (...) { return false; }
}

bool PersistentItemRegistry::RegisterWorldBatch(const std::vector<PersistentItemInstance>& items)
{
    if (m_integrityBlocked) return false;
    std::vector<GUID> inserted;
    try
    {
        inserted.reserve(items.size());
        std::unordered_set<GUID, PersistentGUIDHash, PersistentGUIDEqual> seen;
        for (const auto& item : items)
            if (item.location.type != ItemLocationType::World || !Validate(item) ||
                Contains(item.instanceGUID) || !seen.insert(item.instanceGUID).second) return false;
        for (const auto& item : items)
        {
            if (!Register(item))
            {
                for (const auto& guid : inserted) m_items.erase(guid);
                return false;
            }
            inserted.push_back(item.instanceGUID); // capacity reserved; GUID is a POD
        }
        return true;
    }
    catch (...)
    {
        for (const auto& guid : inserted) m_items.erase(guid);
        return false;
    }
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


bool RunPersistentResourceTransactionSelfTest()
{
    PersistentItemRegistry registry;

    PersistentItemInstance rockA;
    GUID containerGUID = {};

    if (!GeneratePersistentGUID(rockA.instanceGUID) ||
        !GeneratePersistentGUID(rockA.definitionGUID) ||
        !GeneratePersistentGUID(rockA.location.levelGUID) ||
        !GeneratePersistentGUID(containerGUID))
    {
        return false;
    }

    rockA.quantity = 10;

    PersistentItemInstance rockB = rockA;

    if (!GeneratePersistentGUID(rockB.instanceGUID))
        return false;

    rockB.quantity = 5;

    const GUID idA = rockA.instanceGUID;
    const GUID idB = rockB.instanceGUID;

    if (!registry.Register(rockA) ||
        !registry.Register(rockB))
    {
        return false;
    }

    if (!registry.MoveToContainer(idA, containerGUID, 0))
        return false;

    // TEST 1: Reject self-merge.
    if (registry.MergeStacks(idA, idA))
        return false;

    // TEST 2: Reject unknown source/destination.
    if (registry.MergeStacks(idA, GUID{}) ||
        registry.MergeStacks(GUID{}, idB))
    {
        return false;
    }

    // TEST 3: Successful merge.
    if (!registry.MergeStacks(idA, idB))
        return false;

    const auto* a = registry.Find(idA);
    const auto* b = registry.Find(idB);

    if (!a || !b ||
        a->quantity != 15 ||
        a->location.type != ItemLocationType::Container ||
        !IsEqualGUID(a->location.containerGUID, containerGUID) ||
        a->location.slot != 0 ||
        b->quantity != 0 ||
        b->location.type != ItemLocationType::Destroyed ||
        registry.Count() != 2)
    {
        return false;
    }

    // TEST 4: Reject reuse of destroyed source.
    if (registry.MergeStacks(idA, idB) ||
        registry.MergeStacks(idB, idA))
    {
        return false;
    }

    GUID idC = {};

    if (!GeneratePersistentGUID(idC))
        return false;

    ItemLocation worldDestination = rockA.location;
    worldDestination.x = 500.0f;
    worldDestination.y = 50.0f;
    worldDestination.z = 700.0f;

    // TEST 5: Reject invalid split quantities.
    if (registry.SplitStack(idA, idC, 0, worldDestination) ||
        registry.SplitStack(idA, idC, -1, worldDestination) ||
        registry.SplitStack(idA, idC, 15, worldDestination) ||
        registry.SplitStack(idA, idC, 16, worldDestination))
    {
        return false;
    }

    // TEST 6: Reject existing or retired identities.
    if (registry.SplitStack(idA, idA, 1, worldDestination) ||
        registry.SplitStack(idA, idB, 1, worldDestination) ||
        registry.SplitStack(idA, GUID{}, 1, worldDestination))
    {
        return false;
    }

    // TEST 7: Reject invalid destination.
    ItemLocation invalidDestination;

    if (registry.SplitStack(idA, idC, 1, invalidDestination))
        return false;

    // TEST 8: Failed operations preserved state.
    a = registry.Find(idA);

    if (!a || a->quantity != 15 ||
        registry.Count() != 2 ||
        registry.Contains(idC))
    {
        return false;
    }

    // TEST 9: Successful split.
    if (!registry.SplitStack(idA, idC, 4, worldDestination))
        return false;

    a = registry.Find(idA);
    const auto* c = registry.Find(idC);

    if (!a || !c ||
        a->quantity != 11 ||
        c->quantity != 4 ||
        a->location.type != ItemLocationType::Container ||
        c->location.type != ItemLocationType::World ||
        !IsEqualGUID(c->definitionGUID, rockA.definitionGUID) ||
        !IsEqualGUID(c->location.levelGUID,
            worldDestination.levelGUID) ||
        c->location.x != 500.0f ||
        c->location.y != 50.0f ||
        c->location.z != 700.0f ||
        registry.Count() != 3)
    {
        return false;
    }

    // TEST 10: Recollect and merge the split portion.
    if (!registry.MergeStacks(idA, idC))
        return false;

    a = registry.Find(idA);
    c = registry.Find(idC);

    if (!a || !c ||
        a->quantity != 15 ||
        c->quantity != 0 ||
        c->location.type != ItemLocationType::Destroyed)
    {
        return false;
    }

    // TEST 11: Reject splitting destroyed instances.
    GUID idD = {};

    if (!GeneratePersistentGUID(idD))
        return false;

    if (registry.SplitStack(idC, idD, 1, worldDestination))
        return false;

    // TEST 12: Reject different definitions.
    PersistentItemInstance differentResource = rockA;
    differentResource.instanceGUID = idD;

    if (!GeneratePersistentGUID(
        differentResource.definitionGUID))
    {
        return false;
    }

    if (!registry.Register(differentResource))
        return false;

    if (registry.MergeStacks(idA, idD))
        return false;

    // TEST 13: Reject quantity overflow.
    if (!registry.SetQuantity(
        idA, (std::numeric_limits<int>::max)()))
    {
        return false;
    }

    GUID idE = {};

    if (!GeneratePersistentGUID(idE))
        return false;

    PersistentItemInstance overflowRock = rockA;
    overflowRock.instanceGUID = idE;
    overflowRock.quantity = 1;

    if (!registry.Register(overflowRock))
        return false;

    if (registry.MergeStacks(idA, idE))
        return false;

    // TEST 14: Verify final state after rejection.
    a = registry.Find(idA);
    const auto* e = registry.Find(idE);
    const auto* d = registry.Find(idD);

    if (!a || !e || !d ||
        a->quantity != (std::numeric_limits<int>::max)() ||
        e->quantity != 1 ||
        e->location.type != ItemLocationType::World ||
        d->quantity != differentResource.quantity ||
        registry.Count() != 5)
    {
        return false;
    }

    return true;
}
bool RunPersistentQuantityTransferSelfTest()
{
    PersistentItemRegistry registry;

    PersistentItemInstance playerRock;
    GUID playerContainerGUID = {};
    GUID merchantContainerGUID = {};

    if (!GeneratePersistentGUID(playerRock.instanceGUID) ||
        !GeneratePersistentGUID(playerRock.definitionGUID) ||
        !GeneratePersistentGUID(playerContainerGUID) ||
        !GeneratePersistentGUID(merchantContainerGUID))
    {
        return false;
    }

    playerRock.quantity = 5;
    playerRock.location.type = ItemLocationType::Container;
    playerRock.location.containerGUID = playerContainerGUID;
    playerRock.location.slot = 0;

    PersistentItemInstance merchantRock = playerRock;

    if (!GeneratePersistentGUID(merchantRock.instanceGUID))
        return false;

    merchantRock.quantity = 2;
    merchantRock.location.containerGUID = merchantContainerGUID;
    merchantRock.location.slot = 3;

    const GUID playerID = playerRock.instanceGUID;
    const GUID merchantID = merchantRock.instanceGUID;

    if (!registry.Register(playerRock) ||
        !registry.Register(merchantRock))
    {
        return false;
    }

    // TEST 1: Successful sale.
    if (!registry.TransferQuantity(
        playerID, merchantID, 2))
    {
        return false;
    }

    const auto* player = registry.Find(playerID);
    const auto* merchant = registry.Find(merchantID);

    if (!player || !merchant ||
        player->quantity != 3 ||
        merchant->quantity != 4)
    {
        return false;
    }

    // TEST 2: Successful purchase.
    if (!registry.TransferQuantity(
        merchantID, playerID, 1))
    {
        return false;
    }

    player = registry.Find(playerID);
    merchant = registry.Find(merchantID);

    if (!player || !merchant ||
        player->quantity != 4 ||
        merchant->quantity != 3)
    {
        return false;
    }

    // TEST 3: Reject self-transfer.
    if (registry.TransferQuantity(
        playerID, playerID, 1))
    {
        return false;
    }

    // TEST 4: Reject unknown identities.
    if (registry.TransferQuantity(
        GUID{}, merchantID, 1) ||
        registry.TransferQuantity(
            playerID, GUID{}, 1))
    {
        return false;
    }

    // TEST 5: Reject zero and negative quantities.
    if (registry.TransferQuantity(
        playerID, merchantID, 0) ||
        registry.TransferQuantity(
            playerID, merchantID, -1))
    {
        return false;
    }

    // TEST 6: Reject complete or excessive transfers.
    if (registry.TransferQuantity(
        playerID, merchantID, 4) ||
        registry.TransferQuantity(
            playerID, merchantID, 5))
    {
        return false;
    }

    // TEST 7: Verify failed operations preserved state.
    player = registry.Find(playerID);
    merchant = registry.Find(merchantID);

    if (!player || !merchant ||
        player->quantity != 4 ||
        merchant->quantity != 3 ||
        registry.Count() != 2)
    {
        return false;
    }

    // TEST 8: Reject different item definitions.
    PersistentItemInstance differentResource = playerRock;

    if (!GeneratePersistentGUID(
        differentResource.instanceGUID) ||
        !GeneratePersistentGUID(
            differentResource.definitionGUID))
    {
        return false;
    }

    differentResource.location.slot = 1;

    if (!registry.Register(differentResource))
        return false;

    const GUID differentID = differentResource.instanceGUID;

    if (registry.TransferQuantity(
        playerID, differentID, 1) ||
        registry.TransferQuantity(
            differentID, playerID, 1))
    {
        return false;
    }

    // TEST 9: Reject destroyed instances.
    PersistentItemInstance retiredRock = playerRock;

    if (!GeneratePersistentGUID(retiredRock.instanceGUID))
        return false;

    retiredRock.location.slot = 2;

    const GUID retiredID = retiredRock.instanceGUID;

    if (!registry.Register(retiredRock) ||
        !registry.Destroy(retiredID))
    {
        return false;
    }

    if (registry.TransferQuantity(
        retiredID, merchantID, 1) ||
        registry.TransferQuantity(
            playerID, retiredID, 1))
    {
        return false;
    }

    // TEST 10: Transfer down to one remaining unit.
    if (!registry.TransferQuantity(
        playerID, merchantID, 3))
    {
        return false;
    }

    player = registry.Find(playerID);
    merchant = registry.Find(merchantID);

    if (!player || !merchant ||
        player->quantity != 1 ||
        merchant->quantity != 6)
    {
        return false;
    }

    // TEST 11: Reject transfer of the final unit.
    if (registry.TransferQuantity(
        playerID, merchantID, 1))
    {
        return false;
    }

    // TEST 12: Reject destination overflow.
    const int maximumQuantity =
        (std::numeric_limits<int>::max)();

    if (!registry.SetQuantity(playerID, maximumQuantity))
        return false;

    if (registry.TransferQuantity(
        merchantID, playerID, 1))
    {
        return false;
    }

    player = registry.Find(playerID);
    merchant = registry.Find(merchantID);

    if (!player || !merchant ||
        player->quantity != maximumQuantity ||
        merchant->quantity != 6)
    {
        return false;
    }

    // TEST 13: Allow a transfer up to the exact maximum.
    if (!registry.SetQuantity(
        playerID, maximumQuantity - 1) ||
        !registry.TransferQuantity(
            merchantID, playerID, 1))
    {
        return false;
    }

    // TEST 14: Verify identities, ownership and final state.
    player = registry.Find(playerID);
    merchant = registry.Find(merchantID);

    const auto* different = registry.Find(differentID);
    const auto* retired = registry.Find(retiredID);

    if (!player || !merchant || !different || !retired)
        return false;

    if (player->quantity != maximumQuantity ||
        merchant->quantity != 5 ||
        different->quantity != differentResource.quantity ||
        retired->quantity != 0 ||
        retired->location.type != ItemLocationType::Destroyed ||
        registry.Count() != 4)
    {
        return false;
    }

    if (!IsEqualGUID(player->instanceGUID, playerID) ||
        !IsEqualGUID(merchant->instanceGUID, merchantID) ||
        !IsEqualGUID(
            player->definitionGUID,
            playerRock.definitionGUID) ||
        !IsEqualGUID(
            merchant->definitionGUID,
            merchantRock.definitionGUID))
    {
        return false;
    }

    if (player->location.type != ItemLocationType::Container ||
        merchant->location.type != ItemLocationType::Container ||
        !IsEqualGUID(
            player->location.containerGUID,
            playerContainerGUID) ||
        !IsEqualGUID(
            merchant->location.containerGUID,
            merchantContainerGUID) ||
        player->location.slot != 0 ||
        merchant->location.slot != 3 ||
        !IsPersistentGUIDEmpty(player->location.levelGUID) ||
        !IsPersistentGUIDEmpty(merchant->location.levelGUID))
    {
        return false;
    }

    return true;
}

bool PersistentItemRegistry::TransformItems(
    const std::vector<PersistentConsumption>& inputs,
    const PersistentItemInstance& output, bool mergeOutput)
{
    if (m_integrityBlocked) return false;
    if (inputs.empty() || !Validate(output) ||
        output.location.type != ItemLocationType::Container)
        return false;

    // Stage only affected records, not the entire session registry.
    std::vector<PersistentItemInstance> staged;
    staged.reserve(inputs.size());
    for (const auto& input : inputs)
    {
        const auto& expected = input.expected;
        const auto* current = Find(expected.instanceGUID);
        if (!current || input.quantity <= 0 ||
            current->location.type != ItemLocationType::Container ||
            expected.location.type != ItemLocationType::Container ||
            !IsEqualGUID(current->definitionGUID, expected.definitionGUID) ||
            !IsEqualGUID(current->location.containerGUID, expected.location.containerGUID) ||
            current->location.slot != expected.location.slot ||
            current->quantity != expected.quantity ||
            input.quantity > current->quantity ||
            IsEqualGUID(current->instanceGUID, output.instanceGUID))
            return false;
        for (const auto& prior : staged)
            if (IsEqualGUID(prior.instanceGUID, current->instanceGUID))
                return false; // Caller must aggregate duplicate inputs.
        auto candidate = *current;
        candidate.quantity -= input.quantity;
        if (candidate.quantity == 0)
        {
            candidate.location = ItemLocation{};
            candidate.location.type = ItemLocationType::Destroyed;
        }
        if (!Validate(candidate)) return false;
        staged.push_back(candidate);
    }

    PersistentItemInstance produced = output;
    if (mergeOutput)
    {
        const auto* current = Find(output.instanceGUID);
        if (!current || current->location.type != ItemLocationType::Container ||
            !IsEqualGUID(current->definitionGUID, output.definitionGUID) ||
            !IsEqualGUID(current->location.containerGUID, output.location.containerGUID) ||
            current->location.slot != output.location.slot ||
            output.quantity > (std::numeric_limits<int>::max)() - current->quantity)
            return false;
        produced = *current;
        produced.quantity += output.quantity;
        if (!Validate(produced)) return false;
    }
    else if (Contains(output.instanceGUID)) return false;

    // Reject occupied output slots, except ingredients fully consumed here.
    for (const auto& pair : m_items)
    {
        const auto& item = pair.second;
        if (item.location.type != ItemLocationType::Container ||
            !IsEqualGUID(item.location.containerGUID, output.location.containerGUID) ||
            item.location.slot != output.location.slot) continue;
        if (mergeOutput && IsEqualGUID(item.instanceGUID, output.instanceGUID)) continue;
        bool retired = false;
        for (const auto& candidate : staged)
            if (IsEqualGUID(candidate.instanceGUID, item.instanceGUID) &&
                candidate.location.type == ItemLocationType::Destroyed) retired = true;
        if (!retired) return false;
    }

    // All allocations and validation precede mutation. Insertion may rehash.
    if (!mergeOutput && !m_items.emplace(produced.instanceGUID, produced).second)
        return false;
    for (const auto& candidate : staged)
        m_items.find(candidate.instanceGUID)->second = candidate;
    if (mergeOutput)
        m_items.find(produced.instanceGUID)->second = produced;
    return true;
}

bool RunPersistentCraftTransactionSelfTest()
{
    PersistentItemRegistry registry;
    PersistentItemInstance stone, wood, output;
    GUID chest = {}, player = {};
    if (!GeneratePersistentGUID(chest) || !GeneratePersistentGUID(player)) return false;
    for (auto* item : { &stone, &wood, &output })
    {
        if (!GeneratePersistentGUID(item->instanceGUID) ||
            !GeneratePersistentGUID(item->definitionGUID)) return false;
        item->location.type = ItemLocationType::Container;
        item->location.containerGUID = chest;
        item->location.slot = 0;
    }
    stone.quantity = 5;
    wood.location.slot = 1;
    output.location.containerGUID = player;
    if (!registry.Register(stone) || !registry.Register(wood)) return false;
    PersistentConsumption a, b;
    a.expected = stone; a.quantity = 2;
    b.expected = wood; b.quantity = 2;
    // Invalid second ingredient must leave first untouched.
    if (registry.TransformItems({a,b}, output, false) || registry.Count() != 2 ||
        registry.Find(stone.instanceGUID)->quantity != 5) return false;
    b.quantity = 1;
    if (registry.TransformItems({a,a}, output, false)) return false;
    if (!registry.TransformItems({a,b}, output, false)) return false;
    if (registry.Count() != 3 || registry.Find(stone.instanceGUID)->quantity != 3 ||
        registry.Find(wood.instanceGUID)->location.type != ItemLocationType::Destroyed ||
        registry.Find(output.instanceGUID)->quantity != 1) return false;
    // Stale snapshot, existing output identity and destroyed ingredient.
    if (registry.TransformItems({a}, output, true)) return false;
    a.expected = *registry.Find(stone.instanceGUID); a.quantity = 1;
    if (registry.TransformItems({a}, output, false) ||
        registry.TransformItems({a,b}, output, true)) return false;
    auto wrong = output; wrong.location.slot = 1;
    if (registry.TransformItems({a}, wrong, true)) return false;
    wrong = output; wrong.quantity = (std::numeric_limits<int>::max)();
    if (registry.TransformItems({a}, wrong, true)) return false;
    wrong = output;
    if (!GeneratePersistentGUID(wrong.instanceGUID)) return false;
    if (registry.TransformItems({a}, wrong, false)) return false;
    if (registry.Find(stone.instanceGUID)->quantity != 3 || registry.Count() != 3) return false;
    if (!registry.TransformItems({a}, output, true)) return false;
    return registry.Count() == 3 && registry.Find(stone.instanceGUID)->quantity == 2 &&
        registry.Find(output.instanceGUID)->quantity == 2;
}
