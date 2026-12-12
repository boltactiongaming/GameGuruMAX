#pragma once

#include "PersistentGUID.h"
#include <unordered_map>
#include <vector>

enum class ItemLocationType : std::uint8_t
{
    World = 0,
    Container = 1,
    Destroyed = 2
};

struct ItemLocation
{
    ItemLocationType type = ItemLocationType::World;

    GUID levelGUID = {};
    GUID containerGUID = {};

    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    float rx = 0.0f;
    float ry = 0.0f;
    float rz = 0.0f;

    int slot = -1;
};

struct PersistentItemInstance
{
    GUID instanceGUID = {};
    GUID definitionGUID = {};

    int quantity = 1;

    ItemLocation location;
};

// Expected snapshot prevents committing a stale consumption plan.
struct PersistentConsumption
{
    PersistentItemInstance expected;
    int quantity = 0;
};

class PersistentItemRegistry
{
public:

    bool Register(const PersistentItemInstance& item);

    // Item ownership and location transactions.
    bool MoveToContainer(
        const GUID& instanceGUID,
        const GUID& containerGUID,
        int slot);

    bool MoveToWorld(
        const GUID& instanceGUID,
        const GUID& levelGUID,
        float x, float y, float z,
        float rx, float ry, float rz);

    bool SetQuantity(
        const GUID& instanceGUID,
        int quantity);

    // Stack Transactions
    bool MergeStacks(
        const GUID& destinationGUID,
        const GUID& sourceGUID);
    // Transfer part of a stack into another existing stack.
    // Both logical identities and locations are preserved.
    bool TransferQuantity(
        const GUID& sourceGUID,
        const GUID& destinationGUID,
        int quantity);

    bool SplitStack(
        const GUID& sourceGUID,
        const GUID& newInstanceGUID,
        int quantity,
        const ItemLocation& destination);
    // Registry-only transaction. Output describes a new item or an
    // increment to an existing stack; caller validates gameplay semantics.
    bool TransformItems(const std::vector<PersistentConsumption>& inputs,
        const PersistentItemInstance& output, bool mergeOutput);

    bool Destroy(
        const GUID& instanceGUID);

    const PersistentItemInstance* Find(
        const GUID& instanceGUID) const;

    bool Contains(const GUID& instanceGUID) const;

    std::size_t Count() const;

    // Read-only enumeration at stable game-session boundaries.
    const auto& Records() const noexcept { return m_items; }

    // Integrity latch is session-local; only Clear() starts a clean session.
    void BlockIntegrity() noexcept { m_integrityBlocked = true; }
    bool IsIntegrityBlocked() const noexcept { return m_integrityBlocked; }
    // Call at stable boundaries, never during a multi-step inventory swap.
    bool AuditIntegrity() const;
    // Publish authored world records as one batch or leave registry unchanged.
    bool RegisterWorldBatch(const std::vector<PersistentItemInstance>& items);

    void Clear();

private:
    bool m_integrityBlocked = false;

    static bool Validate(
        const PersistentItemInstance& item);

    std::unordered_map<
        GUID,
        PersistentItemInstance,
        PersistentGUIDHash,
        PersistentGUIDEqual
    > m_items;

    // Validate and commit a replacement item state.
    bool CommitMutation(
        const PersistentItemInstance& candidate);
};

// Native game-session registry.
extern PersistentItemRegistry g_persistentItemRegistry;

bool RunPersistentCraftTransactionSelfTest();
