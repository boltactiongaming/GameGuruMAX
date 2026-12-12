
#pragma once

#include "PersistentGUID.h"
#include <cstdint>
#include <string>
#include <unordered_map>

enum class ContainerScope : std::uint8_t
{
    Player = 0,
    Level = 1,
    Project = 2,
    Entity = 3
};

struct PersistentContainer
{
    GUID containerGUID = {};
    GUID ownerGUID = {};

    ContainerScope scope = ContainerScope::Level;

    std::string name;
};

class PersistentContainerRegistry
{
public:

    // Resolve an existing logical container or create one.
    bool ResolveOrCreate(
        ContainerScope scope,
        const GUID& ownerGUID,
        const std::string& name,
        GUID& outGUID);

    // Register a container with an existing identity.
    // Intended for persistent save/load restoration.
    bool Register(
        const PersistentContainer& container);

    // Find by persistent container identity.
    const PersistentContainer* Find(
        const GUID& containerGUID) const;

    // Find by logical ownership and name.
    const PersistentContainer* FindByOwner(
        ContainerScope scope,
        const GUID& ownerGUID,
        const std::string& name) const;

    bool Contains(
        const GUID& containerGUID) const;

    std::size_t Count() const;

    // Read-only enumeration at stable game-session boundaries.
    const auto& Records() const noexcept { return m_containers; }

    void Clear();

private:

    static std::string NormalizeName(
        const std::string& name);

    static bool Validate(
        const PersistentContainer& container);

    static std::string MakeKey(
        ContainerScope scope,
        const GUID& ownerGUID,
        const std::string& name);

    // Primary index: immutable container identity.
    std::unordered_map<
        GUID,
        PersistentContainer,
        PersistentGUIDHash,
        PersistentGUIDEqual
    > m_containers;

    // Secondary index: logical container identity.
    std::unordered_map<
        std::string,
        GUID
    > m_ownerIndex;
};

bool BindRuntimeInventoryContainer(
    int runtimeIndex,
    ContainerScope scope,
    const GUID& ownerGUID,
    const std::string& name);

GUID GetRuntimeInventoryContainerGUID(
    int runtimeIndex);

void ClearRuntimeInventoryContainerBindings();

extern PersistentContainerRegistry
g_persistentContainerRegistry;

extern GUID g_persistentPlayerGUID;
extern GUID g_persistentProjectGUID;

bool InitializePersistentContainerOwners();
void ClearPersistentContainerOwners();

// Resolve the declared ownership of a named inventory.
// An omitted scope reuses the existing declaration.
bool ResolveInventoryContainerScope(
    const std::string& name,
    bool hasExplicitScope,
    ContainerScope requestedScope,
    ContainerScope& resolvedScope);

// Record ownership after successful container binding.
bool DeclareInventoryContainerScope(
    const std::string& name,
    ContainerScope scope);