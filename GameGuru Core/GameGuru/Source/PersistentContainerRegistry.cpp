
#include "stdafx.h"
#include "PersistentContainerRegistry.h"

PersistentContainerRegistry
g_persistentContainerRegistry;

GUID g_persistentPlayerGUID = {};
GUID g_persistentProjectGUID = {};

// Session-wide ownership declarations.
// Independent of runtime container indices.
static std::unordered_map<std::string, ContainerScope>
g_inventoryContainerScopes;

static std::string NormalizeInventoryScopeName(
    const std::string& name)
{
    std::string normalized = name;

    for (char& c : normalized)
    {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }

    return normalized;
}

bool ResolveInventoryContainerScope(
    const std::string& name,
    bool hasExplicitScope,
    ContainerScope requestedScope,
    ContainerScope& resolvedScope)
{
    if (name.empty() ||
        name.find('\0') != std::string::npos)
    {
        return false;
    }

    // Entity ownership requires an owner-aware runtime API.
    // Do not expose it through the legacy name-based API yet.
    if (hasExplicitScope &&
        requestedScope != ContainerScope::Player &&
        requestedScope != ContainerScope::Level &&
        requestedScope != ContainerScope::Project)
    {
        return false;
    }

    const std::string key =
        NormalizeInventoryScopeName(name);

    // Native inventories always belong to the player.
    if (key == "inventory:player" ||
        key == "inventory:hotkeys")
    {
        resolvedScope = ContainerScope::Player;

        return !hasExplicitScope ||
            requestedScope == ContainerScope::Player;
    }

    // Reuse an existing ownership declaration.
    auto existing = g_inventoryContainerScopes.find(key);

    if (existing != g_inventoryContainerScopes.end())
    {
        resolvedScope = existing->second;

        return !hasExplicitScope ||
            requestedScope == resolvedScope;
    }

    // New names default to level ownership unless
    // the developer explicitly requests another scope.
    resolvedScope = hasExplicitScope
        ? requestedScope
        : ContainerScope::Level;

    return true;
}

bool DeclareInventoryContainerScope(
    const std::string& name,
    ContainerScope scope)
{
    ContainerScope resolvedScope;

    if (!ResolveInventoryContainerScope(
        name,
        true,
        scope,
        resolvedScope))
    {
        return false;
    }

    const std::string key =
        NormalizeInventoryScopeName(name);

    auto result = g_inventoryContainerScopes.emplace(
        key,
        resolvedScope);

    return result.second ||
        result.first->second == resolvedScope;
}

bool InitializePersistentContainerOwners()
{
    GUID playerGUID = g_persistentPlayerGUID;
    GUID projectGUID = g_persistentProjectGUID;

    if (!EnsurePersistentGUID(playerGUID))
        return false;

    if (!EnsurePersistentGUID(projectGUID))
        return false;

    g_persistentPlayerGUID = playerGUID;
    g_persistentProjectGUID = projectGUID;

    return true;
}

void ClearPersistentContainerOwners()
{
    g_persistentPlayerGUID = GUID{};
    g_persistentProjectGUID = GUID{};

    // Ownership declarations belong to the game session.
    g_inventoryContainerScopes.clear();
}

std::string PersistentContainerRegistry::NormalizeName(
    const std::string& name)
{
    std::string normalized = name;

    // Case-insensitive ASCII comparison.
    // Preserve all other characters.
    for (char& c : normalized)
    {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }

    return normalized;
}

bool PersistentContainerRegistry::Validate(
    const PersistentContainer& container)
{
    if (IsPersistentGUIDEmpty(container.containerGUID))
        return false;

    if (IsPersistentGUIDEmpty(container.ownerGUID))
        return false;

    if (container.name.empty())
        return false;

    // Reject embedded null characters.
    if (container.name.find('\0') != std::string::npos)
        return false;

    switch (container.scope)
    {
    case ContainerScope::Player:
    case ContainerScope::Level:
    case ContainerScope::Project:
    case ContainerScope::Entity:
        return true;

    default:
        return false;
    }
}

std::string PersistentContainerRegistry::MakeKey(
    ContainerScope scope,
    const GUID& ownerGUID,
    const std::string& name)
{
    return std::to_string(
        static_cast<unsigned int>(scope))
        + ":"
        + PersistentGUIDToString(ownerGUID)
        + ":"
        + NormalizeName(name);
}


bool PersistentContainerRegistry::Register(
    const PersistentContainer& container)
{
    if (!Validate(container))
        return false;

    const std::string key = MakeKey(
        container.scope,
        container.ownerGUID,
        container.name);

    // Reject duplicate persistent identities.
    if (m_containers.find(container.containerGUID)
        != m_containers.end())
    {
        return false;
    }

    // Reject duplicate logical containers.
    if (m_ownerIndex.find(key) != m_ownerIndex.end())
        return false;

    auto primary = m_containers.emplace(
        container.containerGUID,
        container);

    if (!primary.second)
        return false;

    // Keep both indexes consistent if insertion fails.
    try
    {
        auto secondary = m_ownerIndex.emplace(
            key,
            container.containerGUID);

        if (!secondary.second)
        {
            m_containers.erase(primary.first);
            return false;
        }
    }
    catch (...)
    {
        m_containers.erase(primary.first);
        throw;
    }

    return true;
}


bool PersistentContainerRegistry::ResolveOrCreate(
    ContainerScope scope,
    const GUID& ownerGUID,
    const std::string& name,
    GUID& outGUID)
{
    PersistentContainer container;

    container.scope = scope;
    container.ownerGUID = ownerGUID;
    container.name = name;

    outGUID = GUID{};

    if (IsPersistentGUIDEmpty(container.ownerGUID))
        return false;

    if (container.name.empty() ||
        container.name.find('\0') != std::string::npos)
    {
        return false;
    }

    switch (scope)
    {
    case ContainerScope::Player:
    case ContainerScope::Level:
    case ContainerScope::Project:
    case ContainerScope::Entity:
        break;

    default:
        return false;
    }

    // Always attempt to resolve an existing identity first.
    const auto* existing = FindByOwner(
        scope,
        container.ownerGUID,
        container.name);

    if (existing)
    {
        outGUID = existing->containerGUID;
        return true;
    }

    // Only a genuinely new logical container reaches here.
    if (!GeneratePersistentGUID(container.containerGUID))
        return false;

    if (!Register(container))
        return false;

    outGUID = container.containerGUID;

    return true;
}


const PersistentContainer*
PersistentContainerRegistry::Find(
    const GUID& containerGUID) const
{
    auto it = m_containers.find(containerGUID);

    if (it == m_containers.end())
        return nullptr;

    return &it->second;
}

const PersistentContainer*
PersistentContainerRegistry::FindByOwner(
    ContainerScope scope,
    const GUID& ownerGUID,
    const std::string& name) const
{
    const std::string key = MakeKey(
        scope,
        ownerGUID,
        name);

    auto it = m_ownerIndex.find(key);

    if (it == m_ownerIndex.end())
        return nullptr;

    return Find(it->second);
}

bool PersistentContainerRegistry::Contains(
    const GUID& containerGUID) const
{
    return m_containers.find(containerGUID)
        != m_containers.end();
}

std::size_t PersistentContainerRegistry::Count() const
{
    return m_containers.size();
}

void PersistentContainerRegistry::Clear()
{
    m_ownerIndex.clear();
    m_containers.clear();
}


bool RunPersistentContainerRegistrySelfTest()
{
    PersistentContainerRegistry registry;

    GUID playerGUID = {};
    GUID levelA = {};
    GUID levelB = {};
    GUID projectGUID = {};
    GUID entityA = {};
    GUID entityB = {};

    if (!GeneratePersistentGUID(playerGUID) ||
        !GeneratePersistentGUID(levelA) ||
        !GeneratePersistentGUID(levelB) ||
        !GeneratePersistentGUID(projectGUID) ||
        !GeneratePersistentGUID(entityA) ||
        !GeneratePersistentGUID(entityB))
    {
        return false;
    }

    GUID inventory = {};
    GUID resolved = {};
    GUID hotkeys = {};
    GUID chestA = {};
    GUID chestB = {};
    GUID shared = {};
    GUID entityChestA = {};
    GUID entityChestB = {};
    GUID otherScope = {};

    // TEST 1: Create player inventory.
    if (!registry.ResolveOrCreate(
        ContainerScope::Player,
        playerGUID,
        "inventory:player",
        inventory))
    {
        return false;
    }

    if (IsPersistentGUIDEmpty(inventory))
        return false;

    // TEST 2: Repeated resolution preserves identity.
    for (int n = 0; n < 100; n++)
    {
        if (!registry.ResolveOrCreate(
            ContainerScope::Player,
            playerGUID,
            "inventory:player",
            resolved))
        {
            return false;
        }

        if (!IsEqualGUID(inventory, resolved))
            return false;
    }

    if (registry.Count() != 1)
        return false;

    // TEST 3: Case-insensitive name resolution.
    if (!registry.ResolveOrCreate(
        ContainerScope::Player,
        playerGUID,
        "INVENTORY:PLAYER",
        resolved))
    {
        return false;
    }

    if (!IsEqualGUID(inventory, resolved))
        return false;

    // TEST 4: Different container, same owner.
    if (!registry.ResolveOrCreate(
        ContainerScope::Player,
        playerGUID,
        "inventory:hotkeys",
        hotkeys))
    {
        return false;
    }

    if (IsEqualGUID(inventory, hotkeys))
        return false;

    // TEST 5: Identical names on different levels.
    if (!registry.ResolveOrCreate(
        ContainerScope::Level,
        levelA,
        "inventory:chest",
        chestA))
    {
        return false;
    }

    if (!registry.ResolveOrCreate(
        ContainerScope::Level,
        levelB,
        "inventory:chest",
        chestB))
    {
        return false;
    }

    if (IsEqualGUID(chestA, chestB))
        return false;

    // TEST 6: Project-wide container.
    if (!registry.ResolveOrCreate(
        ContainerScope::Project,
        projectGUID,
        "inventory:shared",
        shared))
    {
        return false;
    }

    if (!registry.ResolveOrCreate(
        ContainerScope::Project,
        projectGUID,
        "inventory:shared",
        resolved))
    {
        return false;
    }

    if (!IsEqualGUID(shared, resolved))
        return false;

    // TEST 7: Independent entity-owned containers.
    if (!registry.ResolveOrCreate(
        ContainerScope::Entity,
        entityA,
        "inventory:chest",
        entityChestA))
    {
        return false;
    }

    if (!registry.ResolveOrCreate(
        ContainerScope::Entity,
        entityB,
        "inventory:chest",
        entityChestB))
    {
        return false;
    }

    if (IsEqualGUID(entityChestA, entityChestB))
        return false;

    // TEST 8: Scope participates in logical identity.
    if (!registry.ResolveOrCreate(
        ContainerScope::Level,
        playerGUID,
        "inventory:player",
        otherScope))
    {
        return false;
    }

    if (IsEqualGUID(inventory, otherScope))
        return false;

    // TEST 9: Reject invalid inputs.
    if (registry.ResolveOrCreate(
        ContainerScope::Player,
        GUID{},
        "inventory:invalid",
        resolved))
    {
        return false;
    }

    if (!IsPersistentGUIDEmpty(resolved))
        return false;

    if (registry.ResolveOrCreate(
        ContainerScope::Player,
        playerGUID,
        "",
        resolved))
    {
        return false;
    }

    if (registry.ResolveOrCreate(
        static_cast<ContainerScope>(255),
        playerGUID,
        "inventory:invalid",
        resolved))
    {
        return false;
    }

    // TEST 10: Primary and secondary lookups.
    const auto* found = registry.Find(inventory);

    if (!found ||
        !IsEqualGUID(found->containerGUID, inventory) ||
        !IsEqualGUID(found->ownerGUID, playerGUID) ||
        found->scope != ContainerScope::Player ||
        found->name != "inventory:player")
    {
        return false;
    }

    const auto* byOwner = registry.FindByOwner(
        ContainerScope::Player,
        playerGUID,
        "Inventory:Player");

    if (found != byOwner)
        return false;

    // Save a copy for simulated restoration.
    PersistentContainer saved = *found;

    // TEST 11: Reject duplicate persistent GUID.
    PersistentContainer duplicate = saved;
    duplicate.name = "inventory:different";

    if (registry.Register(duplicate))
        return false;

    // TEST 12: Reject duplicate logical identity.
    duplicate = saved;

    if (!GeneratePersistentGUID(duplicate.containerGUID))
        return false;

    duplicate.name = "INVENTORY:PLAYER";

    if (registry.Register(duplicate))
        return false;

    if (registry.Count() != 8)
        return false;

    // TEST 13: Reject unknown GUID lookup.
    if (registry.Contains(GUID{}) ||
        registry.Find(GUID{}) != nullptr)
    {
        return false;
    }

    // TEST 14: Restore an existing identity.
    PersistentContainerRegistry restored;

    if (!restored.Register(saved))
        return false;

    if (!restored.ResolveOrCreate(
        ContainerScope::Player,
        playerGUID,
        "inventory:player",
        resolved))
    {
        return false;
    }

    if (!IsEqualGUID(inventory, resolved) ||
        restored.Count() != 1)
    {
        return false;
    }

    // TEST 15: Clear both indexes.
    registry.Clear();

    if (registry.Count() != 0 ||
        registry.Contains(inventory) ||
        registry.FindByOwner(
            ContainerScope::Player,
            playerGUID,
            "inventory:player") != nullptr)
    {
        return false;
    }

    // TEST 16: Re-register after clearing.
    if (!registry.Register(saved))
        return false;

    if (!registry.ResolveOrCreate(
        ContainerScope::Player,
        playerGUID,
        "inventory:player",
        resolved))
    {
        return false;
    }

    if (!IsEqualGUID(inventory, resolved) ||
        registry.Count() != 1)
    {
        return false;
    }

    return true;
}

static std::unordered_map<int, GUID>
g_runtimeContainerBindings;

bool BindRuntimeInventoryContainer(
    int runtimeIndex,
    ContainerScope scope,
    const GUID& ownerGUID,
    const std::string& name)
{
    if (runtimeIndex < 0)
        return false;

    // An already-bound index must not silently change identity.
    auto existing = g_runtimeContainerBindings.find(
        runtimeIndex);

    if (existing != g_runtimeContainerBindings.end())
    {
        const auto* container =
            g_persistentContainerRegistry.FindByOwner(
                scope,
                ownerGUID,
                name);

        return container &&
            IsEqualGUID(
                existing->second,
                container->containerGUID);
    }

    GUID containerGUID = {};

    if (!g_persistentContainerRegistry.ResolveOrCreate(
        scope,
        ownerGUID,
        name,
        containerGUID))
    {
        return false;
    }

    // Prevent two runtime indices from claiming
    // the same logical container.
    for (const auto& binding : g_runtimeContainerBindings)
    {
        if (IsEqualGUID(binding.second, containerGUID))
            return false;
    }

    g_runtimeContainerBindings.emplace(
        runtimeIndex,
        containerGUID);

    return true;
}

GUID GetRuntimeInventoryContainerGUID(
    int runtimeIndex)
{
    auto it = g_runtimeContainerBindings.find(
        runtimeIndex);

    if (it == g_runtimeContainerBindings.end())
        return GUID{};

    return it->second;
}

void ClearRuntimeInventoryContainerBindings()
{
    g_runtimeContainerBindings.clear();
}   