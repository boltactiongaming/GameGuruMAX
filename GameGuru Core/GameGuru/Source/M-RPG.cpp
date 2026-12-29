#pragma optimize("", off)

//----------------------------------------------------
//--- GAMEGURU - M-RPG
//----------------------------------------------------

// Includes 
#include "stdafx.h"
#include "gameguru.h"
#include "EntityIntegrityAudit.h"
#include "M-RPG.h"
// For Persistent GUID, of course.
#include "PersistentGUID.h"
#include <map>
#include <set>
#include <utility>
#include <memory>
#include <stdexcept>
#include <cstring>
#include <cmath>

#ifdef OPTICK_ENABLE
#include "optick.h"
#endif

//PE: GameGuru IMGUI.
#include "..\..\GameGuru\Imgui\imgui.h"
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "..\..\GameGuru\Imgui\imgui_internal.h"
#include "..\..\GameGuru\Imgui\imgui_impl_win32.h"
#include "..\..\GameGuru\Imgui\imgui_gg_dx11.h"

// Globals
extern StoryboardStruct Storyboard;

std::vector<cstr> g_collectionLabels;
std::vector<collectionItemType> g_collectionMasterList;
std::vector<collectionItemType> g_collectionList;
std::vector<cstr> g_collectionQuestLabels;
std::vector<collectionQuestType> g_collectionQuestMasterList;
std::vector<collectionQuestType> g_collectionQuestList;

// IG-C3d1b began as observation only. A cache entry owns a configuration copy,
// not an entity slot, bank ID, world transform or instance identity.
// IG-C3d1d2c: the committed serialized bytes are authoritative for collection saves.
// IG-C3d2: explicitly requested new physical items use the committed record.
// IG-C3d1c: current-format read-only observation. ELE stores level-local bank
// numbers, NOT asset paths or definition GUIDs. Match only unique TSV titles;
// the resulting provenance is deliberately not certified for gameplay use.
struct ShadowAuditProfile
{
    std::string name_s, aimain_s;
    int strength = 0, isimmobile = 0, quantity = 0, physics = 0;
    int phyweight = 0, phyfriction = 0, spawnatstart = 0;
    int iscollectable = 0, isProjectGlobal = 0;
};
struct ShadowDiskRecord : ShadowAuditProfile
{
    int maintype = 0, bankindex = 0;
    size_t begin = 0, end = 0;
};

// Independent cursor, bounded by actual bytes read. No legacy c_Read* globals,
// entity arrays, groups, asset bank, image loading or world side effects.
class ShadowELECursor
{
    const std::vector<unsigned char>& bytes;
    size_t pos = 0;
public:
    explicit ShadowELECursor(const std::vector<unsigned char>& b) : bytes(b) {}
    size_t Remaining() const { return bytes.size() - pos; }
    size_t Position() const { return pos; }
    void SkipWords(size_t words)
    {
        if (words > Remaining() / 4) throw std::runtime_error("truncated word data");
        pos += words * 4;
    }
    int Int()
    {
        static_assert(sizeof(int) == 4, "ELE requires 32-bit int");
        if (Remaining() < 4) throw std::runtime_error("truncated integer");
        int value;
        memcpy(&value, bytes.data() + pos, 4); // Windows ELE is little endian
        pos += 4;
        return value;
    }
    int Count(int maximum)
    {
        int value = Int();
        if (value < 0 || value > maximum) throw std::runtime_error("invalid count");
        return value;
    }
    std::string String(bool allowLF = false)
    {
        size_t start = pos;
        while (pos < bytes.size() && bytes[pos] != 13)
        {
            unsigned char ch = bytes[pos++];
            if (ch < 32 && ch != 9 && !(allowLF && ch == 10))
                throw std::runtime_error("invalid ELE string character");
            if (pos - start > 1024 * 1024) throw std::runtime_error("oversized ELE string");
        }
        if (Remaining() < 2 || bytes[pos + 1] != 10) throw std::runtime_error("unterminated ELE string");
        std::string value(reinterpret_cast<const char*>(bytes.data() + start), pos - start);
        pos += 2;
        return value;
    }
    void SkipStrings(int count) { for (int i = 0; i < count; ++i) String(); }
};

// v342 disk layout follows entity_saveelementsdata_internal in M-Entity.cpp.
// Non-audit fields are consumed but NOT reconstructed. Version changes must
// update this decoder and fixtures together. Never infer offsets from titles.
static ShadowDiskRecord DecodeShadowELE342Record(ShadowELECursor& r)
{
    ShadowDiskRecord out;
    out.begin = r.Position();
    // ELE v101
    out.maintype = r.Int();
    out.bankindex = r.Int();
    r.SkipWords(7);
    out.name_s = r.String();
    r.SkipStrings(1);
    out.aimain_s = r.String();
    if (out.aimain_s.size() < 4 || strnicmp(out.aimain_s.c_str(), "default.lua", 11) == 0)
        out.aimain_s = "no_behavior_selected.lua";
    r.SkipStrings(1);
    r.SkipWords(1);
    r.SkipStrings(3);
    r.SkipWords(1);
    r.SkipStrings(3);
    r.SkipWords(2);
    r.SkipStrings(2);
    r.SkipWords(7);
    r.SkipStrings(2);
    r.SkipWords(7);
    out.strength = r.Int();
    out.isimmobile = r.Int();
    r.SkipWords(1);
    out.quantity = r.Int();
    r.SkipWords(5);
    r.SkipStrings(1);
    // ELE v102
    r.SkipWords(20);
    // ELE v103
    out.physics = r.Int();
    out.phyweight = r.Int();
    out.phyfriction = r.Int();
    r.SkipWords(6);
    // ELE v104
    r.SkipWords(1);
    // ELE v105
    r.SkipWords(6);
    // ELE v106
    out.spawnatstart = r.Int();
    r.SkipWords(1);
    // ELE v107
    r.SkipWords(1);
    // ELE v199
    r.SkipWords(17);
    // ELE v200
    r.SkipWords(6);
    // ELE v217
    r.SkipWords(17);
    // ELE v218
    r.SkipWords(1);
    // ELE v301
    r.SkipStrings(4);
    // ELE v303
    r.SkipWords(1);
    // ELE v304
    r.SkipWords(1);
    // ELE v305
    r.SkipWords(5);
    // ELE v306
    r.SkipWords(1);
    // ELE v307
    r.SkipWords(1);
    // ELE v308
    r.SkipWords(1);
    // ELE v309
    r.SkipWords(1);
    // ELE v310
    r.SkipWords(5);
    r.SkipStrings(2);
    r.String(true);
    // ELE v311
    r.SkipWords(1);
    // ELE v312
    r.SkipWords(1);
    // ELE v313
    r.SkipStrings(1);
    r.SkipWords(1);
    // ELE v314
    r.SkipWords(6);
    r.SkipStrings(2);
    r.SkipWords(2);
    r.SkipStrings(6);
    r.SkipWords(5);
    // ELE v315
    r.SkipWords(1);
    // ELE v316
    r.SkipWords(49);
    // ELE v317
    for (int i = 1; i < MAXMESHMATERIALS; ++i) { r.SkipWords(4); r.SkipStrings(2); r.SkipWords(1); r.SkipStrings(6); r.SkipWords(5); }
    // ELE v318
    r.SkipWords(MAXMESHMATERIALS);
    // ELE v319
    r.SkipWords(1); // group ID
    const int groups = r.Count(100);
    for (int i = 0; i < groups; ++i) { const int items = r.Count(1000000); r.SkipWords(static_cast<size_t>(items) * 10); }
    r.SkipWords(groups); // thumbnail flags
    // ELE v320
    r.SkipWords(7);
    r.SkipStrings(1);
    r.SkipWords(2);
    // ELE v321
    r.SkipStrings(1);
    // ELE v322
    r.SkipWords(2);
    // ELE v323
    r.SkipWords(1);
    // ELE v324
    r.SkipWords(2);
    // ELE v325
    r.SkipWords(3);
    // ELE v326
    r.SkipWords(1);
    // ELE v327
    r.SkipStrings(2);
    // ELE v328
    r.SkipWords(1);
    // ELE v329
    r.SkipWords(5);
    // ELE v330
    r.SkipWords(1);
    // ELE v331
    r.SkipStrings(1);
    // ELE v332
    out.iscollectable = r.Int();
    // ELE v333
    r.SkipWords(1);
    // ELE v334
    r.SkipStrings(r.Count(100));
    // ELE v335
    r.SkipWords(1);
    // ELE v336
    r.SkipWords(3);
    // ELE v337
    r.SkipWords(1);
    // ELE v338
    r.SkipWords(3);
    // ELE v339
    r.SkipWords(8);
    r.SkipStrings(1);
    // ELE v340
    r.SkipStrings(1);
    r.SkipWords(7);
    out.isProjectGlobal = r.Int();
    r.SkipStrings(3);
    // ELE v341
    r.SkipWords(1);
    // ELE v342
    r.SkipStrings(1);
    out.end = r.Position();
    return out;
}

static std::vector<ShadowDiskRecord> DecodeShadowELE342(const std::vector<unsigned char>& bytes)
{
    ShadowELECursor r(bytes);
    if (r.Int() != 342) throw std::runtime_error("unsupported ELE version (expected 342)");
    int count = r.Count(100000);
    // Every current-format record contains 100 material slots: at least 4 KB.
    if (static_cast<size_t>(count) > r.Remaining() / 4000)
        throw std::runtime_error("record count exceeds file size");
    std::vector<ShadowDiskRecord> records;
    records.reserve(count);
    for (int i = 0; i < count; ++i) records.push_back(DecodeShadowELE342Record(r));
    if (r.Remaining()) throw std::runtime_error("unexpected trailing ELE bytes");
    return records;
}

// Exact serialized equality only. The independent decoder establishes record
// boundaries; no omitted fields or title-only comparisons certify equivalence.
static bool ShadowRecordBytesEqual(const std::vector<unsigned char>& bytes,
    const ShadowDiskRecord& a, const ShadowDiskRecord& b)
{
    return a.end - a.begin == b.end - b.begin &&
        memcmp(bytes.data() + a.begin, bytes.data() + b.begin, a.end - a.begin) == 0;
}

static bool ShadowEquivalentDiskGroup(const std::vector<unsigned char>& bytes,
    const std::vector<ShadowDiskRecord>& records, const std::vector<size_t>& indices)
{
    if (indices.empty()) return false;
    const auto& first = records[indices.front()];
    if (first.maintype <= 0 || first.bankindex <= 0 || first.name_s.empty()) return false;
    for (size_t i : indices)
        if (!ShadowRecordBytesEqual(bytes, first, records[i])) return false;
    return true;
}

struct ShadowCollectionTemplate
{
    std::string title, assetPath;
    ShadowAuditProfile audit;
    // Legacy observations retain their provisional full profile; independent
    // disk observations retain original bytes instead, not invented defaults.
    std::unique_ptr<entityeleproftype> profile;
    std::vector<unsigned char> serializedRecord;
    // Multiple exact copies may establish one unique definition's defaults,
    // but do not establish a unique writable record. Retain every copy.
    size_t equivalentRecordCount = 1;
    // Shared read-only defaults, never a GUID-to-physical-row assignment.
    size_t equivalentDefinitionCount = 1;
    std::string sharedStyle;
    std::string provenance;
};
using ShadowTemplateMap = std::map<std::string, ShadowCollectionTemplate>;
static ShadowTemplateMap g_shadowTemplates, g_shadowPending;
static std::set<std::string> g_shadowAmbiguous;
static std::string g_shadowProjectFile;
static bool g_shadowReading = false;
static bool g_shadowDiskAttempted = false;
// Only a missing ELE or a recognized older version can bootstrap from legacy
// live sources. A damaged/unmatched current-format record is not a new default.
static bool g_shadowLegacyBootstrap = false;
// Existing definitions that could not be resolved from the disk baseline must
// not quietly acquire a map-dependent baseline later in the same session.
static std::set<std::string> g_shadowInitialDefinitions;
// IG-C3d1d2a: a shared retry deadline for both editor collection panels.
extern bool g_bChangedGameCollectionList;
static ULONGLONG g_collectionRetryAfter = 0;

static void ShadowLog(const std::string& message)
{
    OutputDebugStringA(("IG TEMPLATE SHADOW: " + message + "\n").c_str());
}
static void ShadowReset()
{
    g_shadowTemplates.clear();
    g_shadowPending.clear();
    g_shadowAmbiguous.clear();
    g_shadowProjectFile.clear();
    g_shadowReading = false;
    g_shadowDiskAttempted = false;
    g_shadowLegacyBootstrap = false;
    g_shadowInitialDefinitions.clear();
}
// IG-C3d1d2b: use the intended writable project path, never a read fallback.
// GG_GetWritePath is the normal editor write root (not the Files directory).
// Do not consult the process CWD or create directories to establish identity.
static std::string ShadowPhysicalFile(const char* file)
{
    if (!file || !*file) return {};
    std::string path(file);
    for (char& ch : path) if (ch == '/') ch = '\\';
    if (strnicmp(path.c_str(), "projectbank\\", 12) == 0 ||
        strnicmp(path.c_str(), "Files\\projectbank\\", 18) == 0)
    {
        const char* root = GG_GetWritePath();
        if (!root || !*root) return {};
        const bool hasFiles = strnicmp(path.c_str(), "Files\\", 6) == 0;
        std::string prefix(root);
        for (char& ch : prefix) if (ch == '/') ch = '\\';
        if (prefix.back() != '\\') prefix += '\\';
        path = prefix + (hasFiles ? "" : "Files\\") + path;
    }
    // Reject relative and drive-relative paths, including an uninitialized root.
    if (!(path.size() >= 3 && path[1] == ':' && path[2] == '\\') &&
        !(path.size() >= 2 && path[0] == '\\' && path[1] == '\\')) return {};
    char normalized[MAX_PATH];
    const DWORD length = GetFullPathNameA(path.c_str(), MAX_PATH, normalized, nullptr);
    if (!length || length >= MAX_PATH) return {};
    return normalized;
}
static std::string ShadowProjectFile(const char* name)
{
    if (!name || !*name || strpbrk(name, "\\/:") ||
        strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return {};
    return ShadowPhysicalFile((std::string("projectbank\\") + name + "\\collection - items.ele").c_str());
}
static void ShadowSelectProject(const char* file)
{
    if (!file || !*file) return;
    if (stricmp(g_shadowProjectFile.c_str(), file) != 0)
    {
        std::string next(file); // allocate before discarding the old baseline
        ShadowReset();
        g_shadowProjectFile.swap(next);
        ShadowLog("project baseline reset owner=" + g_shadowProjectFile);
    }
}
static void ShadowStripReferences(entityeleproftype& p)
{
    p.groupreference = -1;
    p.uniqueelement = 0;
    p.parententityindex = p.parentlimbindex = 0;
    p.iObjectLinkID = 0;
    for (int i = 0; i < 10; ++i)
        p.iObjectRelationships[i] = p.iObjectRelationshipsType[i] = p.iObjectRelationshipsData[i] = 0;
    p.trigger.waypointzoneindex = 0;
    p.iFlattenID = -1;
    p.newparticle.emitterid = -1;
    p.light.index = 0;
    p.thumb_id = 0;
    p.aiinit = p.aimain = p.aipreexit = 0;
    p.texdid = p.texnid = p.texsid = p.texaltdid = p.texidmax = 0;
    p.hasweapon = 0; // runtime gun index; hasweapon_s is retained
}
// Match an explicit asset path and a unique legacy title. No name-only or
// numeric bank fallback, and no metadata-only/NPC-holder template inference.
static collectionItemType* ShadowDefinition(entitytype& source)
{
    int bank = source.bankindex;
    if (!source.maintype || bank <= 0 || bank > g.entidmaster ||
        bank >= t.entitybank_s.size() || bank >= t.entityprofile.size()) return nullptr;
    const char* title = source.eleprof.name_s.Get();
    if (!*title) return nullptr;
    collectionItemType* match = nullptr;
    for (auto& item : g_collectionList)
    {
        if (item.collectionFields.empty() || stricmp(item.collectionFields[0].Get(), title) != 0) continue;
        if (match) return nullptr;
        match = &item;
    }
    if (!match || match->collectionFields.size() < 2 || IsPersistentGUIDEmpty(match->definitionGUID)) return nullptr;
    const char* path = match->collectionFields[1].Get();
    if (!*path || stricmp(path, "none") == 0 || stricmp(path, "default") == 0 ||
        stricmp(path, t.entitybank_s[bank].Get()) != 0) return nullptr;
    // A duplicate GUID must not silently alias two different definitions.
    for (auto& item : g_collectionList)
        if (&item != match && !item.collectionFields.empty() && IsEqualGUID(item.definitionGUID, match->definitionGUID)) return nullptr;
    return match;
}
static ShadowAuditProfile ShadowAuditFromProfile(entityeleproftype& p)
{
    ShadowAuditProfile out;
    out.name_s = p.name_s.Get();
    out.aimain_s = p.aimain_s.Get();
#define IG_COPY_AUDIT(field) out.field = p.field
    IG_COPY_AUDIT(physics);
    IG_COPY_AUDIT(iscollectable);
    IG_COPY_AUDIT(isProjectGlobal);
    IG_COPY_AUDIT(quantity);
    IG_COPY_AUDIT(spawnatstart);
    IG_COPY_AUDIT(phyweight);
    IG_COPY_AUDIT(phyfriction);
    IG_COPY_AUDIT(strength);
    IG_COPY_AUDIT(isimmobile);
#undef IG_COPY_AUDIT
    return out;
}
static bool ShadowAcceptCandidate(const std::string& key)
{
    if (g_shadowAmbiguous.count(key)) return false;
    if (g_shadowPending.count(key))
    {
        g_shadowPending.erase(key);
        g_shadowAmbiguous.insert(key);
        ShadowLog("duplicate candidate rejected " + key);
        return false;
    }
    return true;
}
static void ShadowStage(entitytype& source, const char* provenance, bool allowNew = true)
{
    auto* item = ShadowDefinition(source);
    if (!item) return;
    std::string key = PersistentGUIDToString(item->definitionGUID);
    if ((!allowNew || g_shadowInitialDefinitions.count(key)) && !g_shadowTemplates.count(key)) return;
    const auto committed = g_shadowTemplates.find(key);
    // The independent byte decoder already validated this redundant group.
    // The legacy slot observer cannot establish additional authority for it.
    if (committed != g_shadowTemplates.end() && committed->second.equivalentRecordCount > 1 &&
        !committed->second.serializedRecord.empty()) return;
    if (!ShadowAcceptCandidate(key)) return;
    ShadowCollectionTemplate candidate;
    candidate.title = item->collectionFields[0].Get();
    candidate.assetPath = t.entitybank_s[source.bankindex].Get();
    candidate.audit = ShadowAuditFromProfile(source.eleprof);
    // Only retain a full legacy profile when seeding a new definition. There
    // is no need to copy derived/unserialized fields for audit comparisons.
    if (!g_shadowTemplates.count(key))
    {
        candidate.profile.reset(new entityeleproftype(source.eleprof));
        ShadowStripReferences(*candidate.profile);
    }
    candidate.provenance = provenance;
    g_shadowPending.emplace(key, std::move(candidate));
}
// Explicit semantic comparison of known audit fields, not raw bytes. The full
// profile is retained provisionally, but unexamined fields are NOT certified.
static std::string ShadowDifferences(ShadowCollectionTemplate& a, ShadowCollectionTemplate& b)
{
    std::string diff;
    if (stricmp(a.title.c_str(), b.title.c_str()) != 0) diff += " title";
    if (stricmp(a.assetPath.c_str(), b.assetPath.c_str()) != 0) diff += " asset";
    if (a.audit.aimain_s != b.audit.aimain_s) diff += " behavior";
#define IG_SHADOW_COMPARE(field) if (a.audit.field != b.audit.field) diff += " " #field
    IG_SHADOW_COMPARE(physics);
    IG_SHADOW_COMPARE(iscollectable);
    IG_SHADOW_COMPARE(isProjectGlobal);
    IG_SHADOW_COMPARE(quantity);
    IG_SHADOW_COMPARE(spawnatstart);
    IG_SHADOW_COMPARE(phyweight);
    IG_SHADOW_COMPARE(phyfriction);
    IG_SHADOW_COMPARE(strength);
    IG_SHADOW_COMPARE(isimmobile);
#undef IG_SHADOW_COMPARE
    return diff;
}
static void ShadowReport(const std::string& key, ShadowCollectionTemplate& baseline,
    ShadowCollectionTemplate& candidate, const char* stage)
{
    if (!kPersistentVerboseDiagnostics) return;
    std::string differences = ShadowDifferences(baseline, candidate);
    if (differences.empty()) return;
    ShadowLog(std::string(stage) + " differs " + key + " [" + candidate.title + "] fields:" + differences +
        " (baseline retained; global " + std::to_string(baseline.audit.isProjectGlobal) + " -> " +
        std::to_string(candidate.audit.isProjectGlobal) + ")");
}
static void ShadowFinish(bool valid, const char* stage)
{
    if (valid)
        for (auto& row : g_shadowPending)
        {
            auto found = g_shadowTemplates.find(row.first);
            if (found == g_shadowTemplates.end())
            {
                if (kPersistentVerboseDiagnostics)
                    ShadowLog("seed " + row.first + " [" + row.second.title + "] from " + row.second.provenance);
                g_shadowTemplates.emplace(row.first, std::move(row.second));
            }
            else ShadowReport(row.first, found->second, row.second, stage);
        }
    g_shadowPending.clear();
    g_shadowAmbiguous.clear();
    g_shadowReading = false;
    ShadowLog(std::string(stage) + " cached=" + std::to_string(g_shadowTemplates.size()));
}
// Observer failure must not prevent a legacy load/save from completing.
static void ShadowDisableAfterError() noexcept
{
    g_shadowPending.clear(); g_shadowAmbiguous.clear(); g_shadowReading = false;
    OutputDebugStringA("IG TEMPLATE SHADOW: observer exception; baseline retained, legacy path unchanged\n");
}
// Multiple definitions can share immutable defaults only when their complete
// explicit physical binding agrees. Metadata (cost, description, etc.) is
// deliberately not part of this comparison.
static bool ShadowExplicitProfile(const char* path)
{
    return *path && stricmp(path, "none") != 0 && stricmp(path, "default") != 0;
}
static bool ShadowSamePhysicalBinding(const char* path, const char* style,
    const char* otherPath, const char* otherStyle)
{
    return ShadowExplicitProfile(path) && ShadowExplicitProfile(otherPath) &&
        *style && *otherStyle && stricmp(path, otherPath) == 0 && stricmp(style, otherStyle) == 0;
}

// Resolve against the freshly loaded TSV, not level-local banks or live
// entities. ELE v342 contains no definition GUID or asset path of its own.
static collectionItemType* ShadowDiskDefinition(const ShadowDiskRecord& record)
{
    if (record.maintype <= 0 || record.bankindex <= 0 || record.name_s.empty()) return nullptr;
    collectionItemType* match = nullptr;
    for (auto& item : g_collectionList)
    {
        if (item.collectionFields.empty() || stricmp(item.collectionFields[0].Get(), record.name_s.c_str()) != 0) continue;
        if (match) return nullptr;
        match = &item;
    }
    if (!match || match->collectionFields.size() < 2 || IsPersistentGUIDEmpty(match->definitionGUID)) return nullptr;
    const char* path = match->collectionFields[1].Get();
    if (!*path || stricmp(path, "none") == 0 || stricmp(path, "default") == 0) return nullptr;
    for (auto& item : g_collectionList)
        if (&item != match && !item.collectionFields.empty() && IsEqualGUID(item.definitionGUID, match->definitionGUID)) return nullptr;
    return match;
}
// All same-title definitions must have distinct, valid GUIDs and exactly the
// same physical binding. A subset must never be accepted in isolation.
static std::vector<collectionItemType*> ShadowSharedDiskDefinitions(const std::string& title)
{
    std::vector<collectionItemType*> group;
    if (title.empty()) return group;
    std::map<std::string, size_t> guidCounts;
    for (auto& item : g_collectionList)
    {
        if (item.collectionFields.empty()) continue;
        if (!IsPersistentGUIDEmpty(item.definitionGUID)) ++guidCounts[PersistentGUIDToString(item.definitionGUID)];
        if (stricmp(item.collectionFields[0].Get(), title.c_str()) == 0) group.push_back(&item);
    }
    if (group.size() < 2) return {};
    auto& first = *group.front();
    if (first.collectionFields.size() <= 8) return {};
    for (auto* item : group)
        if (item->collectionFields.size() <= 8 || IsPersistentGUIDEmpty(item->definitionGUID) ||
            guidCounts[PersistentGUIDToString(item->definitionGUID)] != 1 ||
            !ShadowSamePhysicalBinding(first.collectionFields[1].Get(), first.collectionFields[8].Get(),
                item->collectionFields[1].Get(), item->collectionFields[8].Get())) return {};
    return group;
}

// Revalidate membership and binding against the committed cache. A newly
// added same-title GUID cannot inherit defaults just by matching the name.
static bool ShadowCommittedSharedGroup(const ShadowCollectionTemplate& saved,
    const std::vector<collectionItemType*>& group)
{
    if (saved.equivalentDefinitionCount < 2 || group.size() != saved.equivalentDefinitionCount ||
        saved.equivalentRecordCount != group.size() || saved.serializedRecord.empty()) return false;
    for (auto* item : group)
    {
        auto found = g_shadowTemplates.find(PersistentGUIDToString(item->definitionGUID));
        if (found == g_shadowTemplates.end()) return false;
        const auto& peer = found->second;
        if (peer.equivalentDefinitionCount != saved.equivalentDefinitionCount ||
            peer.equivalentRecordCount != saved.equivalentRecordCount ||
            stricmp(peer.title.c_str(), item->collectionFields[0].Get()) != 0 ||
            !ShadowSamePhysicalBinding(saved.assetPath.c_str(), saved.sharedStyle.c_str(),
                item->collectionFields[1].Get(), item->collectionFields[8].Get()) ||
            !ShadowSamePhysicalBinding(peer.assetPath.c_str(), peer.sharedStyle.c_str(),
                item->collectionFields[1].Get(), item->collectionFields[8].Get()) ||
            peer.serializedRecord != saved.serializedRecord) return false;
    }
    return true;
}
// Return a one-based row only for an explicitly identified, still-valid
// shared committed group. Zero means the legacy unique-definition path;
// negative means a shared identity was found but failed validation.
int rpg_resolve_shared_collection_identity(const GUID& definition, entitytype& entity)
{
    try
    {
        const auto found = g_shadowTemplates.find(PersistentGUIDToString(definition));
        if (found == g_shadowTemplates.end() || found->second.equivalentDefinitionCount < 2)
            return 0;
        const auto& saved = found->second;
        const std::string owner = ShadowProjectFile(Storyboard.gamename);
        if (owner.empty() || g_shadowReading || stricmp(owner.c_str(), g_shadowProjectFile.c_str()) != 0)
            return -1;
        const auto group = ShadowSharedDiskDefinitions(saved.title);
        if (!ShadowCommittedSharedGroup(saved, group)) return -1;

        const int bank = entity.bankindex;
        if (bank <= 0 || bank > g.entidmaster || bank >= t.entitybank_s.size() ||
            bank >= t.entityprofile.size() ||
            stricmp(t.entitybank_s[bank].Get(), saved.assetPath.c_str()) != 0 ||
            stricmp(entity.eleprof.name_s.Get(), saved.title.c_str()) != 0 ||
            (saved.audit.iscollectable != 1 && saved.audit.iscollectable != 2) ||
            entity.eleprof.iscollectable != saved.audit.iscollectable ||
            entity.staticflag || entity.eleprof.systemwide_lua)
            return -1;
        for (auto* member : group)
            if (IsEqualGUID(member->definitionGUID, definition))
                return static_cast<int>(member - g_collectionList.data()) + 1;
        return -1;
    }
    catch (...) { return -1; }
}

// IG-C3d2: GUID -> committed definition -> current asset bank -> detached
// record. Never use iEntityElementE, a placed object, or a saved bank number.
bool rpg_get_committed_collection_spawn(const GUID& definition, entitytype& result)
{
    auto reject = [&definition](const char* why) -> bool {
        OutputDebugStringA((std::string("IG COLLECTION SPAWN: rejected: ") + why +
            " | definition=" + PersistentGUIDToString(definition) + "\n").c_str());
        return false;
    };
    try
    {
        const std::string owner = ShadowProjectFile(Storyboard.gamename);
        if (owner.empty() || g_shadowReading || stricmp(owner.c_str(), g_shadowProjectFile.c_str()) != 0)
            return reject("no committed baseline for current project");
        if (IsPersistentGUIDEmpty(definition)) return reject("empty definition GUID");
        const std::string key = PersistentGUIDToString(definition);
        auto found = g_shadowTemplates.find(key);
        if (found == g_shadowTemplates.end() || found->second.serializedRecord.empty())
            return reject("no committed physical record");
        const auto& committed = found->second;
        // The independent structural reader verifies counts, bounds and complete
        // consumption before the shared full decoder sees the bytes.
        ShadowELECursor cursor(committed.serializedRecord);
        ShadowDiskRecord audit = DecodeShadowELE342Record(cursor);
        if (cursor.Remaining() || stricmp(audit.name_s.c_str(), committed.title.c_str()) != 0)
            return reject("invalid committed record");
        collectionItemType* item = nullptr;
        if (committed.equivalentDefinitionCount > 1)
        {
            const auto group = ShadowSharedDiskDefinitions(audit.name_s);
            if (!ShadowCommittedSharedGroup(committed, group))
                return reject("shared committed definition group changed");
            for (auto* member : group)
                if (IsEqualGUID(member->definitionGUID, definition)) item = member;
        }
        else item = ShadowDiskDefinition(audit);
        if (!item || !IsEqualGUID(item->definitionGUID, definition) ||
            stricmp(item->collectionFields[1].Get(), committed.assetPath.c_str()) != 0)
            return reject("ambiguous or changed definition association");
        auto matches = [&](int bank) {
            return bank > 0 && bank <= g.entidmaster && bank < t.entitybank_s.size() &&
                bank < t.entityprofile.size() &&
                stricmp(t.entitybank_s[bank].Get(), committed.assetPath.c_str()) == 0;
        };
        int bank = item->iEntityID;
        if (!matches(bank))
        {
            bank = 0;
            for (int i = 1; i <= g.entidmaster; ++i) if (matches(i))
            {
                if (bank) return reject("ambiguous current asset bank");
                bank = i;
            }
        }
        if (!matches(bank) || !ObjectExist(g.entitybankoffset + bank)) return reject("asset not loaded");
        const auto& asset = t.entityprofile[bank];
        if (asset.ismarker || asset.isebe || asset.groupreference > 0 || asset.ischildofgroup || asset.ischaracter)
            return reject("unsupported marker, builder, group or character definition");
        if (!entity_decode_committed_collection_record(committed.serializedRecord, bank, result) ||
            stricmp(result.eleprof.name_s.Get(), committed.title.c_str()) != 0 ||
            result.eleprof.strength != audit.strength || result.eleprof.physics != audit.physics ||
            result.eleprof.iscollectable != audit.iscollectable || result.eleprof.quantity != audit.quantity ||
            result.eleprof.isProjectGlobal != audit.isProjectGlobal)
            return reject("full record decode disagrees with committed audit");
        auto& p = result.eleprof;
        if ((p.iscollectable != 1 && p.iscollectable != 2) || p.systemwide_lua || result.staticflag ||
            !std::isfinite(result.scalex) || !std::isfinite(result.scaley) || !std::isfinite(result.scalez) ||
            result.scalex <= -100 || result.scaley <= -100 || result.scalez <= -100 ||
            (p.iscollectable == 2 && (p.quantity == 0 || p.quantity < -1)))
        {
            OutputDebugStringA((std::string("D5 COLLECTION DEFAULTS: title=") + committed.title +
                " definition=" + key + " asset=" + committed.assetPath +
                " collectable=" + std::to_string(p.iscollectable) +
                " systemwide_lua=" + std::to_string(p.systemwide_lua) +
                " staticflag=" + std::to_string(result.staticflag) +
                " scale=" + std::to_string(result.scalex) + "," +
                std::to_string(result.scaley) + "," + std::to_string(result.scalez) +
                " quantity=" + std::to_string(p.quantity) + "\n").c_str());
            return reject("unsupported physical collection defaults");
        }
        // Older physical collection records legitimately store -1 (unset).
        // A newly minted stack needs a positive starting quantity.
        if (p.iscollectable == 2 && p.quantity == -1) p.quantity = 1;
        ShadowStripReferences(p);
        result.persistentGUID = GUID{};
        result.creationOfGroupID = -1; result.iHasParentIndex = 0;
		p.bAutoFlatten = false; result.editorfixed = 0;
        p.transparency = asset.transparency;
        if (p.light.fProbeBrightness == 0) p.light.fProbeBrightness = 1.0f;
        if (kPersistentVerboseDiagnostics)
            OutputDebugStringA((std::string("IG COLLECTION SPAWN: decoded definition=") + key +
                " strength=" + std::to_string(p.strength) + " physics=" + std::to_string(p.physics) +
                " global=" + std::to_string(p.isProjectGlobal) + " bank=" + std::to_string(bank) + "\n").c_str());
        return true;
    }
    catch (...) { return reject("committed definition decode failed"); }
}

// Resolve fresh editor selections by explicit asset path. Prefer a unique
// matching title, or a sole path match (the dialog names that definition).
// Do not guess a GUID for same-title shared records: the authored map stores
// an instance GUID and title, not a selected collection definition GUID.
static collectionItemType* ShadowEditorPlacementDefinition(const char* path, const char* assetTitle,
    bool& hasMatch)
{
    hasMatch = false;
    collectionItemType* solePath = nullptr;
    collectionItemType* exactTitle = nullptr;
    size_t pathCount = 0, exactCount = 0;
    for (auto& item : g_collectionList)
    {
        if (item.collectionFields.size() < 2 ||
            !ShadowExplicitProfile(item.collectionFields[1].Get()) ||
            stricmp(item.collectionFields[1].Get(), path) != 0) continue;
        hasMatch = true;
        ++pathCount; solePath = &item;
        if (assetTitle && *assetTitle && stricmp(item.collectionFields[0].Get(), assetTitle) == 0)
        {
            ++exactCount; exactTitle = &item;
        }
    }
    collectionItemType* match = exactCount == 1 ? exactTitle :
        (exactCount == 0 && pathCount == 1 ? solePath : nullptr);
    if (!match || match->collectionFields.size() <= 8 ||
        !match->collectionFields[0].Len() || IsPersistentGUIDEmpty(match->definitionGUID)) return nullptr;
    // A title or GUID must still be unique across the entire collection.
    for (auto& item : g_collectionList)
    {
        if (&item == match || item.collectionFields.empty()) continue;
        if (stricmp(item.collectionFields[0].Get(), match->collectionFields[0].Get()) == 0 ||
            IsEqualGUID(item.definitionGUID, match->definitionGUID)) return nullptr;
    }
    return match;
}

bool rpg_offer_editor_collection_defaults(int bank, const char* assetTitle, entitytype& result)
{
    // No file writes, live element changes, or bank mutations here. Normal
    // placement will continue to allocate its own persistent identity.
    try
    {
        const std::string owner = ShadowProjectFile(Storyboard.gamename);
        if (Storyboard.project_readonly != 0 || owner.empty() || g_shadowReading ||
            stricmp(owner.c_str(), g_shadowProjectFile.c_str()) != 0 ||
            bank <= 0 || bank > g.entidmaster || bank >= t.entitybank_s.size() ||
            bank >= t.entityprofile.size() || !ObjectExist(g.entitybankoffset + bank)) return false;
        auto& asset = t.entityprofile[bank];
        // Weapons retain the existing authoring path, which can propagate gun
        // settings to other instances. Also exclude non-ordinary placements.
        if (asset.ismarker || asset.isebe || asset.groupreference > 0 ||
            asset.ischildofgroup || asset.ischaracter || asset.isweapon_s.Len() ||
            asset.hasweapon_s.Len()) return false;
        const char* path = t.entitybank_s[bank].Get();
        if (!ShadowExplicitProfile(path)) return false;
        bool hasMatch = false;
        auto* item = ShadowEditorPlacementDefinition(path, assetTitle, hasMatch);
        if (!hasMatch) return false;

        auto unavailable = [](const char* reason, const char* message) -> bool
        {
            OutputDebugStringA((std::string("IG COLLECTION PLACEMENT: asset defaults retained: ") +
                reason + "\n").c_str());
            MessageBoxA(NULL, message, "Collection defaults unavailable", MB_OK | MB_ICONINFORMATION | MB_TOPMOST);
            return false;
        };
        if (!item)
            return unavailable("ambiguous or invalid identity",
                "This asset matches more than one collection definition, or its identity is unresolved. "
                "Original asset defaults will be used. No collection settings will be changed.");
        if (strnicmp(item->collectionFields[8].Get(), "weapon=", 7) == 0) return false;

        const auto cached = g_shadowTemplates.find(PersistentGUIDToString(item->definitionGUID));
        if (cached == g_shadowTemplates.end() || cached->second.serializedRecord.empty() ||
            cached->second.equivalentDefinitionCount != 1 ||
            !rpg_get_committed_collection_spawn(item->definitionGUID, result) ||
            result.bankindex != bank || result.eleprof.hasweapon_s.Len())
            return unavailable("no safe committed defaults",
                "This collection item's saved physical settings are missing or cannot be safely loaded. "
                "Original asset defaults will be used. No collection settings will be changed.");

        const std::string title = item->collectionFields[0].Get();
        const std::string prompt = "Collection item: " + title +
            "\n\nUse its saved collection defaults for this placement?\n\n"
            "Yes - Use collection defaults (behavior, physics, scale and item settings).\n"
            "No - Use original asset defaults.\n\n"
            "This will not change the saved collection definition.";
        if (MessageBoxA(NULL, prompt.c_str(), "Choose object defaults",
            MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2 | MB_TOPMOST) != IDYES)
        {
            OutputDebugStringA("IG COLLECTION PLACEMENT: asset defaults selected\n");
            return false;
        }
        // Preserve the authored quantity (-1 is a legitimate unset default);
        // the runtime spawn helper normalizes it only for newly minted stacks.
        result.eleprof.quantity = cached->second.audit.quantity;
        OutputDebugStringA((std::string("IG COLLECTION PLACEMENT: collection defaults selected | title=") +
            title + " | definition=" + PersistentGUIDToString(item->definitionGUID) + "\n").c_str());
        return true;
    }
    catch (...)
    {
        OutputDebugStringA("IG COLLECTION PLACEMENT: validation failed; asset defaults retained\n");
        return false;
    }
}

static void ShadowSeedDiskBytes(const std::vector<unsigned char>& bytes,
    const std::set<std::string>& uncommittedIdentities = {})
{
    // Entire structural decode must succeed before any candidate is staged.
    auto records = DecodeShadowELE342(bytes);
    size_t unresolved = 0, equivalent = 0, shared = 0;
    auto ciLess = [](const std::string& a, const std::string& b) { return stricmp(a.c_str(), b.c_str()) < 0; };
    std::map<std::string, std::vector<size_t>, decltype(ciLess)> byTitle(ciLess);
    for (size_t i = 0; i < records.size(); ++i) byTitle[records[i].name_s].push_back(i);
    for (const auto& group : byTitle)
    {
        const auto& indices = group.second;
        const auto& record = records[indices.front()];
        auto* unique = ShadowDiskDefinition(record);
        std::vector<collectionItemType*> items;
        if (unique) items.push_back(unique);
        else if (indices.size() > 1)
        {
            items = ShadowSharedDiskDefinitions(record.name_s);
            // Conservative legacy rule: one physical record per definition in
            // aggregate. Do not infer missing/extra records or assign by order.
            if (items.size() != indices.size()) items.clear();
            bool committedIdentities = true;
            for (auto* item : items)
                if (uncommittedIdentities.count(PersistentGUIDToString(item->definitionGUID))) committedIdentities = false;
            if (!committedIdentities) items.clear();
        }
        if (items.empty()) { unresolved += indices.size(); continue; }
        if (!ShadowEquivalentDiskGroup(bytes, records, indices))
        {
            for (auto* item : items)
            {
                const auto key = PersistentGUIDToString(item->definitionGUID);
                g_shadowAmbiguous.insert(key);
                ShadowLog("conflicting disk candidates rejected " + key);
            }
            continue;
        }
        if (items.size() > 1)
        {
            // All-or-nothing admission; never seed part of a shared group.
            bool available = true;
            for (auto* item : items)
            {
                const auto key = PersistentGUIDToString(item->definitionGUID);
                if (g_shadowAmbiguous.count(key) || g_shadowPending.count(key)) available = false;
            }
            if (!available) { unresolved += indices.size(); continue; }
        }
        for (auto* item : items)
        {
            const auto key = PersistentGUIDToString(item->definitionGUID);
            if (!ShadowAcceptCandidate(key)) continue;
            ShadowCollectionTemplate candidate;
            candidate.title = item->collectionFields[0].Get();
            candidate.assetPath = item->collectionFields[1].Get();
            candidate.audit = record;
            candidate.serializedRecord.assign(bytes.begin() + record.begin, bytes.begin() + record.end);
            candidate.equivalentRecordCount = indices.size();
            candidate.equivalentDefinitionCount = items.size();
            if (items.size() > 1)
            {
                candidate.sharedStyle = item->collectionFields[8].Get();
                candidate.provenance = "independent ELE v342 (shared equivalent defaults)";
                ++shared;
            }
            else
            {
                candidate.provenance = indices.size() > 1 ? "independent ELE v342 (equivalent copies)" :
                    "independent ELE v342 (TSV-title matched)";
                if (indices.size() > 1)
                {
                    ++equivalent;
                    ShadowLog("equivalent saved defaults guid=" + key + " title=" + candidate.title +
                        " records=" + std::to_string(indices.size()));
                }
            }
            g_shadowPending.emplace(key, std::move(candidate));
        }
        if (items.size() > 1)
            ShadowLog("shared equivalent saved defaults title=" + group.first + " definitions=" +
                std::to_string(items.size()) + " records=" + std::to_string(indices.size()));
    }
    ShadowLog("independent disk records=" + std::to_string(records.size()) +
        " unmatched=" + std::to_string(unresolved) +
        " ambiguous=" + std::to_string(g_shadowAmbiguous.size()) +
        " equivalent_unique_definitions=" + std::to_string(equivalent) +
        " equivalent_shared_definitions=" + std::to_string(shared) +
        " candidates=" + std::to_string(g_shadowPending.size()));
    ShadowFinish(true, "independent disk load");
}
// A weapon reference is not a physical template until its stock asset is resolved.
static bool MetadataOnlyWeapon(collectionItemType& item)
{
    return item.collectionFields.size() > 8 &&
        stricmp(item.collectionFields[1].Get(), "none") == 0 &&
        strnicmp(item.collectionFields[8].Get(), "weapon=", 7) == 0 &&
        strlen(item.collectionFields[8].Get()) > 7;
}

static bool WeaponTemplateSourceMatches(collectionItemType& item, entitytype& source)
{
    const int bank = source.bankindex;
    if (item.collectionFields.size() <= 8 || !source.maintype || source.staticflag ||
        bank <= 0 || bank > g.entidmaster || bank >= t.entitybank_s.size() || bank >= t.entityprofile.size()) return false;
    const char* style = item.collectionFields[8].Get();
    auto& asset = t.entityprofile[bank];
    return strnicmp(style, "weapon=", 7) == 0 && strlen(style) > 7 &&
        !asset.ischaracter && !asset.ismarker && !asset.isebe &&
        stricmp(asset.isweapon_s.Get(), style + 7) == 0 &&
        stricmp(t.entitybank_s[bank].Get(), item.collectionFields[1].Get()) == 0;
}

static void ShadowInitializeDisk(const char* name, const std::set<std::string>& uncommittedIdentities)
{
    if (!name || !*name) return;
    try
    {
        const std::string path = ShadowProjectFile(name);
        if (path.empty()) { ShadowLog("independent disk skipped; invalid writable project path"); return; }
        ShadowSelectProject(path.c_str());
        if (g_shadowDiskAttempted) return;
        g_shadowDiskAttempted = true;
        g_shadowPending.clear(); g_shadowAmbiguous.clear();
        for (auto& item : g_collectionList)
            if (!item.collectionFields.empty() && !IsPersistentGUIDEmpty(item.definitionGUID) &&
                !MetadataOnlyWeapon(item))
                g_shadowInitialDefinitions.insert(PersistentGUIDToString(item.definitionGUID));
        ShadowLog("independent disk begin definitions=" + std::to_string(g_shadowInitialDefinitions.size()));
        // The shadow baseline must not combine a fallback TSV with a local ELE,
        // or load an ELE from another root. Legacy readers remain unchanged.
        const std::string tsvPath = path.substr(0, path.size() - 3) + "tsv";
        char resolvedTSV[MAX_PATH];
        const int tsvLength = snprintf(resolvedTSV, sizeof(resolvedTSV),
            "projectbank\\%s\\collection - items.tsv", name);
        if (tsvLength < 0 || tsvLength >= sizeof(resolvedTSV))
            throw std::runtime_error("TSV path too long");
        GG_GetRealPath(resolvedTSV, 0);
        const DWORD eleAttrs = GetFileAttributesA(path.c_str());
        const DWORD eleError = eleAttrs == INVALID_FILE_ATTRIBUTES ? GetLastError() : 0;
        g_shadowLegacyBootstrap = eleAttrs == INVALID_FILE_ATTRIBUTES &&
            (eleError == ERROR_FILE_NOT_FOUND || eleError == ERROR_PATH_NOT_FOUND);
        const DWORD attrs = GetFileAttributesA(tsvPath.c_str());
        if (stricmp(ShadowPhysicalFile(resolvedTSV).c_str(), tsvPath.c_str()) != 0 ||
            attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY))
        {
            ShadowLog("independent disk skipped; no TSV at writable owner (fallback definitions unresolved)");
            return;
        }
        std::unique_ptr<FILE, decltype(&fclose)> file(fopen(path.c_str(), "rb"), &fclose);
        if (!file) { ShadowLog("independent disk unavailable; existing unseeded definitions retained as unresolved"); return; }
        if (fseek(file.get(), 0, SEEK_END) != 0) throw std::runtime_error("seek failed");
        long length = ftell(file.get());
        if (length < 8 || length > 64L * 1024 * 1024) throw std::runtime_error("invalid or oversized ELE file");
        if (fseek(file.get(), 0, SEEK_SET) != 0) throw std::runtime_error("rewind failed");
        std::vector<unsigned char> bytes(static_cast<size_t>(length));
        if (fread(bytes.data(), 1, bytes.size(), file.get()) != bytes.size() || ferror(file.get()))
            throw std::runtime_error("short ELE read");
        if (fgetc(file.get()) != EOF || ferror(file.get())) throw std::runtime_error("ELE changed while reading");
        g_shadowLegacyBootstrap = false;
        int version = 0;
        memcpy(&version, bytes.data(), sizeof(version));
        if (version >= 101 && version < 342)
        {
            g_shadowLegacyBootstrap = true;
            ShadowLog("legacy ELE version; validated live sources may initialize current-format defaults");
            return;
        }
        ShadowSeedDiskBytes(bytes, uncommittedIdentities);
    }
    catch (const std::exception& error)
    {
        // Structural failure cannot publish candidates. Do not clear the
        // initial-definition quarantine or interrupt the legacy load.
        g_shadowPending.clear(); g_shadowAmbiguous.clear(); g_shadowReading = false;
        OutputDebugStringA("IG TEMPLATE SHADOW: independent disk rejected: ");
        OutputDebugStringA(error.what()); OutputDebugStringA("\n");
    }
    catch (...)
    {
        g_shadowPending.clear(); g_shadowAmbiguous.clear(); g_shadowReading = false;
        OutputDebugStringA("IG TEMPLATE SHADOW: independent disk observer failed\n");
    }
}

void rpg_shadow_begin_load(const char* file)
{
    try
    {
        g_shadowPending.clear(); g_shadowAmbiguous.clear(); g_shadowReading = false;
        const std::string path = ShadowPhysicalFile(file);
        if (path.empty() || g_shadowProjectFile.empty() ||
            stricmp(g_shadowProjectFile.c_str(), path.c_str()) != 0)
        {
            ShadowLog("foreign ELE observation skipped; active baseline retained");
            return;
        }
        g_shadowReading = true;
    }
    catch (...) { ShadowDisableAfterError(); }
}
void rpg_shadow_capture_loaded(int e)
{
    try { if (g_shadowReading && e > 0 && e <= g.entityelementlist && e < t.entityelement.size()) ShadowStage(t.entityelement[e], "collection ELE decode", !g_shadowDiskAttempted); }
    catch (...) { ShadowDisableAfterError(); }
}
void rpg_shadow_end_load(bool valid)
{
    try { if (g_shadowReading) ShadowFinish(valid, "disk load"); }
    catch (...) { ShadowDisableAfterError(); }
}
// Metadata-only publication can retire a definition but cannot seed or
// replace a physical template. Full publication uses the prepared byte map.
static void ShadowObserveMetadataCommitted(const char* name, const char* publishedTSV)
{
    try
    {
        const std::string path = ShadowProjectFile(name);
        if (path.empty() || g_shadowProjectFile.empty() ||
            stricmp(g_shadowProjectFile.c_str(), path.c_str()) != 0 ||
            stricmp(ShadowPhysicalFile(publishedTSV).c_str(),
                (path.substr(0, path.size() - 3) + "tsv").c_str()) != 0)
            return;
        std::set<std::string> committed;
        for (auto& item : g_collectionList)
            if (!item.collectionFields.empty() && !IsPersistentGUIDEmpty(item.definitionGUID))
                committed.insert(PersistentGUIDToString(item.definitionGUID));
        size_t retired = 0;
        for (auto it = g_shadowTemplates.begin(); it != g_shadowTemplates.end(); )
        {
            if (!committed.count(it->first))
            {
                if (kPersistentVerboseDiagnostics)
                    ShadowLog("retire " + it->first + " [" + it->second.title + "] after committed definition removal");
                it = g_shadowTemplates.erase(it); ++retired;
            }
            else ++it;
        }
        for (auto it = g_shadowInitialDefinitions.begin(); it != g_shadowInitialDefinitions.end(); )
            if (!committed.count(*it)) it = g_shadowInitialDefinitions.erase(it); else ++it;
        ShadowLog("lifecycle committed definitions=" + std::to_string(committed.size()) +
            " seeded=0 retired=" + std::to_string(retired) +
            " cached=" + std::to_string(g_shadowTemplates.size()) + " (TSV only)");
    }
    catch (...) { ShadowDisableAfterError(); }
}
void rpg_shadow_compare_live(const char* name)
{
    // This pass only compares live representatives for diagnostic reporting.
    if (!kPersistentVerboseDiagnostics) return;
    if (!name || !*name) return;
    try
    {
        const std::string path = ShadowProjectFile(name);
        if (path.empty() || g_shadowProjectFile.empty() ||
            stricmp(g_shadowProjectFile.c_str(), path.c_str()) != 0)
        {
            ShadowLog("foreign live comparison skipped; active baseline retained");
            return;
        }
        size_t compared = 0, missing = 0;
        for (auto& item : g_collectionList)
        {
            int e = item.iEntityElementE;
            if (e <= 0 || e > g.entityelementlist || e >= t.entityelement.size() || ShadowDefinition(t.entityelement[e]) != &item) continue;
            std::string key = PersistentGUIDToString(item.definitionGUID);
            auto found = g_shadowTemplates.find(key);
            if (found == g_shadowTemplates.end()) { ++missing; continue; }
            ShadowCollectionTemplate candidate;
            candidate.title = item.collectionFields[0].Get();
            candidate.assetPath = t.entitybank_s[t.entityelement[e].bankindex].Get();
            candidate.audit = ShadowAuditFromProfile(t.entityelement[e].eleprof);
            ShadowReport(key, found->second, candidate, "live representative");
            ++compared;
        }
        ShadowLog("load comparison cached=" + std::to_string(g_shadowTemplates.size()) + " compared=" + std::to_string(compared) + " unseeded=" + std::to_string(missing));
    }
    catch (...) { ShadowDisableAfterError(); }
}

// Functions
void init_rpg_system(void)
{
    ShadowReset();
    g_bChangedGameCollectionList = false;
    g_collectionRetryAfter = 0;
	// clear collection list
	g_collectionMasterList.clear();
	g_collectionList.clear();
	g_collectionQuestMasterList.clear();
	g_collectionQuestList.clear();
}

// For Persistent GUID
static bool ReadItemTSVLine(FILE* file, std::string& line)
{
	line.clear();

	int ch;

	while ((ch = fgetc(file)) != EOF)
	{
		if (ch == '\n')
			break;

		line.push_back(static_cast<char>(ch));
	}

	if (ch == EOF && line.empty())
		return false;

	if (!line.empty() && line.back() == '\r')
		line.pop_back();

	return true;
}
// unlike strtok, this preserves empty columns!
static std::vector<std::string> SplitItemTSVLine(
	const std::string& line)
{
	std::vector<std::string> fields;

	size_t start = 0;

	while (true)
	{
		size_t end = line.find('\t', start);

		if (end == std::string::npos)
		{
			fields.push_back(line.substr(start));
			break;
		}

		fields.push_back(
			line.substr(start, end - start));

		start = end + 1;
	}

	return fields;
}
// File corruption prevention vs tabs and newlines
static bool IsValidItemTSVField(const std::string& field)
{
	return field.find_first_of("\t\r\n") ==
		std::string::npos;
}

static const char* RPG_DEFINITION_GUID_COLUMN =
"definition_guid";

// Second line of defense. I hate file corruption!
static bool ValidateItemCollectionForSave()
{
	// Validate all column labels.
	for (auto& label : g_collectionLabels)
	{
		if (!IsValidItemTSVField(label.Get()))
		{
			OutputDebugStringA(
				"RPG: Invalid TSV column label\n");

			return false;
		}

		if (stricmp(
			label.Get(),
			RPG_DEFINITION_GUID_COLUMN) == 0)
		{
			OutputDebugStringA(
				"RPG: Reserved GUID column in labels\n");

			return false;
		}
	}

	// Validate definitions and assign missing identities.
	for (auto& item : g_collectionList)
	{
		if (item.collectionFields.empty())
			continue;

		if (!EnsurePersistentGUID(item.definitionGUID))
		{
			OutputDebugStringA(
				"RPG: Failed to assign definition GUID\n");

			return false;
		}

		if (item.collectionFields.size() >
			g_collectionLabels.size())
		{
			OutputDebugStringA(
				"RPG: Collection field count exceeds labels\n");

			return false;
		}

		for (auto& field : item.collectionFields)
		{
			if (!IsValidItemTSVField(field.Get()))
			{
				OutputDebugStringA(
					"RPG: Invalid TSV collection field\n");

				return false;
			}
		}
	}

	// Ensure no two definitions share an identity.
	for (size_t i = 0; i < g_collectionList.size(); i++)
	{
		if (g_collectionList[i].collectionFields.empty())
			continue;

		for (size_t j = 0; j < i; j++)
		{
			if (g_collectionList[j].collectionFields.empty())
				continue;

			if (IsEqualGUID(
				g_collectionList[i].definitionGUID,
				g_collectionList[j].definitionGUID))
			{
				OutputDebugStringA(
					"RPG: Duplicate definition GUID on save\n");

				return false;
			}
		}
	}

	return true;
}

static bool WriteItemCollectionTSV(FILE* file)
{
	// Write the existing collection labels.
	std::string line;

	for (size_t l = 0; l < g_collectionLabels.size(); l++)
	{
		if (l > 0)
			line += '\t';

		line += g_collectionLabels[l].Get();
	}

	// Append the reserved engine-managed column.
	line += '\t';
	line += RPG_DEFINITION_GUID_COLUMN;
	line += '\n';

	if (fputs(line.c_str(), file) == EOF)
		return false;

	// Write each collection definition.
	for (auto& item : g_collectionList)
	{
		if (item.collectionFields.empty())
			continue;

		line.clear();

		for (size_t l = 0; l < g_collectionLabels.size(); l++)
		{
			if (l > 0)
				line += '\t';

			if (l < item.collectionFields.size())
				line += item.collectionFields[l].Get();
			else
				line += "none";
		}

		line += '\t';
		line += PersistentGUIDToString(item.definitionGUID);
		line += '\n';

		if (fputs(line.c_str(), file) == EOF)
			return false;
	}

	return ferror(file) == 0;
}

// new version, including GUID functionality and updated string maintenance.
bool load_rpg_system_items(char* name)
{
	// Mandatory item labels retain their original order.
	g_collectionLabels.clear();
	g_collectionLabels.push_back("title");
	g_collectionLabels.push_back("profile");
	g_collectionLabels.push_back("image");
	g_collectionLabels.push_back("description");
	g_collectionLabels.push_back("cost");
	g_collectionLabels.push_back("value");
	g_collectionLabels.push_back("container");
	g_collectionLabels.push_back("ingredients");
	g_collectionLabels.push_back("style");

	std::vector<collectionItemType> loadedItems;

	timestampactivity(0, "loading in collection - items.tsv");

	std::string collectionfilename =
		std::string("projectbank\\") +
		name +
		"\\collection - items.tsv";

	FILE* collectionFile =
		GG_fopen((char*)collectionfilename.c_str(), "r");

	if (collectionFile)
	{
		std::string line;
		bool bPopulateLabels = true;

		// Maps TSV columns to native collection fields.
		// -1 = ignored column
		// -2 = reserved definition GUID column
		std::vector<int> columnMap;

		while (ReadItemTSVLine(collectionFile, line))
		{
			if (line.empty())
				continue;

			std::vector<std::string> fields =
				SplitItemTSVLine(line);

			if (bPopulateLabels)
			{
				// Remove optional UTF-8 BOM.
				if (!fields.empty() &&
					fields[0].compare(
						0, 3, "\xEF\xBB\xBF") == 0)
				{
					fields[0].erase(0, 3);
				}

				for (const auto& label : fields)
				{
					if (stricmp(
						label.c_str(),
						RPG_DEFINITION_GUID_COLUMN) == 0)
					{
						columnMap.push_back(-2);
						continue;
					}

					if (label.empty())
					{
						columnMap.push_back(-1);
						continue;
					}

					int labelIndex = -1;

					for (int la = 0;
						la < g_collectionLabels.size();
						la++)
					{
						if (stricmp(
							g_collectionLabels[la].Get(),
							label.c_str()) == 0)
						{
							labelIndex = la;
							break;
						}
					}

					if (labelIndex == -1)
					{
						labelIndex =
							(int)g_collectionLabels.size();

						g_collectionLabels.push_back(
							(char*)label.c_str());
					}

					columnMap.push_back(labelIndex);
				}

				bPopulateLabels = false;
				continue;
			}

			collectionItemType item;
			item.iEntityID = 0;
			item.iEntityElementE = 0;

			// Preserve original defaults.
			item.collectionFields.push_back("none");
			item.collectionFields.push_back("default");
			item.collectionFields.push_back("default");
			item.collectionFields.push_back("none");
			item.collectionFields.push_back("10");
			item.collectionFields.push_back("5");
			item.collectionFields.push_back("shop");
			item.collectionFields.push_back("none");
			item.collectionFields.push_back("none");

			while (item.collectionFields.size() <
				g_collectionLabels.size())
			{
				item.collectionFields.push_back("none");
			}

			for (size_t col = 0;
				col < fields.size() &&
				col < columnMap.size();
				col++)
			{
				int destination = columnMap[col];

				if (destination == -2)
				{
					if (!fields[col].empty())
					{
						if (!PersistentGUIDFromString(
							fields[col],
							item.definitionGUID))
						{
							OutputDebugStringA(
								"RPG: Invalid definition GUID\n");
						}
					}
				}
				else if (destination >= 0)
				{
					item.collectionFields[destination] =
						(char*)fields[col].c_str();
				}
			}

			// Ignore accidentally duplicated header rows.
			if (stricmp(
				item.collectionFields[0].Get(),
				"title") == 0 &&
				stricmp(
					item.collectionFields[2].Get(),
					"image") == 0)
			{
				continue;
			}

			// Preserve existing image repair behavior,
			// but guard against short or empty strings.
			const char* image =
				item.collectionFields[2].Get();

			size_t imageLength = strlen(image);

			if (imageLength >= 4 &&
				stricmp(
					image + imageLength - 4,
					".fpe") == 0)
			{
				item.collectionFields[2] = "default";
			}

			loadedItems.push_back(item);
		}

		bool readFailed = ferror(collectionFile) != 0;
		fclose(collectionFile);

		if (readFailed)
		{
			OutputDebugStringA(
				"RPG: Collection TSV read failed\n");

			return false;
		}
	}

	// Validate stored identities before generating missing ones.
	for (size_t i = 0; i < loadedItems.size(); i++)
	{
		if (IsPersistentGUIDEmpty(
			loadedItems[i].definitionGUID))
		{
			continue;
		}

		for (size_t j = 0; j < i; j++)
		{
			if (IsEqualGUID(
				loadedItems[i].definitionGUID,
				loadedItems[j].definitionGUID))
			{
				OutputDebugStringA(
					"RPG: Duplicate definition GUID\n");

				return false;
			}
		}
	}

	// Assign identities to legacy definitions. Newly generated identities are
    // not evidence of a committed shared definition group until migration.
    std::set<std::string> uncommittedIdentities;
	for (auto& item : loadedItems)
	{
        const bool generated = IsPersistentGUIDEmpty(item.definitionGUID);
		if (!EnsurePersistentGUID(item.definitionGUID))
		{
			OutputDebugStringA(
				"RPG: Failed to generate definition GUID\n");

			return false;
		}
        if (generated) uncommittedIdentities.insert(PersistentGUIDToString(item.definitionGUID));
	}

	g_collectionMasterList.swap(loadedItems);
	g_collectionList = g_collectionMasterList;

    // Capture the saved template baseline before map reconciliation can alter it.
    ShadowInitializeDisk(name, uncommittedIdentities);

	timestampactivity(0, "loading collection complete");

	extern bool g_bRefreshGlobalList;
	g_bRefreshGlobalList = true;

	return true;
}

bool load_rpg_system_quests(char* name)
{
	// out of the box labels
	g_collectionQuestLabels.clear();
	g_collectionQuestLabels.push_back("title");
	g_collectionQuestLabels.push_back("type");
	g_collectionQuestLabels.push_back("image");
	g_collectionQuestLabels.push_back("desc1");
	g_collectionQuestLabels.push_back("desc2");
	g_collectionQuestLabels.push_back("desc3");
	g_collectionQuestLabels.push_back("object");
	g_collectionQuestLabels.push_back("receiver");
	g_collectionQuestLabels.push_back("level");
	g_collectionQuestLabels.push_back("points");
	g_collectionQuestLabels.push_back("value");
	g_collectionQuestLabels.push_back("status");
	g_collectionQuestLabels.push_back("activate");
	g_collectionQuestLabels.push_back("quantity");
	g_collectionQuestLabels.push_back("endmap");
	std::vector<cstr> g_localCollectionLabels;
	char collectionfilename[MAX_PATH];
	strcpy(collectionfilename, "projectbank\\");
	strcat(collectionfilename, name);
	strcat(collectionfilename, "\\collection - quests.tsv");
	FILE* collectionFile = GG_fopen(collectionfilename, "r");
	if (collectionFile)
	{
		bool bPopulateLabels = true;
		while (!feof(collectionFile))
		{
			// read a line
			char theline[MAX_PATH];
			strcpy(theline, "");
			fgets(theline, MAX_PATH - 1, collectionFile);
			if (strlen(theline) > 0 && theline[strlen(theline) - 1] == '\n')
				theline[strlen(theline) - 1] = 0;

			//PE: Empty line \n at the bottom would always add the last item 1 additional time, growing the list.
			if (strlen(theline) > 0)
			{

				// determine which list to fill
				collectionQuestType item;
				if (bPopulateLabels == true)
				{
					// first line are all the labels
					g_localCollectionLabels.clear();
				}
				else
				{
					// remaining lines are the collection, prepopulate with correct number of them
					item.collectionFields.clear();
					item.collectionFields.push_back("none");
					item.collectionFields.push_back("collect");
					item.collectionFields.push_back("default");
					item.collectionFields.push_back("none");
					item.collectionFields.push_back("none");
					item.collectionFields.push_back("none");
					item.collectionFields.push_back("none");
					item.collectionFields.push_back("none");
					item.collectionFields.push_back("1");
					item.collectionFields.push_back("100");
					item.collectionFields.push_back("100");
					item.collectionFields.push_back("inactive");
					item.collectionFields.push_back("none");
					int iLAIndex = item.collectionFields.size();
					while (iLAIndex < g_collectionQuestLabels.size())
					{
						item.collectionFields.push_back("none");
						iLAIndex++;
					}
				}

				// go through tab delimited fields
				int iColumnIndex = 0;
				char pTab[2]; pTab[0] = 9; pTab[1] = 0;
				const char* delimiter = pTab;
				char* token = std::strtok(theline, delimiter);
				while (token)
				{
					if (bPopulateLabels == true)
					{
						// record local order of the labels from the import
						g_localCollectionLabels.push_back(token);

						// add unique ones to end of labels list
						bool bFoundThisOne = false;
						for (int la = 0; la < g_collectionQuestLabels.size(); la++)
						{
							if (stricmp(g_collectionQuestLabels[la].Get(), token) == NULL)
							{
								bFoundThisOne = true;
								break;
							}
						}
						if (bFoundThisOne == false)
						{
							// add to end of main list of labels
							g_collectionQuestLabels.push_back(token);
						}
					}
					else
					{
						// add to correct location in item collection fields (respect main labels list, not local import)
						if (iColumnIndex < g_localCollectionLabels.size())
						{
							LPSTR pLabelAssociated = g_localCollectionLabels[iColumnIndex].Get();
							iColumnIndex++;
							for (int la = 0; la < g_collectionQuestLabels.size(); la++)
							{
								if (stricmp(g_collectionQuestLabels[la].Get(), pLabelAssociated) == NULL)
								{
									item.collectionFields[la] = token;
									break;
								}
							}
						}
					}
					token = std::strtok(nullptr, delimiter);
				}

				// add populated item to collection list
				if (bPopulateLabels == false && item.collectionFields.size() > 2 && iColumnIndex > 7)
				{
					if (stricmp(item.collectionFields[0].Get(), "title") == NULL && stricmp(item.collectionFields[2].Get(), "image") == NULL)
					{
						// seems we have duplicated the header row, so ignore (title, profile, image, etc)
					}
					else
					{
						// real entry, add it
						g_collectionQuestMasterList.push_back(item);
					}
				}

				// first line over
				bPopulateLabels = false;
			}
		}
		fclose(collectionFile);
	}

	// make a copy to regular list
	g_collectionQuestList = g_collectionQuestMasterList;

	// success
	return true;
}

bool load_rpg_system(char* name)
{
	if (!load_rpg_system_items(name))
		return false;

	return load_rpg_system_quests(name);
	// Bugfix for persistent GUID - The parent loader ignores the return values of both child loaders.
	
}

// Collection ELE rows are resolved by title on additive load (IG-C.2),
// not by the TSV row number. Metadata-only definitions need no entity record.
// Never repair or substitute a source during saving: that can persist the wrong
// properties. A future independent template cache will handle missing sources.
static bool CollectionSaveError(const char* reason, const char* title = nullptr)
{
    std::string message = "IG COLLECTION SAVE: ";
    message += reason;
    if (title && *title) { message += " ["; message += title; message += "]"; }
    OutputDebugStringA((message + "\n").c_str());
    timestampactivity(0, (char*)message.c_str());
    return false;
}

// A full save is assembled from immutable committed records and only the live
// records that actually need encoding. Current-format saves retain disk order;
// the bootstrap path uses TSV order (the loader resolves by title).
struct CollectionELEWriteRow
{
    std::string key, title;
    const std::vector<unsigned char>* preserved = nullptr;
    bool physical = false;
    bool explicitUpdate = false;
    size_t equivalentRecordCount = 1;
    // One retained representative certifies all these GUIDs. Other physical
    // rows remain raw; no arbitrary record-to-GUID pairing is introduced.
    std::vector<std::string> sharedKeys;
};

static bool ValidateCommittedCollectionBindings()
{
    std::set<std::string> checkedSharedKeys;
    for (auto& item : g_collectionList)
    {
        if (item.collectionFields.empty()) continue;
        auto cached = g_shadowTemplates.find(PersistentGUIDToString(item.definitionGUID));
        if (cached == g_shadowTemplates.end()) continue;
        if (item.collectionFields.size() < 2 ||
            stricmp(item.collectionFields[0].Get(), cached->second.title.c_str()) != 0 ||
            stricmp(item.collectionFields[1].Get(), cached->second.assetPath.c_str()) != 0)
            return CollectionSaveError("committed definition title or asset changed; recreate the definition explicitly",
                item.collectionFields[0].Get());
        if (cached->second.equivalentDefinitionCount > 1)
        {
            if (checkedSharedKeys.count(cached->first)) continue;
            const auto group = ShadowSharedDiskDefinitions(cached->second.title);
            if (!ShadowCommittedSharedGroup(cached->second, group))
                return CollectionSaveError("shared committed definition group changed; repair explicitly", item.collectionFields[0].Get());
            for (auto* member : group) checkedSharedKeys.insert(PersistentGUIDToString(member->definitionGUID));
        }
        else for (auto& other : g_collectionList)
            if (&other != &item && !other.collectionFields.empty() &&
                stricmp(item.collectionFields[0].Get(), other.collectionFields[0].Get()) == 0)
                return CollectionSaveError("ambiguous committed template title", item.collectionFields[0].Get());
    }
    return true;
}

static bool BuildCollectionELERecords(std::vector<entitytype>& records,
    std::vector<CollectionELEWriteRow>& plan, int updateRow, int updateEntity,
    const std::set<std::string>* alreadyCommitted = nullptr)
{
    records.clear();
    records.resize(1); // ELE indices are one-based; slot zero is never written.
    plan.clear();
    std::vector<int> usedSources;
    bool foundUpdate = false;
    for (size_t row = 0; row < g_collectionList.size(); ++row)
    {
        auto& item = g_collectionList[row];
        if (item.collectionFields.empty()) continue;
        if (alreadyCommitted && alreadyCommitted->count(PersistentGUIDToString(item.definitionGUID))) continue;
        const char* title = item.collectionFields[0].Get();
        if (!*title || item.collectionFields.size() < 2)
            return CollectionSaveError("invalid title or profile field", title);
        const char* profile = item.collectionFields[1].Get();
        const bool metadataOnlyProfile = stricmp(profile, "none") == 0;
        const bool legacyProfile = metadataOnlyProfile || !*profile || stricmp(profile, "default") == 0;
        const bool update = updateRow >= 0 && row == static_cast<size_t>(updateRow);
        CollectionELEWriteRow entry;
        entry.key = PersistentGUIDToString(item.definitionGUID);
        entry.title = title;
        entry.physical = !legacyProfile;
        entry.explicitUpdate = update;
        if (update && legacyProfile)
            return CollectionSaveError("custom defaults require an explicit physical asset", title);
        auto cached = g_shadowTemplates.find(entry.key);
        // A uniquely resolved definition is required, even when there is no
        // live entity to inspect. Preserve exact bytes, including non-audit fields.
        int matchingTitles = 0;
        for (auto& other : g_collectionList)
            if (!other.collectionFields.empty() && stricmp(other.collectionFields[0].Get(), title) == 0)
                ++matchingTitles;
        if (!legacyProfile && matchingTitles != 1)
            return CollectionSaveError("ambiguous template title; previous files retained", title);
        if (!update && cached != g_shadowTemplates.end() && !cached->second.serializedRecord.empty())
        {
            if (cached->second.equivalentRecordCount != 1)
                return CollectionSaveError("equivalent saved copies require current-format preservation", title);
            entry.preserved = &cached->second.serializedRecord;
            plan.push_back(std::move(entry));
            continue;
        }
        // A metadata-only weapon has no physical settings to serialize yet.
        if (!update && MetadataOnlyWeapon(item)) continue;
        if (!legacyProfile && !update && g_shadowInitialDefinitions.count(entry.key) &&
            !g_shadowLegacyBootstrap)
            return CollectionSaveError("missing saved physical defaults; repair the collection item", title);
        const int e = update ? updateEntity : item.iEntityElementE;
        bool valid = e > 0 && e <= g.entityelementlist && e < t.entityelement.size();
        if (valid)
        {
            auto& source = t.entityelement[e];
            const int bank = source.bankindex;
            valid = source.maintype != 0 && bank > 0 && bank <= g.entidmaster &&
                bank < t.entitybank_s.size() && bank < t.entityprofile.size() &&
                stricmp(source.eleprof.name_s.Get(), title) == 0;
            if (valid)
            {
                if (!legacyProfile) valid = stricmp(t.entitybank_s[bank].Get(), profile) == 0;
                else if (item.iEntityID > 0) valid = item.iEntityID == bank;
            }
            // Weapon rows must refer to the weapon asset, never its NPC holder.
            if (valid && item.collectionFields.size() > 8 &&
                strnicmp(item.collectionFields[8].Get(), "weapon=", 7) == 0)
                valid = WeaponTemplateSourceMatches(item, source);
            // Explicit selection is verified independently of the mutable collection slot.
            if (valid && update)
                valid = !IsPersistentGUIDEmpty(source.persistentGUID) && source.staticflag == 0 &&
                    ShadowDefinition(source) == &item;
        }
        if (!valid)
        {
            if (metadataOnlyProfile && !update)
            {
                OutputDebugStringA("IG COLLECTION SAVE: skipped metadata-only definition\n");
                continue;
            }
            return CollectionSaveError("missing or invalid physical template; previous files retained", title);
        }
        if (matchingTitles != 1)
            return CollectionSaveError("ambiguous template title; previous files retained", title);
        for (int used : usedSources)
            if (used == e) return CollectionSaveError("duplicate template source; previous files retained", title);
        usedSources.push_back(e);
        records.push_back(t.entityelement[e]);
        // A weapon's physical collection record must be a single collectible.
        // This is a detached snapshot, not a change to the placed object.
        if (WeaponTemplateSourceMatches(item, records.back())) records.back().eleprof.iscollectable = 1;
        // Snapshot only; never alter the selected entity. Collection identity
        // is stored in TSV and the collection writer excludes instance GUIDs.
        if (update)
        {
            auto& copy = records.back();
            ShadowStripReferences(copy.eleprof);
            copy.creationOfGroupID = 0;
            foundUpdate = true;
        }
        plan.push_back(std::move(entry));
    }
    return updateRow < 0 || foundUpdate;
}

static std::vector<unsigned char> ReadCollectionStageBytes(const char* path)
{
    std::unique_ptr<FILE, decltype(&fclose)> file(fopen(path, "rb"), &fclose);
    if (!file || fseek(file.get(), 0, SEEK_END) != 0) throw std::runtime_error("cannot read staged ELE");
    const long length = ftell(file.get());
    if (length < 8 || length > 64L * 1024 * 1024 || fseek(file.get(), 0, SEEK_SET) != 0)
        throw std::runtime_error("invalid staged ELE length");
    std::vector<unsigned char> bytes(static_cast<size_t>(length));
    if (fread(bytes.data(), 1, bytes.size(), file.get()) != bytes.size() || ferror(file.get()) ||
        fgetc(file.get()) != EOF || ferror(file.get())) throw std::runtime_error("short/changed staged ELE");
    return bytes;
}


// Current-format normal saves retain the actual disk records, including orphaned
// and ambiguous rows. Only uniquely associated committed definitions may retire
// a record; new definitions cannot claim a historical title by accident.
// No implicit repair or GUID migration is performed here.
struct CurrentCollectionSaveBaseline
{
    std::vector<unsigned char> ele, tsv;
    std::vector<std::vector<unsigned char>> retained;
    std::set<std::string> initialDefinitions;
    size_t unresolvedRecords = 0, equivalentRedundantRecords = 0, sharedEquivalentRecords = 0;
};

static bool PrepareCurrentCollectionSave(const std::string& owner, bool includeELE,
    CurrentCollectionSaveBaseline& baseline, std::vector<entitytype>& records,
    std::vector<CollectionELEWriteRow>& plan)
{
    const std::string tsvPath = owner.substr(0, owner.size() - 3) + "tsv";
    baseline.ele = ReadCollectionStageBytes(owner.c_str());
    baseline.tsv = ReadCollectionStageBytes(tsvPath.c_str());
    const auto diskRecords = DecodeShadowELE342(baseline.ele);
    struct Definition { std::string title, profile, style; };
    auto ciLess = [](const std::string& a, const std::string& b) { return stricmp(a.c_str(), b.c_str()) < 0; };
    auto equal = [](const std::string& a, const std::string& b) { return stricmp(a.c_str(), b.c_str()) == 0; };
    auto physical = [&](const std::string& profile) { return !profile.empty() && !equal(profile, "none") && !equal(profile, "default"); };
    std::map<std::string, Definition> disk;
    std::map<std::string, std::vector<std::string>, decltype(ciLess)> titles(ciLess);
    std::map<std::string, size_t, decltype(ciLess)> recordCounts(ciLess);
    for (const auto& rec : diskRecords) ++recordCounts[rec.name_s];

    const std::string text(baseline.tsv.begin(), baseline.tsv.end());
    size_t offset = 0;
    std::vector<std::string> labels;
    int tc = -1, pc = -1, sc = -1, gc = -1;
    while (offset < text.size())
    {
        const size_t end = text.find('\n', offset);
        std::string line = text.substr(offset, end == std::string::npos ? end : end - offset);
        offset = end == std::string::npos ? text.size() : end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (line.find('\0') != std::string::npos || line.find('\r') != std::string::npos)
            return CollectionSaveError("invalid committed TSV line");
        auto fields = SplitItemTSVLine(line);
        if (labels.empty())
        {
            labels = std::move(fields);
            if (labels[0].compare(0, 3, "\xEF\xBB\xBF") == 0) labels[0].erase(0, 3);
            std::set<std::string, decltype(ciLess)> seen(ciLess);
            for (size_t i = 0; i < labels.size(); ++i)
            {
                if (labels[i].empty() || !seen.insert(labels[i]).second)
                    return CollectionSaveError("invalid committed TSV columns");
                if (equal(labels[i], "title")) tc = static_cast<int>(i);
                if (equal(labels[i], "profile")) pc = static_cast<int>(i);
                if (equal(labels[i], "style")) sc = static_cast<int>(i);
                if (equal(labels[i], RPG_DEFINITION_GUID_COLUMN)) gc = static_cast<int>(i);
            }
            if (tc < 0 || pc < 0 || sc < 0 || gc < 0)
                return CollectionSaveError("current collection save requires committed identities and binding columns");
            continue;
        }
        if (fields.size() != labels.size() || disk.size() >= 100000)
            return CollectionSaveError("invalid committed TSV row width or count");
        GUID guid{};
        if (!PersistentGUIDFromString(fields[gc], guid) || IsPersistentGUIDEmpty(guid))
            return CollectionSaveError("collection identity must be migrated before saving", fields[tc].c_str());
        const std::string key = PersistentGUIDToString(guid);
        if (!disk.emplace(key, Definition{fields[tc], fields[pc], fields[sc]}).second)
            return CollectionSaveError("duplicate committed collection identity", fields[tc].c_str());
        titles[fields[tc]].push_back(key);
    }
    if (labels.empty()) return CollectionSaveError("missing committed collection header");

    // A live row may change ordinary metadata, but not its saved binding. A
    // metadata-only weapon may acquire its first physical record through the
    // existing validated new-template path, only if no historical record exists.
    std::map<std::string, collectionItemType*> live;
    std::set<std::string> alreadyCommitted;
    std::map<std::string, size_t, decltype(ciLess)> liveTitles(ciLess);
    for (auto& item : g_collectionList)
    {
        if (item.collectionFields.empty()) continue;
        if (item.collectionFields.size() <= 8) return CollectionSaveError("incomplete collection binding");
        const std::string key = PersistentGUIDToString(item.definitionGUID);
        live.emplace(key, &item);
        ++liveTitles[item.collectionFields[0].Get()];
        if (!MetadataOnlyWeapon(item)) baseline.initialDefinitions.insert(key);
    }
    for (const auto& pair : live)
    {
        const auto& key = pair.first;
        auto& item = *pair.second;
        const std::string title = item.collectionFields[0].Get(), profile = item.collectionFields[1].Get(), style = item.collectionFields[8].Get();
        const auto old = disk.find(key);
        if (old == disk.end())
        {
            if (titles.count(title) || recordCounts.count(title) || liveTitles[title] != 1 ||
                g_shadowInitialDefinitions.count(key) ||
                (g_shadowTemplates.count(key) && !g_shadowTemplates.at(key).serializedRecord.empty()))
                return CollectionSaveError("new definition conflicts with historical collection data", title.c_str());
            if (!includeELE && physical(profile))
                return CollectionSaveError("new physical definition requires a paired collection save", title.c_str());
            continue;
        }
        const auto& d = old->second;
        const bool metadataOnlyEdit = equal(d.profile, "none") && equal(profile, "none") &&
            !recordCounts.count(d.title) && !recordCounts.count(title) && titles[d.title].size() == 1 &&
            liveTitles[title] == 1 && (equal(title, d.title) || !titles.count(title));
        if (metadataOnlyEdit) { alreadyCommitted.insert(key); continue; }
        if (!equal(title, d.title) || !equal(style, d.style))
            return CollectionSaveError("saved collection title or style changed; repair explicitly", title.c_str());
        if (!equal(profile, d.profile))
        {
            const bool promotion = includeELE && equal(d.profile, "none") &&
                strnicmp(d.style.c_str(), "weapon=", 7) == 0 && d.style.size() > 7 && physical(profile) &&
                titles[d.title].size() == 1 && liveTitles[title] == 1 && !recordCounts.count(title);
            if (!promotion) return CollectionSaveError("saved collection asset changed; repair explicitly", title.c_str());
            continue;
        }
        alreadyCommitted.insert(key);
    }

    // Retiring an unresolved definition is an explicit maintenance operation
    // (D6.3d), not an incidental consequence of a normal collection save.
    for (const auto& pair : disk)
    {
        if (live.count(pair.first)) continue;
        const auto& d = pair.second;
        const auto cached = g_shadowTemplates.find(pair.first);
        const size_t count = recordCounts.count(d.title) ? recordCounts.at(d.title) : 0;
        const bool resolved = physical(d.profile) && titles[d.title].size() == 1 && count == 1 &&
            cached != g_shadowTemplates.end() && !cached->second.serializedRecord.empty() &&
            equal(d.title, cached->second.title) && equal(d.profile, cached->second.assetPath);
        if (!resolved && (physical(d.profile) || count || titles[d.title].size() != 1 || !equal(d.profile, "none")))
            return CollectionSaveError("unresolved collection item removal requires explicit maintenance", d.title.c_str());
        if (!includeELE && resolved)
            return CollectionSaveError("physical collection removal requires a paired collection save", d.title.c_str());
    }

    // Match unique definitions to their exact committed bytes. An equivalent
    // group contributes one cache representative, never a writable association
    // for each copy. All redundant and unmatched records remain raw.
    baseline.retained.reserve(diskRecords.size());
    std::set<std::string> verifiedCacheKeys;
    std::vector<CollectionELEWriteRow> preserved;
    preserved.reserve(diskRecords.size());
    for (const auto& rec : diskRecords)
    {
        CollectionELEWriteRow row;
        bool redundant = false, shared = false;
        row.title = rec.name_s;
        const auto group = titles.find(rec.name_s);
        if (group != titles.end() && group->second.size() > 1)
        {
            const auto& keys = group->second;
            // Unresolved groups remain raw. A cached group must match every
            // committed GUID, binding and physical byte before any save.
            auto cached = g_shadowTemplates.find(keys.front());
            if (cached != g_shadowTemplates.end() && cached->second.equivalentDefinitionCount > 1)
            {
                const auto& saved = cached->second;
                if (saved.equivalentDefinitionCount != keys.size() ||
                    saved.equivalentRecordCount != recordCounts.at(rec.name_s) ||
                    saved.equivalentRecordCount != keys.size() ||
                    saved.serializedRecord.size() != rec.end - rec.begin ||
                    memcmp(saved.serializedRecord.data(), baseline.ele.data() + rec.begin, rec.end - rec.begin) != 0)
                    return CollectionSaveError("shared physical baseline changed; reload project", rec.name_s.c_str());
                if (!verifiedCacheKeys.count(keys.front()))
                {
                    for (const auto& key : keys)
                    {
                        const auto& d = disk.at(key);
                        const auto peer = g_shadowTemplates.find(key);
                        if (!live.count(key) || peer == g_shadowTemplates.end() ||
                            peer->second.equivalentDefinitionCount != keys.size() ||
                            peer->second.equivalentRecordCount != keys.size() ||
                            !equal(d.title, peer->second.title) ||
                            !ShadowSamePhysicalBinding(d.profile.c_str(), d.style.c_str(),
                                peer->second.assetPath.c_str(), peer->second.sharedStyle.c_str()) ||
                            !ShadowSamePhysicalBinding(d.profile.c_str(), d.style.c_str(),
                                saved.assetPath.c_str(), saved.sharedStyle.c_str()) ||
                            peer->second.serializedRecord != saved.serializedRecord)
                            return CollectionSaveError("shared committed definition changed; reload project", rec.name_s.c_str());
                        verifiedCacheKeys.insert(key);
                    }
                    row.key = keys.front();
                    row.sharedKeys = keys;
                    row.physical = true;
                    row.equivalentRecordCount = keys.size();
                }
                shared = true;
            }
        }
        else if (group != titles.end() && group->second.size() == 1)
        {
            const auto& key = group->second.front();
            const auto& d = disk.at(key);
            const auto cached = g_shadowTemplates.find(key);
            if (physical(d.profile) && cached != g_shadowTemplates.end() && !cached->second.serializedRecord.empty())
            {
                const auto& saved = cached->second;
                if (!equal(d.title, saved.title) || !equal(d.profile, saved.assetPath) ||
                    saved.equivalentDefinitionCount != 1 ||
                    saved.equivalentRecordCount != recordCounts.at(rec.name_s) ||
                    saved.serializedRecord.size() != rec.end - rec.begin ||
                    memcmp(saved.serializedRecord.data(), baseline.ele.data() + rec.begin, rec.end - rec.begin) != 0)
                    return CollectionSaveError("committed physical baseline changed; reload project", d.title.c_str());
                const bool representative = verifiedCacheKeys.insert(key).second;
                if (!live.count(key)) continue; // only unique explicit retirement passed preflight
                if (representative)
                {
                    row.key = key;
                    row.physical = true;
                    row.equivalentRecordCount = saved.equivalentRecordCount;
                }
                else redundant = true;
            }
        }
        if (shared) ++baseline.sharedEquivalentRecords;
        else if (redundant) ++baseline.equivalentRedundantRecords;
        else if (!row.physical) ++baseline.unresolvedRecords;
        baseline.retained.emplace_back(baseline.ele.begin() + rec.begin, baseline.ele.begin() + rec.end);
        row.preserved = &baseline.retained.back();
        preserved.push_back(std::move(row));
    }
    // A previously authoritative record must not silently disappear from the
    // on-disk baseline even if the current edit is unrelated.
    for (const auto& cached : g_shadowTemplates)
    {
        if (cached.second.serializedRecord.empty()) continue;
        if (!verifiedCacheKeys.count(cached.first))
            return CollectionSaveError("committed physical record no longer uniquely present; reload project", cached.second.title.c_str());
    }
    if (!includeELE) return true;
    if (!BuildCollectionELERecords(records, plan, -1, 0, &alreadyCommitted)) return false;
    preserved.insert(preserved.end(), plan.begin(), plan.end());
    plan.swap(preserved);
    return true;
}

// Read-only project audit. Use the committed TSV and ELE, not unsaved editor
// rows or level-local bank indices. A name association is not spawn validation.
struct LegacyRepairCandidate
{
    int row = -1, entity = 0;
    size_t recordIndex = 0; // original count is the append sentinel
    size_t profileOffset = 0;
    std::string key, title, oldProfile, newProfile, sourceGUID;
    bool relocated = false;
    // Nonempty only for a proven equivalent group of same-path placements.
    std::vector<std::string> equivalentSourceGUIDs;
    std::vector<unsigned char> equivalentRecord;
};

// Use exactly the existing detached-repair normalization, plus placement pose
// for groups. Scale, script parameters, physics, materials and other serialized
// defaults remain in the comparison. Do not infer equivalence from audit fields.
static void PrepareBatchRepairSnapshot(entitytype& copy, const char* title, bool equivalent)
{
    copy.eleprof.name_s = title;
    ShadowStripReferences(copy.eleprof);
    copy.creationOfGroupID = 0;
    if (equivalent)
    {
        copy.x = copy.y = copy.z = 0;
        copy.rx = copy.ry = copy.rz = 0;
        copy.quatmode = 0;
        copy.quatx = copy.quaty = copy.quatz = 0;
        copy.quatw = 1;
    }
}

static bool EncodeEquivalentPlacedRecord(entitytype& source, const char* title,
    std::vector<unsigned char>& result)
{
    // One detached record at a time bounds workspace memory. The serializer
    // already omits authored GUID and respawn/invulnerability placement policy.
    std::vector<entitytype> snapshot(1);
    snapshot.push_back(source);
    PrepareBatchRepairSnapshot(snapshot.back(), title, true);
    std::vector<unsigned char> encoded;
    if (!entity_encodecollectionelementsdata(snapshot, encoded)) return false;
    const auto decoded = DecodeShadowELE342(encoded);
    if (decoded.size() != 1 || decoded[0].maintype <= 0 ||
        decoded[0].bankindex != source.bankindex || decoded[0].name_s != title) return false;
    result.assign(encoded.begin() + decoded[0].begin, encoded.begin() + decoded[0].end);
    return true;
}

static bool SameConfirmedRepair(const LegacyRepairCandidate& a, const LegacyRepairCandidate& b)
{
    return a.row == b.row && a.entity == b.entity && a.recordIndex == b.recordIndex &&
        a.profileOffset == b.profileOffset && a.key == b.key && a.title == b.title &&
        a.oldProfile == b.oldProfile && a.newProfile == b.newProfile &&
        a.sourceGUID == b.sourceGUID && a.relocated == b.relocated &&
        a.equivalentSourceGUIDs == b.equivalentSourceGUIDs && a.equivalentRecord == b.equivalentRecord;
}

static bool AuditLegacyCollection(const std::string& owner, bool previewRepairs = false,
    int relocationRow = -1, int relocationEntity = 0,
    std::vector<LegacyRepairCandidate>* bulk = nullptr)
{
    bool eligibleRelocation = false;
    std::vector<LegacyRepairCandidate> discovered;
    if (bulk) bulk->clear();
    const auto log = [](const std::string& line) {
        OutputDebugStringA(("IG COLLECTION AUDIT: " + line + "\n").c_str());
    };
    try
    {
        log("BEGIN owner=" + owner);
        const std::string tsv = owner.substr(0, owner.size() - 3) + "tsv";
        std::unique_ptr<FILE, decltype(&fclose)> file(fopen(tsv.c_str(), "rb"), &fclose);
        if (!file || fseek(file.get(), 0, SEEK_END) != 0)
            throw std::runtime_error("cannot read committed TSV");
        const long length = ftell(file.get());
        if (length <= 0 || length > 64L * 1024 * 1024 || fseek(file.get(), 0, SEEK_SET) != 0)
            throw std::runtime_error("invalid TSV length");
        std::string line;
        if (!ReadItemTSVLine(file.get(), line)) throw std::runtime_error("missing TSV header");
        auto labels = SplitItemTSVLine(line);
        if (!labels.empty() && labels[0].compare(0, 3, "\xEF\xBB\xBF") == 0) labels[0].erase(0, 3);
        auto column = [&](const char* name) -> int {
            int index = -1;
            for (size_t i = 0; i < labels.size(); ++i)
                if (stricmp(labels[i].c_str(), name) == 0) {
                    if (index >= 0) throw std::runtime_error("duplicate TSV column");
                    index = static_cast<int>(i);
                }
            return index;
        };
        const int tc = column("title"), pc = column("profile"), gc = column(RPG_DEFINITION_GUID_COLUMN);
        const int sc = column("style");
        if (previewRepairs && sc < 0) throw std::runtime_error("missing TSV style column");
        if (tc < 0 || pc < 0) throw std::runtime_error("missing TSV title or profile column");
        struct Definition { std::string title, profile, guid, style; size_t profileOffset = 0; bool validGUID = false; };
        std::vector<Definition> definitions;
        auto ciLess = [](const std::string& a, const std::string& b) { return stricmp(a.c_str(), b.c_str()) < 0; };
        std::map<std::string, size_t, decltype(ciLess)> titleCounts(ciLess), guidCounts(ciLess);
        for (;;)
        {
            const long rowStart = ftell(file.get());
            if (rowStart < 0) throw std::runtime_error("cannot locate committed TSV row");
            if (!ReadItemTSVLine(file.get(), line)) break;
            if (line.empty()) continue;
            auto fields = SplitItemTSVLine(line);
            if (fields.size() != labels.size() || definitions.size() >= 100000)
                throw std::runtime_error("invalid TSV row width or count");
            Definition d;
            d.title = fields[tc]; d.profile = fields[pc];
            d.profileOffset = static_cast<size_t>(rowStart);
            for (int i = 0; i < pc; ++i) d.profileOffset += fields[i].size() + 1;
            if (sc >= 0) d.style = fields[sc];
            if (gc >= 0) d.guid = fields[gc];
            GUID guid{};
            d.validGUID = PersistentGUIDFromString(d.guid, guid) && !IsPersistentGUIDEmpty(guid);
            if (d.validGUID) { d.guid = PersistentGUIDToString(guid); ++guidCounts[d.guid]; }
            ++titleCounts[d.title];
            definitions.push_back(std::move(d));
        }
        if (ferror(file.get())) throw std::runtime_error("TSV read failed");
        file.reset();
        const auto diskBytes = ReadCollectionStageBytes(owner.c_str());
        const auto records = DecodeShadowELE342(diskBytes);
        // Preview only the active editor map. Hidden off-level collection
        // proxies are not evidence of authored settings. No entity or file writes.
        std::map<std::string, size_t> previewCounts;
        auto preview = [&](const Definition& d, const std::string& status, size_t recordCount, size_t recordIndex) {
            if (!previewRepairs || (status != "MISSING" && status != "UNSUPPORTED_DEFAULTS")) return;
            std::string outcome, detail;
            auto report = [&]() {
                ++previewCounts[outcome];
                log("REPAIR_PREVIEW " + outcome + " guid=" + d.guid + " title=" + d.title +
                    " reason=" + status + detail);
            };
            if (g_shadowReading || g_shadowLegacyBootstrap || Storyboard.project_readonly != 0 ||
                stricmp(owner.c_str(), g_shadowProjectFile.c_str()) != 0) {
                outcome = "BASELINE_UNAVAILABLE"; report(); return;
            }
            collectionItemType* item = nullptr;
            size_t liveTitles = 0, liveGUIDs = 0;
            for (auto& live : g_collectionList) {
                if (live.collectionFields.empty()) continue;
                if (stricmp(live.collectionFields[0].Get(), d.title.c_str()) == 0) ++liveTitles;
                if (PersistentGUIDToString(live.definitionGUID) == d.guid) { ++liveGUIDs; item = &live; }
            }
            if (liveTitles != 1 || liveGUIDs != 1 || !item || item->collectionFields.size() <= 8 ||
                stricmp(item->collectionFields[0].Get(), d.title.c_str()) != 0 ||
                stricmp(item->collectionFields[1].Get(), d.profile.c_str()) != 0 ||
                stricmp(item->collectionFields[8].Get(), d.style.c_str()) != 0) {
                outcome = "LIVE_METADATA_DIFFERS"; report(); return;
            }
            const auto cached = g_shadowTemplates.find(d.guid);
            if (recordCount == 1) {
                const auto& rec = records[recordIndex];
                if (cached == g_shadowTemplates.end() ||
                    cached->second.serializedRecord.size() != rec.end - rec.begin ||
                    memcmp(cached->second.serializedRecord.data(), diskBytes.data() + rec.begin, rec.end - rec.begin) != 0 ||
                    stricmp(cached->second.assetPath.c_str(), d.profile.c_str()) != 0) {
                    outcome = "UNTRUSTED_COMMITTED_RECORD"; report(); return;
                }
            } else if (cached != g_shadowTemplates.end() && !cached->second.serializedRecord.empty()) {
                outcome = "BASELINE_CHANGED"; report(); return;
            }
            const bool weapon = strnicmp(d.style.c_str(), "weapon=", 7) == 0;
            if (weapon) {
                size_t sameWeapon = 0;
                for (const auto& other : definitions)
                    if (stricmp(other.style.c_str(), d.style.c_str()) == 0) ++sameWeapon;
                size_t liveWeapon = 0;
                for (auto& other : g_collectionList)
                    if (other.collectionFields.size() > 8 && stricmp(other.collectionFields[8].Get(), d.style.c_str()) == 0) ++liveWeapon;
                if (sameWeapon != 1 || liveWeapon != 1 || d.style.size() <= 7) {
                    outcome = "AMBIGUOUS_WEAPON_IDENTITY"; report(); return;
                }
            }
            std::vector<int> candidates, relocatedWeapons;
            for (int e = 1; e <= g.entityelementlist && e < t.entityelement.size(); ++e) {
                auto& source = t.entityelement[e];
                const int bank = source.bankindex;
                if (!source.maintype || bank <= 0 || bank > g.entidmaster ||
                    bank >= t.entitybank_s.size() || bank >= t.entityprofile.size() ||
                    source.iWasSpawnedInGame > 0 || source.iIsSmarkobjectDummyObj || source.specialentityloadflag ||
                    (source.x == -99999 && source.y == -99999 && source.z == -99999)) continue;
                const bool samePath = stricmp(t.entitybank_s[bank].Get(), d.profile.c_str()) == 0;
                if (weapon) {
                    if (stricmp(t.entityprofile[bank].isweapon_s.Get(), d.style.c_str() + 7) != 0) continue;
                    if (samePath) candidates.push_back(e);
                    else relocatedWeapons.push_back(e);
                } else if (samePath && stricmp(source.eleprof.name_s.Get(), d.title.c_str()) == 0) {
                    candidates.push_back(e);
                }
            }
            // A relocated weapon is evidence for a possible explicit profile migration,
            // not a valid source for the currently committed path. Never write here.
            const bool relocated = weapon && candidates.empty() && !relocatedWeapons.empty();
            if (relocated) candidates.swap(relocatedWeapons);
            else if (!relocatedWeapons.empty()) {
                outcome = "MULTIPLE_PLACED_SOURCES";
                detail = " candidates=" + std::to_string(candidates.size() + relocatedWeapons.size());
                report(); return;
            }
            detail = " candidates=" + std::to_string(candidates.size());
            if (candidates.empty() || (relocated && candidates.size() != 1)) {
                outcome = candidates.empty() ? "NO_PLACED_SOURCE" : "MULTIPLE_PLACED_SOURCES";
                report(); return;
            }
            const bool equivalent = candidates.size() > 1;
            std::vector<std::string> equivalentGUIDs;
            std::vector<unsigned char> equivalentRecord;
            // Every matching placement must pass the same eligibility checks.
            // Never discard a conflicting or invalid candidate to manufacture
            // a unique/equivalent source. Relocations remain single-source only.
            for (int candidateEntity : candidates) {
                auto& source = t.entityelement[candidateEntity];
                const auto& asset = t.entityprofile[source.bankindex];
                auto& p = source.eleprof;
                const int collectible = weapon ? 1 : p.iscollectable;
                if (IsPersistentGUIDEmpty(source.persistentGUID) || source.staticflag ||
                    asset.ismarker || asset.isebe || asset.groupreference > 0 || asset.ischildofgroup || asset.ischaracter ||
                    !std::isfinite(source.x) || !std::isfinite(source.y) || !std::isfinite(source.z) ||
                    !std::isfinite(source.scalex) || !std::isfinite(source.scaley) || !std::isfinite(source.scalez) ||
                    source.scalex <= -100 || source.scaley <= -100 || source.scalez <= -100 || p.systemwide_lua ||
                    (collectible != 1 && collectible != 2) || (collectible == 2 && (p.quantity == 0 || p.quantity < -1)) ||
                    (weapon && !relocated && !WeaponTemplateSourceMatches(*item, source)) || (!weapon && ShadowDefinition(source) != item) ||
                    (equivalent && (source.iHasParentIndex > 0 || source.creationOfGroupID > 0 ||
                        (weapon && p.iscollectable != 1) || !ObjectExist(g.entitybankoffset + source.bankindex)))) {
                    outcome = "UNSUPPORTED_PLACED_SOURCE";
                    detail += " invalid_entity=" + std::to_string(candidateEntity);
                    report(); return;
                }
                size_t identities = 0;
                for (int i = 1; i <= g.entityelementlist && i < t.entityelement.size(); ++i)
                    if (t.entityelement[i].maintype && IsEqualGUID(t.entityelement[i].persistentGUID, source.persistentGUID)) ++identities;
                if (identities != 1) { outcome = "AMBIGUOUS_SOURCE_GUID"; report(); return; }
                if (!equivalent) continue;
                std::vector<unsigned char> encoded;
                if (!EncodeEquivalentPlacedRecord(source, d.title.c_str(), encoded)) {
                    outcome = "PLACED_SOURCE_ENCODING_FAILED"; report(); return;
                }
                if (equivalentGUIDs.empty()) equivalentRecord.swap(encoded);
                else if (equivalentRecord != encoded) {
                    outcome = "CONFLICTING_PLACED_DEFAULTS";
                    detail += " conflicting_entity=" + std::to_string(candidateEntity);
                    report(); return;
                }
                equivalentGUIDs.push_back(PersistentGUIDToString(source.persistentGUID));
            }
            const int e = candidates.front();
            auto& source = t.entityelement[e];
            auto& p = source.eleprof;
            const int collectible = weapon ? 1 : p.iscollectable;
            detail += " entity=" + std::to_string(e) + " source_guid=" + PersistentGUIDToString(source.persistentGUID) +
                " source_title=" + p.name_s.Get() + " collectable=" + std::to_string(collectible) +
                " quantity=" + std::to_string(p.quantity) + " global=" + std::to_string(p.isProjectGlobal) +
                " behavior=" + p.aimain_s.Get() +
                " source_asset=" + t.entitybank_s[source.bankindex].Get();
            // A matching gun identifier can prove the weapon association even
            // when the authored name differs. Future staging must normalize the
            // detached snapshot's title, never rename the actual entity.
            if (weapon && stricmp(p.name_s.Get(), d.title.c_str()) != 0) detail += " normalize_snapshot_title=1";
            if (relocated) {
                outcome = "RELOCATED_WEAPON_SOURCE";
                detail += " saved_asset=" + d.profile + " explicit_profile_migration_required=1";
                if (status == "MISSING" && recordCount == 0 && p.iscollectable == 1 &&
                    relocationRow >= 0 && relocationRow < g_collectionList.size() &&
                    item == &g_collectionList[relocationRow] && e == relocationEntity)
                    eligibleRelocation = true;
            } else if (equivalent) {
                outcome = recordCount ? "PROPOSE_EQUIVALENT_REPLACE" : "PROPOSE_EQUIVALENT_APPEND";
                detail += " normalized_record_bytes=" + std::to_string(equivalentRecord.size());
            } else outcome = recordCount ? "PROPOSE_REPLACE" : "PROPOSE_APPEND";
            // Automatic repair is stricter than the diagnostic preview: do not
            // promote noncollectible weapons or relocate an existing record.
            const bool batchEligible = (!relocated || (status == "MISSING" && recordCount == 0)) &&
                (!weapon || p.iscollectable == 1) && ObjectExist(g.entitybankoffset + source.bankindex);
            if (!batchEligible) detail += " batch_eligible=0";
            if (bulk && batchEligible) {
                LegacyRepairCandidate candidate;
                candidate.row = static_cast<int>(item - g_collectionList.data());
                candidate.entity = e;
                candidate.recordIndex = recordCount ? recordIndex : records.size();
                candidate.profileOffset = d.profileOffset;
                candidate.key = d.guid; candidate.title = d.title; candidate.oldProfile = d.profile;
                candidate.newProfile = relocated ? t.entitybank_s[source.bankindex].Get() : d.profile;
                candidate.relocated = relocated;
                candidate.sourceGUID = PersistentGUIDToString(source.persistentGUID);
                candidate.equivalentSourceGUIDs.swap(equivalentGUIDs);
                candidate.equivalentRecord.swap(equivalentRecord);
                discovered.push_back(std::move(candidate));
            }
            report();
        };
        std::map<std::string, std::vector<size_t>, decltype(ciLess)> byTitle(ciLess);
        for (size_t i = 0; i < records.size(); ++i) byTitle[records[i].name_s].push_back(i);
        std::map<std::string, std::vector<const Definition*>, decltype(ciLess)> definitionGroups(ciLess);
        for (const auto& d : definitions) definitionGroups[d.title].push_back(&d);
        std::set<std::string, decltype(ciLess)> sharedTitles(ciLess);
        for (const auto& group : definitionGroups)
        {
            const auto& members = group.second;
            const auto rec = byTitle.find(group.first);
            if (members.size() < 2 || group.first.empty() || rec == byTitle.end() ||
                rec->second.size() != members.size() || !ShadowEquivalentDiskGroup(diskBytes, records, rec->second)) continue;
            const auto& first = *members.front();
            bool valid = true;
            for (const auto* d : members)
                if (!d->validGUID || guidCounts[d->guid] != 1 ||
                    !ShadowSamePhysicalBinding(first.profile.c_str(), first.style.c_str(), d->profile.c_str(), d->style.c_str()))
                    valid = false;
            if (valid) sharedTitles.insert(group.first);
        }
        std::vector<bool> associated(records.size(), false);
        std::map<std::string, size_t> counts;
        for (const auto& d : definitions)
        {
            const auto it = byTitle.find(d.title);
            const size_t n = it == byTitle.end() ? 0 : it->second.size();
            const bool physical = !d.profile.empty() && stricmp(d.profile.c_str(), "none") != 0 &&
                stricmp(d.profile.c_str(), "default") != 0;
            std::string status, detail;
            if (d.title.empty() || !d.validGUID || guidCounts[d.guid] != 1) status = "INVALID_IDENTITY";
            else if (!physical) status = "NO_EXPLICIT_PHYSICAL_PROFILE";
            else if ((titleCounts[d.title] != 1 && !sharedTitles.count(d.title)) ||
                (titleCounts[d.title] == 1 && n > 1 && !ShadowEquivalentDiskGroup(diskBytes, records, it->second))) status = "AMBIGUOUS";
            else if (!n) status = "MISSING";
            else
            {
                const size_t i = it->second.front();
                const auto& r = records[i];
                if (r.maintype <= 0 || r.bankindex <= 0) status = "UNSUPPORTED_RECORD";
                else
                {
                    for (size_t index : it->second) associated[index] = true;
                    const bool unsupported = (r.iscollectable != 1 && r.iscollectable != 2) ||
                        (r.iscollectable == 2 && (r.quantity == 0 || r.quantity < -1));
                    // Redundant records are readable but cannot be replaced by
                    // the existing single-record repair transaction.
                    status = sharedTitles.count(d.title) ? (unsupported ? "SHARED_EQUIVALENT_UNSUPPORTED_DEFAULTS" :
                        "SHARED_EQUIVALENT_NEEDS_RUNTIME_VALIDATION") : n > 1 ? (unsupported ? "EQUIVALENT_UNSUPPORTED_DEFAULTS" :
                        "EQUIVALENT_NEEDS_RUNTIME_VALIDATION") : (unsupported ?
                        "UNSUPPORTED_DEFAULTS" : "ASSOCIATED_NEEDS_RUNTIME_VALIDATION");
                }
                detail = std::string(sharedTitles.count(d.title) ? " representative_record=" : " record=") + std::to_string(i + 1) + " collectable=" + std::to_string(r.iscollectable) +
                    " quantity=" + std::to_string(r.quantity) + " global=" + std::to_string(r.isProjectGlobal) +
                    " behavior=" + r.aimain_s;
            }
            ++counts[status];
            log(status + " guid=" + d.guid + " title=" + d.title + " asset=" + d.profile +
                " titles=" + std::to_string(titleCounts[d.title]) + " records=" + std::to_string(n) + detail);
            preview(d, status, n, n == 1 ? it->second.front() : 0);
        }
        size_t unassociated = 0;
        for (size_t i = 0; i < records.size(); ++i)
            if (!associated[i]) {
                ++unassociated;
                log("UNASSOCIATED_RECORD index=" + std::to_string(i + 1) + " title=" + records[i].name_s +
                    " collectable=" + std::to_string(records[i].iscollectable) + " behavior=" + records[i].aimain_s);
            }
        std::string summary = "END definitions=" + std::to_string(definitions.size()) +
            " physical_records=" + std::to_string(records.size()) + " unassociated_records=" + std::to_string(unassociated);
        for (const auto& c : counts) summary += " " + c.first + "=" + std::to_string(c.second);
        if (previewRepairs) {
            std::string result = "REPAIR_PREVIEW END scope=current_editor_map no_writes=1";
            for (const auto& count : previewCounts) result += " " + count.first + "=" + std::to_string(count.second);
            log(result);
        }
        log(summary);
        if (bulk) { bulk->swap(discovered); return true; }
        return eligibleRelocation;
    }
    catch (const std::exception& e) { log(std::string("FAILED: ") + e.what()); }
    catch (...) { log("FAILED: unexpected audit exception"); }
    return false;
}

// The existing checked writer encodes the selected/new/legacy rows. Merge
// those complete v342 records with committed bytes and validate the final file
// BEFORE the existing paired publisher touches either destination.
static bool AssembleCollectionELE(const char* stage, std::vector<entitytype>& records,
    const std::vector<CollectionELEWriteRow>& plan, ShadowTemplateMap& prepared)
{
    try
    {
        std::vector<unsigned char> generated;
        std::vector<ShadowDiskRecord> decoded;
        if (records.size() > 1)
        {
            if (!entity_writecollectionelementsdata(stage, records)) return false;
            generated = ReadCollectionStageBytes(stage);
            decoded = DecodeShadowELE342(generated);
            if (decoded.size() != records.size() - 1) return false;
        }
        if (plan.size() > 100000) return false;
        const int header[2] = {342, static_cast<int>(plan.size())};
        const auto* headerBytes = reinterpret_cast<const unsigned char*>(header);
        std::vector<unsigned char> assembled(headerBytes, headerBytes + sizeof(header));
        size_t next = 0;
        for (const auto& row : plan)
        {
            const unsigned char* first;
            size_t size;
            if (row.preserved)
            {
                first = row.preserved->data(); size = row.preserved->size();
            }
            else
            {
                if (next >= decoded.size()) return false;
                const auto& rec = decoded[next++];
                if (stricmp(rec.name_s.c_str(), row.title.c_str()) != 0) return false;
                first = generated.data() + rec.begin; size = rec.end - rec.begin;
            }
            if (size > 64u * 1024 * 1024 - assembled.size()) return false;
            assembled.insert(assembled.end(), first, first + size);
        }
        if (next != decoded.size()) return false;
        auto finalRecords = DecodeShadowELE342(assembled);
        if (finalRecords.size() != plan.size()) return false;
        for (size_t i = 0; i < plan.size(); ++i)
        {
            const auto& row = plan[i]; const auto& rec = finalRecords[i];
            if (stricmp(row.title.c_str(), rec.name_s.c_str()) != 0) return false;
            if (!row.physical) continue;
            if (!row.sharedKeys.empty())
            {
                if (row.explicitUpdate || !row.preserved || row.sharedKeys.size() != row.equivalentRecordCount) return false;
                auto saved = g_shadowTemplates.find(row.key);
                const auto group = ShadowSharedDiskDefinitions(rec.name_s);
                if (saved == g_shadowTemplates.end() || !ShadowCommittedSharedGroup(saved->second, group)) return false;
                std::set<std::string> keys(row.sharedKeys.begin(), row.sharedKeys.end());
                if (keys.size() != group.size() || !keys.count(row.key)) return false;
                size_t physicalCount = 0;
                for (const auto& copy : finalRecords)
                    if (stricmp(copy.name_s.c_str(), rec.name_s.c_str()) == 0)
                    {
                        ++physicalCount;
                        if (!ShadowRecordBytesEqual(assembled, rec, copy)) return false;
                    }
                if (physicalCount != row.equivalentRecordCount ||
                    saved->second.serializedRecord.size() != rec.end - rec.begin ||
                    memcmp(saved->second.serializedRecord.data(), assembled.data() + rec.begin, rec.end - rec.begin) != 0) return false;
                for (auto* item : group)
                {
                    const auto key = PersistentGUIDToString(item->definitionGUID);
                    if (!keys.count(key)) return false;
                    ShadowCollectionTemplate entry;
                    entry.title = item->collectionFields[0].Get();
                    entry.assetPath = item->collectionFields[1].Get();
                    entry.audit = rec;
                    entry.serializedRecord = saved->second.serializedRecord;
                    entry.equivalentRecordCount = row.equivalentRecordCount;
                    entry.equivalentDefinitionCount = group.size();
                    entry.sharedStyle = item->collectionFields[8].Get();
                    entry.provenance = "retained committed shared equivalent ELE";
                    if (!prepared.emplace(key, std::move(entry)).second) return false;
                }
                continue;
            }
            auto* item = ShadowDiskDefinition(rec);
            if (!item || PersistentGUIDToString(item->definitionGUID) != row.key) return false;
            ShadowCollectionTemplate entry;
            entry.title = item->collectionFields[0].Get();
            entry.assetPath = item->collectionFields[1].Get();
            entry.audit = rec;
            entry.serializedRecord.assign(assembled.begin() + rec.begin, assembled.begin() + rec.end);
            entry.equivalentRecordCount = row.equivalentRecordCount;
            entry.provenance = row.explicitUpdate ? "explicit custom defaults" :
                (row.preserved ? "retained committed ELE" : "first successful collection save");
            if (!prepared.emplace(row.key, std::move(entry)).second) return false;
        }
        // No allocations or decoding remain after the paired publication.
        HANDLE file = CreateFileA(stage, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file == INVALID_HANDLE_VALUE) return false;
        DWORD written = 0;
        bool ok = WriteFile(file, assembled.data(), static_cast<DWORD>(assembled.size()), &written, NULL) != FALSE &&
            written == assembled.size();
        if (ok && !FlushFileBuffers(file)) ok = false;
        if (!CloseHandle(file)) ok = false;
        return ok;
    }
    catch (const std::exception& error)
    {
        OutputDebugStringA("IG COLLECTION SAVE: staging rejected: ");
        OutputDebugStringA(error.what()); OutputDebugStringA("\n");
        return false;
    }
    catch (...) { return false; }
}

// Stage both files first. If replacing the TSV fails after publishing the ELE,
// restore the old ELE. The rollback copy is deliberately retained if recovery
// fails. This protects ordinary write/rename errors, not process/power loss
// between two filesystem operations (a future transaction format would do that).
static bool PublishCollectionFiles(const char* tsvPath, const char* tsvStage,
    const char* elePath, const char* eleStage)
{
    const DWORD flags = MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH;
    if (!elePath)
    {
        if (!MoveFileExA(tsvStage, tsvPath, flags))
            return CollectionSaveError("TSV replacement failed");
        return true;
    }
    std::string rollback = std::string(elePath) + ".ig-rollback";
    DWORD attrs = GetFileAttributesA(rollback.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES || GetLastError() != ERROR_FILE_NOT_FOUND)
        return CollectionSaveError("rollback file exists or cannot be checked; inspect before retrying");
    attrs = GetFileAttributesA(elePath);
    const bool hadELE = attrs != INVALID_FILE_ATTRIBUTES;
    if (!hadELE && GetLastError() != ERROR_FILE_NOT_FOUND)
        return CollectionSaveError("cannot check existing ELE");
    if (hadELE && !CopyFileA(elePath, rollback.c_str(), TRUE))
        return CollectionSaveError("cannot protect previous ELE");
    if (!MoveFileExA(eleStage, elePath, flags))
    {
        if (hadELE && !DeleteFileA(rollback.c_str()))
            CollectionSaveError("could not remove unused rollback copy");
        return CollectionSaveError("ELE replacement failed; TSV unchanged");
    }
    if (!MoveFileExA(tsvStage, tsvPath, flags))
    {
        const bool restored = hadELE ? MoveFileExA(rollback.c_str(), elePath, flags) != FALSE
                                      : DeleteFileA(elePath) != FALSE;
        if (!restored)
            return CollectionSaveError("TSV replacement AND ELE rollback failed; manual recovery required");
        return CollectionSaveError("TSV replacement failed; previous ELE restored");
    }
    if (hadELE && !DeleteFileA(rollback.c_str()))
        CollectionSaveError("files saved, but rollback copy remains; inspect before next save");
    return true;
}

// Shared full-record validation for isolated and batch repairs.
static bool ValidateRepairedCollectionRecord(ShadowCollectionTemplate& next, int bank,
    const char* title, int selectedCollectable, entitytype& verified)
{
    if (!entity_decode_committed_collection_record(next.serializedRecord, bank, verified))
        return CollectionSaveError("repaired record cannot be decoded", title);
    auto& p = verified.eleprof;
    if (p.iscollectable != selectedCollectable || p.iscollectable != next.audit.iscollectable ||
        p.quantity != next.audit.quantity || p.isProjectGlobal != next.audit.isProjectGlobal ||
        p.physics != next.audit.physics || p.strength != next.audit.strength ||
        stricmp(p.name_s.Get(), title) != 0 || (p.iscollectable != 1 && p.iscollectable != 2) ||
        p.systemwide_lua || verified.staticflag || !std::isfinite(verified.scalex) ||
        !std::isfinite(verified.scaley) || !std::isfinite(verified.scalez) ||
        verified.scalex <= -100 || verified.scaley <= -100 || verified.scalez <= -100 ||
        (p.iscollectable == 2 && (p.quantity == 0 || p.quantity < -1)))
        return CollectionSaveError("selected physical defaults are unsupported", title);
    return true;
}

// Repair one already-published definition without rewriting the rest of a legacy
// collection. Keep every unrelated v342 record, including unresolved records,
// byte-for-byte. A confirmed missing weapon relocation additionally stages
// exactly one TSV profile field and uses the existing paired publisher.
static bool RepairCollectionDefaultsInPlace(const std::string& owner, int row, int e,
    bool relocateWeapon = false)
{
    if (row < 0 || row >= g_collectionList.size() || g_shadowReading ||
        Storyboard.project_readonly != 0 || g_shadowLegacyBootstrap || owner.empty() ||
        stricmp(owner.c_str(), g_shadowProjectFile.c_str()) != 0 ||
        stricmp(owner.c_str(), ShadowProjectFile(Storyboard.gamename).c_str()) != 0)
        return CollectionSaveError("repair requires active writable project");
    auto& item = g_collectionList[row];
    if (item.collectionFields.size() < 2) return CollectionSaveError("invalid selected definition");
    const char* title = item.collectionFields[0].Get();
    if (e <= 0 || e > g.entityelementlist || e >= t.entityelement.size())
        return CollectionSaveError("invalid selected entity", title);
    auto& source = t.entityelement[e];
    if ((!relocateWeapon && ShadowDefinition(source) != &item) ||
        IsPersistentGUIDEmpty(source.persistentGUID) || source.staticflag)
        return CollectionSaveError("selected entity does not uniquely match definition", title);
    const int bank = source.bankindex;
    if (bank <= 0 || bank > g.entidmaster || bank >= t.entitybank_s.size() || bank >= t.entityprofile.size())
        return CollectionSaveError("selected asset is not loaded", title);
    auto& asset = t.entityprofile[bank];
    if (asset.ismarker || asset.isebe || asset.groupreference > 0 || asset.ischildofgroup || asset.ischaracter)
        return CollectionSaveError("unsupported selected asset", title);
    const bool weapon = item.collectionFields.size() > 8 &&
        strnicmp(item.collectionFields[8].Get(), "weapon=", 7) == 0;
    if (weapon && !relocateWeapon && !WeaponTemplateSourceMatches(item, source))
        return CollectionSaveError("selected weapon does not match definition", title);
    const std::string newProfile = relocateWeapon ? t.entitybank_s[bank].Get() : "";
    const std::string oldProfile = item.collectionFields[1].Get();
    const std::string key = PersistentGUIDToString(item.definitionGUID);
    const std::string tsv = owner.substr(0, owner.size() - 3) + "tsv";
    // Capture both baselines before re-running the read-only eligibility audit.
    // No live field is changed until both staged files have been published.
    const auto originalTSV = relocateWeapon ? ReadCollectionStageBytes(tsv.c_str()) : std::vector<unsigned char>{};
    const auto original = ReadCollectionStageBytes(owner.c_str());
    if (relocateWeapon && (!weapon || !IsValidItemTSVField(newProfile) || newProfile.empty() ||
        stricmp(newProfile.c_str(), oldProfile.c_str()) == 0 ||
        stricmp(asset.isweapon_s.Get(), item.collectionFields[8].Get() + 7) != 0 ||
        !ObjectExist(g.entitybankoffset + bank) ||
        !AuditLegacyCollection(owner, true, row, e)))
        return CollectionSaveError("relocation requires one eligible authored weapon with missing defaults", title);
    // Check the actual published metadata, not an unsaved editor row or an
    // implicit title-only reassignment. Preserve all other TSV bytes.
    std::unique_ptr<FILE, decltype(&fclose)> file(fopen(tsv.c_str(), "rb"), &fclose);
    std::string line;
    if (!file || !ReadItemTSVLine(file.get(), line))
        return CollectionSaveError("cannot read committed TSV", title);
    auto labels = SplitItemTSVLine(line);
    if (!labels.empty() && labels[0].compare(0, 3, "\xEF\xBB\xBF") == 0) labels[0].erase(0, 3);
    auto column = [&](const char* name) -> int {
        int found = -1;
        for (size_t i = 0; i < labels.size(); ++i)
            if (stricmp(labels[i].c_str(), name) == 0) {
                if (found >= 0) return -1;
                found = static_cast<int>(i);
            }
        return found;
    };
    int tc = column("title"), pc = column("profile"), gc = column(RPG_DEFINITION_GUID_COLUMN);
    const int sc = column("style");
    if (tc < 0 || pc < 0 || gc < 0 || (relocateWeapon && sc < 0))
        return CollectionSaveError("invalid committed TSV header", title);
    size_t titles = 0, guids = 0, matches = 0, styles = 0, profileOffset = 0;
    for (;;) {
        const long rowStart = ftell(file.get());
        if (rowStart < 0) return CollectionSaveError("cannot locate committed TSV row", title);
        if (!ReadItemTSVLine(file.get(), line)) break;
        if (line.empty()) continue;
        auto fields = SplitItemTSVLine(line);
        if (tc >= fields.size() || pc >= fields.size() || gc >= fields.size())
            return CollectionSaveError("incomplete committed TSV row", title);
        const bool sameTitle = stricmp(fields[tc].c_str(), title) == 0;
        const bool sameGUID = stricmp(fields[gc].c_str(), key.c_str()) == 0;
        if (sameTitle) ++titles;
        if (sameGUID) ++guids;
        if (relocateWeapon && fields.size() != labels.size())
            return CollectionSaveError("invalid committed TSV row width", title);
        const bool sameStyle = relocateWeapon && stricmp(fields[sc].c_str(), item.collectionFields[8].Get()) == 0;
        if (sameStyle) ++styles;
        if (sameTitle && sameGUID && stricmp(fields[pc].c_str(), oldProfile.c_str()) == 0 &&
            (!relocateWeapon || (sameStyle && fields[pc] == oldProfile))) {
            ++matches;
            profileOffset = static_cast<size_t>(rowStart);
            for (int i = 0; i < pc; ++i) profileOffset += fields[i].size() + 1;
        }
    }
    if (ferror(file.get()) || titles != 1 || guids != 1 || matches != 1 || (relocateWeapon && styles != 1))
        return CollectionSaveError("selected definition is not uniquely committed in TSV", title);
    file.reset();
    std::vector<unsigned char> revisedTSV;
    // Prepare live and master metadata copies in advance, so no allocation is
    // required to update the in-memory profile after successful publication.
    std::vector<cstr> liveFields, masterFields;
    collectionItemType* master = nullptr;
    if (relocateWeapon) {
        if (profileOffset > originalTSV.size() || oldProfile.size() > originalTSV.size() - profileOffset ||
            memcmp(originalTSV.data() + profileOffset, oldProfile.data(), oldProfile.size()) != 0)
            return CollectionSaveError("committed TSV profile changed during repair", title);
        revisedTSV = originalTSV;
        revisedTSV.erase(revisedTSV.begin() + profileOffset, revisedTSV.begin() + profileOffset + oldProfile.size());
        revisedTSV.insert(revisedTSV.begin() + profileOffset, newProfile.begin(), newProfile.end());
        for (auto& candidate : g_collectionMasterList) {
            if (!IsEqualGUID(candidate.definitionGUID, item.definitionGUID)) continue;
            if (master || candidate.collectionFields.size() <= 8 ||
                stricmp(candidate.collectionFields[0].Get(), title) != 0 ||
                stricmp(candidate.collectionFields[1].Get(), oldProfile.c_str()) != 0 ||
                stricmp(candidate.collectionFields[8].Get(), item.collectionFields[8].Get()) != 0)
                return CollectionSaveError("master definition differs; reload project", title);
            master = &candidate;
        }
        if (!master) return CollectionSaveError("missing master definition; reload project", title);
        liveFields = item.collectionFields; masterFields = master->collectionFields;
        liveFields[1] = newProfile.c_str(); masterFields[1] = newProfile.c_str();
    }

    const auto decoded = DecodeShadowELE342(original);
    size_t matchingRecords = 0;
    for (const auto& rec : decoded)
        if (stricmp(rec.name_s.c_str(), title) == 0) ++matchingRecords;
    if (matchingRecords > 1 || (relocateWeapon && matchingRecords != 0))
        return CollectionSaveError("ambiguous or existing legacy records require explicit migration", title);
    const auto cached = g_shadowTemplates.find(key);
    if (matchingRecords == 1 && (cached == g_shadowTemplates.end() || cached->second.serializedRecord.empty()))
        return CollectionSaveError("existing physical record has no trusted association", title);
    if (!matchingRecords && cached != g_shadowTemplates.end() && !cached->second.serializedRecord.empty())
        return CollectionSaveError("committed physical record changed on disk; reload project", title);

    std::vector<entitytype> records(1);
    records.push_back(source);
    auto& copy = records.back();
    if (weapon) copy.eleprof.iscollectable = 1;
    if (relocateWeapon) copy.eleprof.name_s = title;
    const int selectedCollectable = copy.eleprof.iscollectable;
    ShadowStripReferences(copy.eleprof);
    copy.creationOfGroupID = 0;
    std::vector<std::vector<unsigned char>> retained;
    retained.reserve(decoded.size()); // plan pointers remain stable
    std::vector<CollectionELEWriteRow> plan;
    plan.reserve(decoded.size() + 1);
    auto addRepair = [&]() {
        CollectionELEWriteRow entry;
        entry.key = key; entry.title = title;
        entry.physical = true; entry.explicitUpdate = true;
        plan.push_back(std::move(entry));
    };
    for (const auto& rec : decoded) {
        if (stricmp(rec.name_s.c_str(), title) == 0) {
            if (cached->second.serializedRecord.size() != rec.end - rec.begin ||
                memcmp(cached->second.serializedRecord.data(), original.data() + rec.begin, rec.end - rec.begin) != 0)
                return CollectionSaveError("committed physical record changed on disk; reload project", title);
            addRepair();
        } else {
            retained.emplace_back(original.begin() + rec.begin, original.begin() + rec.end);
            CollectionELEWriteRow entry;
            entry.title = rec.name_s; entry.preserved = &retained.back();
            plan.push_back(std::move(entry)); // deliberately opaque, never bind by guessing
        }
    }
    if (!matchingRecords) addRepair();
    const std::string stage = owner + ".ig-repair-stage";
    const std::string rollback = owner + ".ig-rollback";
    if (stage.size() >= MAX_PATH || rollback.size() >= MAX_PATH ||
        GetFileAttributesA(stage.c_str()) != INVALID_FILE_ATTRIBUTES || GetLastError() != ERROR_FILE_NOT_FOUND ||
        GetFileAttributesA(rollback.c_str()) != INVALID_FILE_ATTRIBUTES || GetLastError() != ERROR_FILE_NOT_FOUND)
        return CollectionSaveError("repair staging or rollback path already exists or cannot be checked", title);
    struct StageCleanup { const std::string& path; ~StageCleanup() { DeleteFileA(path.c_str()); } } cleanup{stage};
    ShadowTemplateMap prepared;
    if (!AssembleCollectionELE(stage.c_str(), records, plan, prepared) || prepared.size() != 1 || !prepared.count(key))
        return CollectionSaveError("single-definition assembly failed", title);
    auto& next = prepared.find(key)->second;
    entitytype verified;
    if (!ValidateRepairedCollectionRecord(next, bank, title, selectedCollectable, verified)) return false;
    auto& p = verified.eleprof;
    if (ReadCollectionStageBytes(owner.c_str()) != original)
        return CollectionSaveError("collection changed during repair; reload project", title);
    if (relocateWeapon) {
        if (stricmp(p.aimain_s.Get(), source.eleprof.aimain_s.Get()) != 0 ||
            p.quantity != source.eleprof.quantity || p.isProjectGlobal != source.eleprof.isProjectGlobal)
            return CollectionSaveError("relocated snapshot differs from authored settings", title);
        const auto stagedELE = ReadCollectionStageBytes(stage.c_str());
        const auto stagedRecords = DecodeShadowELE342(stagedELE);
        if (stagedRecords.size() != decoded.size() + 1)
            return CollectionSaveError("relocated staging count mismatch", title);
        for (size_t i = 0; i < decoded.size(); ++i) {
            const auto& before = decoded[i]; const auto& after = stagedRecords[i];
            if (before.end - before.begin != after.end - after.begin ||
                memcmp(original.data() + before.begin, stagedELE.data() + after.begin, before.end - before.begin) != 0)
                return CollectionSaveError("unrelated ELE record changed", title);
        }
        next.assetPath = newProfile;
        next.provenance = "explicit relocated weapon repair";
        const std::string tsvStage = tsv + ".ig-repair-stage";
        const std::string eleBackup = owner + ".ig-before-" + key;
        const std::string tsvBackup = tsv + ".ig-before-" + key;
        if (tsvStage.size() >= MAX_PATH || eleBackup.size() >= MAX_PATH || tsvBackup.size() >= MAX_PATH)
            return CollectionSaveError("migration staging or backup path too long", title);
        HANDLE handle = CreateFileA(tsvStage.c_str(), GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (handle == INVALID_HANDLE_VALUE) return CollectionSaveError("cannot create migration TSV stage", title);
        StageCleanup cleanTSV{tsvStage};
        DWORD written = 0;
        bool ok = WriteFile(handle, revisedTSV.data(), static_cast<DWORD>(revisedTSV.size()), &written, NULL) != FALSE &&
            written == revisedTSV.size();
        if (ok && !FlushFileBuffers(handle)) ok = false;
        if (!CloseHandle(handle)) ok = false;
        if (!ok || ReadCollectionStageBytes(tsvStage.c_str()) != revisedTSV ||
            ReadCollectionStageBytes(tsv.c_str()) != originalTSV || ReadCollectionStageBytes(owner.c_str()) != original)
            return CollectionSaveError("migration staging failed or collection changed on disk", title);
        // Keep explicit pre-migration backups; never overwrite a previous one.
        if (!CopyFileA(owner.c_str(), eleBackup.c_str(), TRUE))
            return CollectionSaveError("cannot protect original migration ELE", title);
        if (!CopyFileA(tsv.c_str(), tsvBackup.c_str(), TRUE)) {
            DeleteFileA(eleBackup.c_str());
            return CollectionSaveError("cannot protect original migration TSV", title);
        }
        if (ReadCollectionStageBytes(eleBackup.c_str()) != original ||
            ReadCollectionStageBytes(tsvBackup.c_str()) != originalTSV ||
            ReadCollectionStageBytes(owner.c_str()) != original || ReadCollectionStageBytes(tsv.c_str()) != originalTSV)
            return CollectionSaveError("migration backups or baselines changed; inspect before retry", title);
        // Allocate the cache slot before publication, then use the existing
        // paired publisher with ordinary rename-failure rollback.
        auto inserted = g_shadowTemplates.emplace(key, ShadowCollectionTemplate{});
        if (!PublishCollectionFiles(tsv.c_str(), tsvStage.c_str(), owner.c_str(), stage.c_str())) {
            if (inserted.second) g_shadowTemplates.erase(inserted.first);
            return CollectionSaveError("migration publication failed; inspect rollback and backups", title);
        }
        item.collectionFields.swap(liveFields);
        master->collectionFields.swap(masterFields);
        item.iEntityID = bank; item.iEntityElementE = 0;
        std::swap(inserted.first->second, next);
        OutputDebugStringA("IG COLLECTION MIGRATION: relocated weapon committed; existing identity and unrelated records retained\n");
        return true;
    }
    // Allocate the cache slot before publication; remove it if replacement fails.
    auto inserted = g_shadowTemplates.emplace(key, ShadowCollectionTemplate{});
    if (!MoveFileExA(stage.c_str(), owner.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        if (inserted.second) g_shadowTemplates.erase(inserted.first);
        return CollectionSaveError("single-definition ELE replacement failed", title);
    }
    std::swap(inserted.first->second, next);
    OutputDebugStringA("IG COLLECTION DEFAULTS: isolated explicit update committed; unrelated records and TSV retained\n");
    return true;
}

// Reuse the read-only discovery, checked ELE assembler and paired publisher.
// The plan is scoped to the active map; no level loads or live entity edits.
static bool RepairLegacyCollectionBatch(const std::string& owner)
{
    if (g_shadowReading || g_shadowLegacyBootstrap || Storyboard.project_readonly != 0 || owner.empty() ||
        stricmp(owner.c_str(), g_shadowProjectFile.c_str()) != 0 ||
        stricmp(owner.c_str(), ShadowProjectFile(Storyboard.gamename).c_str()) != 0)
        return CollectionSaveError("batch repair requires active writable project");
    const std::string tsv = owner.substr(0, owner.size() - 3) + "tsv";
    const auto original = ReadCollectionStageBytes(owner.c_str());
    const auto originalTSV = ReadCollectionStageBytes(tsv.c_str());
    const auto decoded = DecodeShadowELE342(original);
    std::vector<LegacyRepairCandidate> candidates;
    if (!AuditLegacyCollection(owner, true, -1, 0, &candidates) ||
        ReadCollectionStageBytes(owner.c_str()) != original || ReadCollectionStageBytes(tsv.c_str()) != originalTSV)
        return CollectionSaveError("batch discovery failed or baseline changed");
    if (candidates.empty()) {
        OutputDebugStringA("IG COLLECTION BATCH: NO_CHANGES eligible=0\n");
        MessageBoxA(NULL, "No eligible repairs in this map. Unresolved entries were left unchanged.",
            "Collection repair", MB_OK | MB_ICONINFORMATION);
        return true;
    }
    size_t appended = 0, replaced = 0, relocated = 0, equivalent = 0;
    std::set<int> usedSources, usedRows;
    std::set<std::string> usedKeys, usedSourceGUIDs;
    // One candidate per original record; appended records are ordered by TSV.
    std::map<size_t, size_t> replacements;
    std::vector<size_t> appends;
    for (size_t i = 0; i < candidates.size(); ++i) {
        const auto& c = candidates[i];
        if (!usedSources.insert(c.entity).second || !usedRows.insert(c.row).second || !usedKeys.insert(c.key).second)
            return CollectionSaveError("batch contains conflicting source or definition", c.title.c_str());
        // A non-representative member may not also be a source for another
        // definition in this batch (including a title/weapon overlap).
        if (c.equivalentSourceGUIDs.empty()) {
            if (!usedSourceGUIDs.insert(c.sourceGUID).second)
                return CollectionSaveError("batch contains reused source identity", c.title.c_str());
        } else {
            for (const auto& guid : c.equivalentSourceGUIDs)
                if (!usedSourceGUIDs.insert(guid).second)
                    return CollectionSaveError("batch contains reused equivalent source identity", c.title.c_str());
        }
        if (c.recordIndex == decoded.size()) { appends.push_back(i); ++appended; }
        else if (c.recordIndex < decoded.size() && !c.relocated && replacements.emplace(c.recordIndex, i).second) ++replaced;
        else return CollectionSaveError("batch contains conflicting record", c.title.c_str());
        if (c.relocated) ++relocated;
        if (!c.equivalentSourceGUIDs.empty()) ++equivalent;
    }
    const std::string prompt = "Repair " + std::to_string(candidates.size()) + " eligible definitions in this map?\n\n" +
        "Append defaults: " + std::to_string(appended) + "\nReplace defaults: " + std::to_string(replaced) +
        "\nRelink weapon assets (included in appends): " + std::to_string(relocated) +
        "\nIdentical placed defaults (included above): " + std::to_string(equivalent) +
        "\n\nExisting identities and unresolved records are retained. Backups will be created. See DebugView for the preview.";
    if (MessageBoxA(NULL, prompt.c_str(), "Repair eligible collection defaults", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
        OutputDebugStringA("IG COLLECTION BATCH: CANCELLED no_writes=1\n");
        return true;
    }
    if (g_shadowReading || Storyboard.project_readonly != 0 ||
        stricmp(owner.c_str(), g_shadowProjectFile.c_str()) != 0 ||
        stricmp(owner.c_str(), ShadowProjectFile(Storyboard.gamename).c_str()) != 0 ||
        ReadCollectionStageBytes(owner.c_str()) != original || ReadCollectionStageBytes(tsv.c_str()) != originalTSV)
        return CollectionSaveError("batch baseline changed after confirmation");
    if (equivalent)
    {
        // Recheck the complete candidate membership and exact normalized bytes
        // after confirmation, not just the chosen representative's GUID.
        std::vector<LegacyRepairCandidate> confirmed;
        if (!AuditLegacyCollection(owner, true, -1, 0, &confirmed) ||
            confirmed.size() != candidates.size() ||
            ReadCollectionStageBytes(owner.c_str()) != original || ReadCollectionStageBytes(tsv.c_str()) != originalTSV)
            return CollectionSaveError("equivalent placed-source plan changed after confirmation");
        for (size_t i = 0; i < candidates.size(); ++i)
            if (!SameConfirmedRepair(candidates[i], confirmed[i]))
                return CollectionSaveError("equivalent placed-source plan changed after confirmation", candidates[i].title.c_str());
    }
    for (const auto& c : candidates) {
        if (c.row < 0 || c.row >= g_collectionList.size() || c.entity <= 0 ||
            c.entity > g.entityelementlist || c.entity >= t.entityelement.size() ||
            PersistentGUIDToString(g_collectionList[c.row].definitionGUID) != c.key ||
            PersistentGUIDToString(t.entityelement[c.entity].persistentGUID) != c.sourceGUID)
            return CollectionSaveError("batch source changed after confirmation", c.title.c_str());
    }
    // Build detached records in the exact order consumed by the shared assembler.
    std::vector<entitytype> records(1);
    std::vector<CollectionELEWriteRow> plan;
    std::vector<std::vector<unsigned char>> retained;
    retained.reserve(decoded.size());
    plan.reserve(decoded.size() + appended);
    std::vector<size_t> finalIndices(candidates.size());
    auto addRepair = [&](size_t i) {
        const auto& c = candidates[i];
        auto& source = t.entityelement[c.entity];
        records.push_back(source);
        auto& copy = records.back();
        PrepareBatchRepairSnapshot(copy, c.title.c_str(), !c.equivalentSourceGUIDs.empty());
        CollectionELEWriteRow row;
        row.key = c.key; row.title = c.title; row.physical = true; row.explicitUpdate = true;
        finalIndices[i] = plan.size();
        plan.push_back(std::move(row));
    };
    for (size_t i = 0; i < decoded.size(); ++i) {
        const auto found = replacements.find(i);
        if (found != replacements.end()) addRepair(found->second);
        else {
            const auto& rec = decoded[i];
            retained.emplace_back(original.begin() + rec.begin, original.begin() + rec.end);
            CollectionELEWriteRow row;
            row.title = rec.name_s; row.preserved = &retained.back();
            plan.push_back(std::move(row));
        }
    }
    for (size_t i : appends) addRepair(i);
    const std::string stage = owner + ".ig-repair-stage", tsvStage = tsv + ".ig-repair-stage";
    const std::string rollback = owner + ".ig-rollback";
    auto available = [](const std::string& path) {
        return path.size() < MAX_PATH && GetFileAttributesA(path.c_str()) == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_FILE_NOT_FOUND;
    };
    if (!available(stage) || !available(rollback) || (relocated && !available(tsvStage)))
        return CollectionSaveError("batch staging or rollback path already exists or cannot be checked");
    struct StageCleanup { const std::string& path; ~StageCleanup() { DeleteFileA(path.c_str()); } } cleanup{stage};
    ShadowTemplateMap prepared;
    if (!AssembleCollectionELE(stage.c_str(), records, plan, prepared) || prepared.size() != candidates.size())
        return CollectionSaveError("batch ELE assembly failed");
    const auto stagedELE = ReadCollectionStageBytes(stage.c_str());
    const auto stagedRecords = DecodeShadowELE342(stagedELE);
    if (stagedRecords.size() != decoded.size() + appended) return CollectionSaveError("batch ELE count mismatch");
    for (size_t i = 0; i < decoded.size(); ++i) {
        if (replacements.count(i)) continue;
        const auto& before = decoded[i]; const auto& after = stagedRecords[i];
        if (before.end - before.begin != after.end - after.begin ||
            memcmp(original.data() + before.begin, stagedELE.data() + after.begin, before.end - before.begin) != 0)
            return CollectionSaveError("unrelated ELE record changed");
    }
    struct MetadataUpdate {
        collectionItemType* live = nullptr;
        collectionItemType* master = nullptr;
        std::vector<cstr> liveFields, masterFields;
        int bank = 0;
    };
    std::vector<MetadataUpdate> metadata;
    metadata.reserve(relocated);
    // Validate each full detached record using the same decoder as single repair.
    for (size_t i = 0; i < candidates.size(); ++i) {
        const auto& c = candidates[i];
        auto& item = g_collectionList[c.row];
        auto& source = t.entityelement[c.entity];
        auto found = prepared.find(c.key);
        if (found == prepared.end()) return CollectionSaveError("missing staged batch record", c.title.c_str());
        auto& next = found->second;
        if (!c.equivalentSourceGUIDs.empty() && next.serializedRecord != c.equivalentRecord)
            return CollectionSaveError("staged equivalent record differs from confirmed defaults", c.title.c_str());
        const int bank = source.bankindex;
        auto& live = source.eleprof;
        entitytype verified;
        if (!ValidateRepairedCollectionRecord(next, bank, c.title.c_str(), live.iscollectable, verified)) return false;
        auto& p = verified.eleprof;
        const auto& rec = stagedRecords[finalIndices[i]];
        if (next.serializedRecord.size() != rec.end - rec.begin ||
            memcmp(next.serializedRecord.data(), stagedELE.data() + rec.begin, rec.end - rec.begin) != 0 ||
            stricmp(p.aimain_s.Get(), live.aimain_s.Get()) != 0 || p.quantity != live.quantity ||
            p.isProjectGlobal != live.isProjectGlobal || p.physics != live.physics || p.strength != live.strength)
            return CollectionSaveError("batch snapshot differs from authored defaults", c.title.c_str());
        if (!c.relocated) continue;
        if (!IsValidItemTSVField(c.newProfile) || c.newProfile.empty() ||
            stricmp(c.newProfile.c_str(), c.oldProfile.c_str()) == 0 ||
            stricmp(c.newProfile.c_str(), t.entitybank_s[bank].Get()) != 0)
            return CollectionSaveError("invalid relocated profile", c.title.c_str());
        MetadataUpdate update;
        update.live = &item; update.bank = bank;
        for (auto& master : g_collectionMasterList) {
            if (!IsEqualGUID(master.definitionGUID, item.definitionGUID)) continue;
            if (update.master || master.collectionFields.size() <= 8 ||
                stricmp(master.collectionFields[0].Get(), c.title.c_str()) != 0 ||
                stricmp(master.collectionFields[1].Get(), c.oldProfile.c_str()) != 0 ||
                stricmp(master.collectionFields[8].Get(), item.collectionFields[8].Get()) != 0)
                return CollectionSaveError("master definition differs; reload project", c.title.c_str());
            update.master = &master;
        }
        if (!update.master) return CollectionSaveError("missing master definition; reload project", c.title.c_str());
        update.liveFields = item.collectionFields; update.masterFields = update.master->collectionFields;
        update.liveFields[1] = c.newProfile.c_str(); update.masterFields[1] = c.newProfile.c_str();
        metadata.push_back(std::move(update));
        next.assetPath = c.newProfile;
        next.provenance = "explicit batch relocated weapon repair";
    }
    // Offsets refer to the original binary TSV. Apply in reverse row order so
    // a longer replacement cannot shift a later edit; all other bytes survive.
    auto revisedTSV = originalTSV;
    size_t lastOffset = originalTSV.size();
    for (auto it = candidates.rbegin(); it != candidates.rend(); ++it) {
        const auto& c = *it;
        if (!c.relocated) continue;
        const size_t offset = c.profileOffset;
        if (offset >= lastOffset || c.oldProfile.size() > lastOffset - offset ||
            memcmp(originalTSV.data() + offset, c.oldProfile.data(), c.oldProfile.size()) != 0)
            return CollectionSaveError("committed TSV profile offset changed", c.title.c_str());
        lastOffset = offset;
        revisedTSV.erase(revisedTSV.begin() + offset, revisedTSV.begin() + offset + c.oldProfile.size());
        revisedTSV.insert(revisedTSV.begin() + offset, c.newProfile.begin(), c.newProfile.end());
        if (revisedTSV.size() > 64u * 1024 * 1024) return CollectionSaveError("batch TSV exceeds size limit");
    }
    // The TSV is staged only if an asset path changes. The ordinary publisher
    // handles paired replacement and ELE rollback, as for the single repair.
    struct OptionalStageCleanup { const std::string& path; bool created = false;
        ~OptionalStageCleanup() { if (created) DeleteFileA(path.c_str()); } } cleanTSV{tsvStage};
    if (relocated) {
        HANDLE handle = CreateFileA(tsvStage.c_str(), GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (handle == INVALID_HANDLE_VALUE) return CollectionSaveError("cannot create batch TSV stage");
        cleanTSV.created = true;
        DWORD written = 0;
        bool ok = WriteFile(handle, revisedTSV.data(), static_cast<DWORD>(revisedTSV.size()), &written, NULL) != FALSE && written == revisedTSV.size();
        if (ok && !FlushFileBuffers(handle)) ok = false;
        if (!CloseHandle(handle)) ok = false;
        if (!ok || ReadCollectionStageBytes(tsvStage.c_str()) != revisedTSV)
            return CollectionSaveError("batch TSV staging failed");
    }
    if (ReadCollectionStageBytes(owner.c_str()) != original || ReadCollectionStageBytes(tsv.c_str()) != originalTSV)
        return CollectionSaveError("collection changed during batch staging; reload project");
    GUID backupGUID{};
    if (!GeneratePersistentGUID(backupGUID)) return CollectionSaveError("cannot generate batch backup ID");
    const std::string suffix = ".ig-before-batch-" + PersistentGUIDToString(backupGUID);
    const std::string eleBackup = owner + suffix, tsvBackup = tsv + suffix;
    if (eleBackup.size() >= MAX_PATH || tsvBackup.size() >= MAX_PATH || !CopyFileA(owner.c_str(), eleBackup.c_str(), TRUE))
        return CollectionSaveError("cannot protect original batch ELE");
    if (!CopyFileA(tsv.c_str(), tsvBackup.c_str(), TRUE)) {
        DeleteFileA(eleBackup.c_str());
        return CollectionSaveError("cannot protect original batch TSV");
    }
    if (ReadCollectionStageBytes(eleBackup.c_str()) != original || ReadCollectionStageBytes(tsvBackup.c_str()) != originalTSV ||
        ReadCollectionStageBytes(owner.c_str()) != original || ReadCollectionStageBytes(tsv.c_str()) != originalTSV)
        return CollectionSaveError("batch backups or baselines changed; inspect before retry");
    // Preallocate cache slots; on failure remove only slots created here.
    struct CacheSlots {
        std::vector<ShadowTemplateMap::iterator> inserted;
        bool committed = false;
        ~CacheSlots() { if (!committed) for (auto slot : inserted) g_shadowTemplates.erase(slot); }
    } slots;
    slots.inserted.reserve(prepared.size());
    for (const auto& row : prepared) {
        auto result = g_shadowTemplates.emplace(row.first, ShadowCollectionTemplate{});
        if (result.second) slots.inserted.push_back(result.first);
    }
    const std::string result = "IG COLLECTION BATCH: COMMITTED appended=" + std::to_string(appended) +
        " replaced=" + std::to_string(replaced) + " relocated=" + std::to_string(relocated) +
        " equivalent_placed=" + std::to_string(equivalent) +
        " backup_suffix=" + suffix + "\n";
    const bool published = relocated ? PublishCollectionFiles(tsv.c_str(), tsvStage.c_str(), owner.c_str(), stage.c_str()) :
        MoveFileExA(stage.c_str(), owner.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    if (!published) return CollectionSaveError("batch publication failed; inspect rollback and backups");
    for (auto& update : metadata) {
        update.live->collectionFields.swap(update.liveFields);
        update.master->collectionFields.swap(update.masterFields);
        update.live->iEntityID = update.bank; update.live->iEntityElementE = 0;
    }
    for (auto& row : prepared) std::swap(g_shadowTemplates.find(row.first)->second, row.second);
    slots.committed = true;
    OutputDebugStringA(result.c_str());
    MessageBoxA(NULL, "Eligible repairs committed. Close and reopen the project before testing.", "Collection repair", MB_OK | MB_ICONINFORMATION);
    return true;
}

static bool SaveCollectionItemsInternal(char* name, bool bIncludeELEFile,
    int updateRow = -1, int updateEntity = 0)
{
    if (!name || !*name) return false;
    if (g_collectionLabels.empty()) return updateRow < 0;
    if (!ValidateItemCollectionForSave()) return false;
    std::string owner = ShadowProjectFile(name);
    const bool activeOwner = !owner.empty() &&
        (g_shadowProjectFile.empty() ? stricmp(Storyboard.gamename, name) == 0 :
         stricmp(g_shadowProjectFile.c_str(), owner.c_str()) == 0);
    if ((!activeOwner || g_shadowReading) && bIncludeELEFile)
        return CollectionSaveError("full collection save rejected: writable project owner mismatch");
    if (activeOwner && !ValidateCommittedCollectionBindings()) return false;
    // Do not publish a new physical GUID in TSV alone: an older retired ELE
    // row with the same title could otherwise seed the wrong GUID after restart.
    if (activeOwner && !bIncludeELEFile && !g_shadowProjectFile.empty())
    {
        for (auto& item : g_collectionList)
        {
            if (item.collectionFields.size() < 2) continue;
            const char* profile = item.collectionFields[1].Get();
            if (!*profile || stricmp(profile, "none") == 0 || stricmp(profile, "default") == 0) continue;
            const auto key = PersistentGUIDToString(item.definitionGUID);
            if (!g_shadowTemplates.count(key) && !g_shadowInitialDefinitions.count(key))
                return CollectionSaveError("new physical definition requires a paired collection save", item.collectionFields[0].Get());
        }
    }
    if (updateRow >= 0 && (!bIncludeELEFile || !activeOwner || g_shadowReading ||
        Storyboard.project_readonly != 0 || updateRow >= g_collectionList.size()))
        return CollectionSaveError("custom defaults require the active writable project");
    // Existing v342 definitions can be repaired without a whole-collection save.
    // Missing/older ELE files retain the existing bootstrap path.
    if (updateRow >= 0 && !g_shadowLegacyBootstrap && !g_shadowProjectFile.empty())
        return RepairCollectionDefaultsInPlace(owner, updateRow, updateEntity);
    // Preflight before opening or replacing either destination file.
    std::vector<entitytype> records;
    std::vector<CollectionELEWriteRow> plan;
    ShadowTemplateMap prepared;
    CurrentCollectionSaveBaseline baseline;
    const bool preserveCurrent = activeOwner && !g_shadowProjectFile.empty() && !g_shadowLegacyBootstrap &&
        updateRow < 0 && !g_shadowReading;
    if (preserveCurrent)
    {
        if (!PrepareCurrentCollectionSave(owner, bIncludeELEFile, baseline, records, plan)) return false;
    }
    else if (bIncludeELEFile && !BuildCollectionELERecords(records, plan, updateRow, updateEntity)) return false;

    char collectionfilename[MAX_PATH];
    int pathLength = snprintf(collectionfilename, sizeof(collectionfilename),
        "projectbank\\%s\\collection - items.tsv", name);
    if (pathLength < 0 || pathLength >= sizeof(collectionfilename))
        return CollectionSaveError("collection TSV path too long");
    GG_GetRealPath(collectionfilename, 1);
    if (activeOwner && stricmp(ShadowPhysicalFile(collectionfilename).c_str(),
        (owner.substr(0, owner.size() - 3) + "tsv").c_str()) != 0)
        return CollectionSaveError("collection TSV target differs from writable owner");
    std::string tempFilename = std::string(collectionfilename) + ".tmp";
    if (tempFilename.size() >= MAX_PATH) return CollectionSaveError("collection TSV staging path too long");

    char collectionELEfilename[MAX_PATH];
    std::string eleStage;
    if (bIncludeELEFile)
    {
        pathLength = snprintf(collectionELEfilename, sizeof(collectionELEfilename),
            "projectbank\\%s\\collection - items.ele", name);
        if (pathLength < 0 || pathLength >= sizeof(collectionELEfilename))
            return CollectionSaveError("collection ELE path too long");
        GG_GetRealPath(collectionELEfilename, 1);
        if (stricmp(ShadowPhysicalFile(collectionELEfilename).c_str(), owner.c_str()) != 0)
            return CollectionSaveError("collection ELE target differs from writable owner");
        eleStage = std::string(collectionELEfilename) + ".ig-stage";
        if (eleStage.size() >= MAX_PATH || strlen(collectionELEfilename) + strlen(".ig-rollback") >= MAX_PATH)
            return CollectionSaveError("collection ELE staging path too long");
    }
    timestampactivity(0, "saving collection - items.tsv (staged)");
    FILE* collectionFile = fopen(tempFilename.c_str(), "w");
    if (!collectionFile) return CollectionSaveError("unable to open temporary TSV");
    bool writeSuccess = WriteItemCollectionTSV(collectionFile);
    if (fflush(collectionFile) != 0) writeSuccess = false;
    if (fclose(collectionFile) != 0) writeSuccess = false;
    if (!writeSuccess)
    {
        DeleteFileA(tempFilename.c_str());
        return CollectionSaveError("TSV write failed; previous files retained");
    }
    if (bIncludeELEFile)
    {
        timestampactivity(0, "saving collection - items.ele (staged)");
        if (!AssembleCollectionELE(eleStage.c_str(), records, plan, prepared))
        {
            DeleteFileA(tempFilename.c_str());
            DeleteFileA(eleStage.c_str());
            return CollectionSaveError("ELE write failed; previous files retained");
        }
    }
    if (preserveCurrent)
    {
        bool unchanged = false;
        try {
            unchanged = ReadCollectionStageBytes(owner.c_str()) == baseline.ele &&
                ReadCollectionStageBytes((owner.substr(0, owner.size() - 3) + "tsv").c_str()) == baseline.tsv;
        } catch (...) { }
        if (!unchanged)
        {
            DeleteFileA(tempFilename.c_str());
            if (bIncludeELEFile) DeleteFileA(eleStage.c_str());
            return CollectionSaveError("collection files changed during staging; reload project");
        }
    }
    const bool published = PublishCollectionFiles(collectionfilename, tempFilename.c_str(),
        bIncludeELEFile ? collectionELEfilename : nullptr,
        bIncludeELEFile ? eleStage.c_str() : nullptr);
    if (!published)
    {
        DeleteFileA(tempFilename.c_str());
        if (bIncludeELEFile) DeleteFileA(eleStage.c_str());
        return false;
    }
    if (bIncludeELEFile)
    {
        // All entries (including original serialized bytes) were prepared and
        // validated before publication. Swap, never re-observe mutable entities.
        const size_t previous = g_shadowTemplates.size();
        size_t retained = 0, seeded = 0, updated = 0, retired = 0;
        for (const auto& row : plan)
        {
            if (!row.physical) continue;
            if (row.explicitUpdate) ++updated;
            else if (row.preserved) retained += row.sharedKeys.empty() ? 1 : row.sharedKeys.size();
            else ++seeded;
        }
        for (const auto& row : g_shadowTemplates)
            if (!prepared.count(row.first)) ++retired;
        g_shadowTemplates.swap(prepared);
        if (g_shadowProjectFile.empty()) g_shadowProjectFile.swap(owner);
        g_shadowPending.clear(); g_shadowAmbiguous.clear();
        g_shadowLegacyBootstrap = false;
        if (preserveCurrent)
        {
            // Includes missing definitions that have no ELE plan row at all.
            // Never let an unrelated successful save remove their quarantine.
            g_shadowInitialDefinitions.swap(baseline.initialDefinitions);
            char retainedMessage[256];
            snprintf(retainedMessage, sizeof(retainedMessage),
                "IG COLLECTION SAVE: legacy-safe committed unresolved_records_retained=%zu equivalent_redundant_records_retained=%zu shared_equivalent_records_retained=%zu\n",
                baseline.unresolvedRecords, baseline.equivalentRedundantRecords, baseline.sharedEquivalentRecords);
            OutputDebugStringA(retainedMessage);
        }
        else for (auto it = g_shadowInitialDefinitions.begin(); it != g_shadowInitialDefinitions.end(); )
        {
            bool present = false;
            for (const auto& row : plan) if (row.key == *it) { present = true; break; }
            if (!present) it = g_shadowInitialDefinitions.erase(it); else ++it;
        }
        char message[256];
        snprintf(message, sizeof(message),
            "IG COLLECTION DEFAULTS: committed retained=%zu seeded=%zu updated=%zu retired=%zu cached=%zu (previous=%zu)\n",
            retained, seeded, updated, retired, g_shadowTemplates.size(), previous);
        OutputDebugStringA(message);
        for (const auto& row : plan)
        {
            if (!row.explicitUpdate) continue;
            auto saved = g_shadowTemplates.find(row.key);
            if (saved == g_shadowTemplates.end()) continue;
            snprintf(message, sizeof(message),
                "IG COLLECTION DEFAULTS: explicit update guid=%s strength=%d physics=%d global=%d\n",
                row.key.c_str(), saved->second.audit.strength, saved->second.audit.physics,
                saved->second.audit.isProjectGlobal);
            OutputDebugStringA(message);
        }
    }
    else ShadowObserveMetadataCommitted(name, collectionfilename);
    OutputDebugStringA(bIncludeELEFile ? "IG COLLECTION SAVE: TSV and ELE committed\n" :
        "IG COLLECTION SAVE: TSV committed (metadata-only save)\n");
    timestampactivity(0, "DONE saving collection - items");
    return true;
}

bool save_rpg_system_items(char* name, bool bIncludeELEFile)
{
    try { return SaveCollectionItemsInternal(name, bIncludeELEFile); }
    catch (...) { return CollectionSaveError("collection save exception; inspect diagnostics"); }
}

// Project-level maintenance, independent of the selected entity. The level
// editor checks the active map before entering this menu.
void rpg_draw_project_collection_menu(bool writableProjectLevel)
{
    if (!ImGui::BeginMenu("Project Collection Maintenance")) return;

    const std::string owner = writableProjectLevel && Storyboard.project_readonly == 0 &&
        *Storyboard.gamename && !g_shadowReading ? ShadowProjectFile(Storyboard.gamename) : "";
    const bool ready = !owner.empty() &&
        stricmp(owner.c_str(), g_shadowProjectFile.c_str()) == 0;

    if (!ready)
        ImGui::TextDisabled("Open a saved, writable project level first.");

    if (ImGui::MenuItem("Audit Project Collection (Report in DebugView)", nullptr, false, ready))
        AuditLegacyCollection(owner);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Inspect committed collection files. No files are changed.");
    if (ImGui::MenuItem("Preview Repairs from Current Map (Report in DebugView)", nullptr, false, ready))
        AuditLegacyCollection(owner, true);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Find unique or identical placed defaults. No files are changed.");

    if (ImGui::MenuItem("Repair Eligible Defaults from Current Map...", nullptr, false,
        ready && !g_shadowLegacyBootstrap))
    {
        bool ok = false;
        try { ok = RepairLegacyCollectionBatch(owner); }
        catch (...) { CollectionSaveError("batch repair exception; inspect diagnostics and backups"); }
        if (!ok) MessageBoxA(NULL, "Batch repair failed. Check DebugView and any backup or rollback files before retrying.",
            "Collection repair", MB_OK | MB_ICONWARNING);
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Review and repair unique or identical placed defaults in this map. Conflicting and unresolved definitions are retained. Backups are created before publication.");
    if (ready && g_shadowLegacyBootstrap)
        ImGui::TextDisabled("Save the collection defaults before running repairs.");

    ImGui::EndMenu();
}

// One-shot, synchronous authoring action. No selection index survives this
// call. On rejection the old committed defaults and live entity stay intact.
void rpg_draw_custom_collection_defaults(int row, int e)
{
    if (row < 0 || row >= g_collectionList.size() || e <= 0 || e > g.entityelementlist ||
        e >= t.entityelement.size() || Storyboard.project_readonly != 0 || !*Storyboard.gamename)
        return;
    auto& item = g_collectionList[row];
    auto& source = t.entityelement[e];
    if (source.staticflag != 0 || IsPersistentGUIDEmpty(source.persistentGUID) ||
        ShadowDefinition(source) != &item) return;
    const std::string owner = ShadowProjectFile(Storyboard.gamename);
    if (owner.empty() || g_shadowProjectFile.empty() ||
        stricmp(owner.c_str(), g_shadowProjectFile.c_str()) != 0) return;
    const std::string selection = owner + "|" + PersistentGUIDToString(item.definitionGUID) +
        "|" + PersistentGUIDToString(source.persistentGUID);
    // State is scoped by project, definition and entity identity, not by a
    // potentially recycled numeric entity slot. Apply is always a separate click.
    static std::string lastSelection;
    static bool armed = false;
    static int result = 0;
    if (selection != lastSelection)
    {
        lastSelection = selection;
        armed = false; result = 0;
    }
    ImGui::PushID(selection.c_str());
    // Compare only the cached committed audit. Never decode or save a collection
    // from the properties panel merely to display a warning.
    const auto cached = g_shadowTemplates.find(PersistentGUIDToString(item.definitionGUID));
    const bool weaponTemplate = WeaponTemplateSourceMatches(item, source);
    if (!g_shadowReading && !weaponTemplate)
    {
		auto& live = source.eleprof;
        const bool invalidResourceQuantity = live.iscollectable == 2 &&
            (live.quantity == 0 || live.quantity < -1);
        if (invalidResourceQuantity)
            ImGui::TextWrapped("Warning: Invalid resource quantity. Set a positive quantity (or use the default) before applying collection defaults.");
        if (cached != g_shadowTemplates.end() && !cached->second.serializedRecord.empty())
        {
            const auto& saved = cached->second.audit;
            const bool typeMismatch = live.iscollectable != saved.iscollectable;
            const bool invalidSavedType = saved.iscollectable != 1 && saved.iscollectable != 2;
            const bool invalidSavedQuantity = saved.iscollectable == 2 &&
                (saved.quantity == 0 || saved.quantity < -1);
            if (typeMismatch || invalidSavedType || invalidSavedQuantity)
            {
                ImGui::TextWrapped("Warning: Saved collection defaults are incompatible with this item's collectible settings. Pickup or restoration may fail.");
                const char* liveType = live.iscollectable == 1 ? "Item" :
                    live.iscollectable == 2 ? "Resource" : "Unsupported";
                const char* savedType = saved.iscollectable == 1 ? "Item" :
                    saved.iscollectable == 2 ? "Resource" : "Unsupported";
                ImGui::TextWrapped("Selected: %s. Saved: %s.", liveType, savedType);
                if (invalidSavedQuantity)
                    ImGui::TextWrapped("Saved resource quantity is invalid.");
                if (!invalidResourceQuantity && (live.iscollectable == 1 || live.iscollectable == 2))
                    ImGui::TextWrapped("If the selected object's settings are intended for the whole collection, enable Use custom collection defaults below and apply them.");
            }
            // These differences may be intentional. They are not proof of
            // incompatibility; reconstructed items use the committed settings.
            const bool behaviorDiffers = stricmp(live.aimain_s.Get(), saved.aimain_s.c_str()) != 0;
            const bool globalDiffers = live.isProjectGlobal != saved.isProjectGlobal;
            if (behaviorDiffers || globalDiffers)
            {
                ImGui::TextWrapped("Collection defaults differ in %s%s%s. Spawned or restored items use the saved settings.",
                    behaviorDiffers ? "behavior" : "",
                    behaviorDiffers && globalDiffers ? " and " : "",
                    globalDiffers ? "project-global setting" : "");
            }
        }
        else if (!g_shadowLegacyBootstrap &&
            g_shadowInitialDefinitions.count(PersistentGUIDToString(item.definitionGUID)))
        {
            ImGui::TextWrapped("Warning: Saved physical collection defaults are missing. If this object has the intended settings, use the custom defaults action below to repair them.");
        }
    }
    if (ImGui::Checkbox("Use custom collection defaults", &armed)) result = 0;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Use this object's current settings as the collection defaults. Other placed objects are not changed.");
    if (armed)
    {
        ImGui::TextWrapped("Apply this object's settings to the collection definition. This is a one-time update, not a link to this object.");
        if (ImGui::StyleButton("Apply selected object's settings"))
        {
            bool ok = false;
            try { ok = SaveCollectionItemsInternal(Storyboard.gamename, true, row, e); }
            catch (...) { CollectionSaveError("custom defaults staging exception"); }
            result = ok ? 1 : -1;
            if (ok) armed = false;
        }
    }
    if (result == 1) ImGui::TextWrapped("Custom collection defaults saved.");
    if (result == -1) ImGui::TextWrapped("Could not save custom defaults. Previous defaults retained; see diagnostics and retry.");
    ImGui::PopID();
}

// Weapon defaults are normally automatic. Offer explicit recovery from the
// existing resolved weapon template on either the weapon or its armed holder.
void rpg_draw_missing_weapon_defaults(int e)
{
    if (e <= 0 || e > g.entityelementlist || e >= t.entityelement.size() ||
        Storyboard.project_readonly != 0 || !*Storyboard.gamename || g_shadowReading) return;
    const std::string owner = ShadowProjectFile(Storyboard.gamename);
    if (owner.empty() || stricmp(owner.c_str(), g_shadowProjectFile.c_str()) != 0) return;
    const int bank = t.entityelement[e].bankindex;
    if (bank <= 0 || bank >= t.entityprofile.size()) return;
    const char* weapon = t.entityprofile[bank].isweapon_s.Get();
    if (!*weapon) weapon = t.entityelement[e].eleprof.hasweapon_s.Get();
    if (!*weapon) return;
    int row = -1;
    for (int n = 0; n < g_collectionList.size(); ++n)
    {
        auto& item = g_collectionList[n];
        if (item.collectionFields.size() <= 8) continue;
        const char* style = item.collectionFields[8].Get();
        if (strnicmp(style, "weapon=", 7) != 0 || stricmp(style + 7, weapon) != 0) continue;
        if (row >= 0) return; // ambiguous weapon identity
        row = n;
    }
    if (row < 0) return;
    auto& item = g_collectionList[row];
    if (IsPersistentGUIDEmpty(item.definitionGUID)) return;
    if (MetadataOnlyWeapon(item))
    {
        ImGui::TextWrapped("Weapon pickup template not resolved: %s", weapon);
        ImGui::TextWrapped("Save and reload the level. If this persists, check pathtostockentity in the weapon's gunspec.txt for the correct weapon asset.");
        return;
    }
    const std::string key = PersistentGUIDToString(item.definitionGUID);
    auto cached = g_shadowTemplates.find(key);
    if (cached != g_shadowTemplates.end() && !cached->second.serializedRecord.empty()) return;
    const int source = item.iEntityElementE;
    ImGui::TextWrapped("Missing saved weapon defaults: %s", item.collectionFields[0].Get());
    if (bank < t.entitybank_s.size() && t.entityelement[e].eleprof.iscollectable == 1 &&
        stricmp(t.entityprofile[bank].isweapon_s.Get(), weapon) == 0 &&
        stricmp(t.entitybank_s[bank].Get(), item.collectionFields[1].Get()) != 0) {
        ImGui::TextWrapped("Saved asset: %s", item.collectionFields[1].Get());
        ImGui::TextWrapped("Current asset: %s", t.entitybank_s[bank].Get());
        ImGui::PushID(key.c_str());
        if (ImGui::StyleButton("Repair relocated weapon defaults")) {
            if (MessageBoxA(NULL, "Verify the selected weapon, update its saved asset path and reconstruct missing defaults? The existing collection identity and other definitions will be retained. Backups will be created. Reload the project after success.",
                "Repair relocated collection weapon", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES) {
                bool ok = false;
                try { ok = RepairCollectionDefaultsInPlace(owner, row, e, true); }
                catch (...) { CollectionSaveError("relocation repair exception; inspect backups and diagnostics"); }
                MessageBoxA(NULL, ok ? "Relocated weapon repaired. Close and reopen the project before testing." :
                    "Relocation repair failed. Check diagnostics and any backup or rollback files before retrying.",
                    "Collection weapon migration", MB_OK | (ok ? MB_ICONINFORMATION : MB_ICONWARNING));
            }
        }
        ImGui::PopID();
        return;
    }
    if (source <= 0 || source > g.entityelementlist || source >= t.entityelement.size() ||
        !WeaponTemplateSourceMatches(item, t.entityelement[source]) ||
        ShadowDefinition(t.entityelement[source]) != &item ||
        IsPersistentGUIDEmpty(t.entityelement[source].persistentGUID))
    {
        ImGui::TextWrapped("Reload the level to resolve the weapon asset before repair.");
        return;
    }
    ImGui::PushID(key.c_str());
    if (ImGui::StyleButton("Repair missing weapon defaults"))
    {
        if (MessageBoxA(NULL, "Rebuild missing saved physical settings from the resolved weapon template? Any missing custom physical settings cannot be recovered this way. The collection name, identity and metadata will be retained.",
            "Repair collection weapon", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES)
        {
            bool ok = false;
            try { ok = SaveCollectionItemsInternal(Storyboard.gamename, true, row, source); }
            catch (...) { CollectionSaveError("weapon defaults repair exception"); }
            MessageBoxA(NULL, ok ? "Weapon defaults saved." : "Repair failed. Previous files retained if rollback succeeded. Check other unresolved collection definitions.",
                "Collection weapon repair", MB_OK | (ok ? MB_ICONINFORMATION : MB_ICONWARNING));
        }
    }
    ImGui::PopID();
}

// Shared quest text writer: same TSV layout, without the fixed-size line buffer.
static bool WriteQuestCollectionTSV(FILE* file)
{
    std::string line;
    for (size_t i = 0; i < g_collectionQuestLabels.size(); ++i)
    {
        if (i) line += '\t';
        line += g_collectionQuestLabels[i].Get();
    }
    line += '\n';
    if (fputs(line.c_str(), file) == EOF) return false;
    for (auto& quest : g_collectionQuestList)
    {
        line.clear();
        for (size_t i = 0; i < quest.collectionFields.size(); ++i)
        {
            if (i) line += '\t';
            const char* value = quest.collectionFields[i].Get();
            line += *value ? value : " ";
        }
        line += '\n';
        if (fputs(line.c_str(), file) == EOF) return false;
    }
    return ferror(file) == 0;
}

bool save_rpg_system_quests(char* name)
{
    if (g_collectionQuestLabels.empty()) return true;
    timestampactivity(0, "saving collection - quests.tsv");
    char collectionfilename[MAX_PATH];
    const int length = snprintf(collectionfilename, sizeof(collectionfilename),
        "projectbank\\%s\\collection - quests.tsv", name);
    if (length < 0 || length >= sizeof(collectionfilename)) return false;
    GG_GetRealPath(collectionfilename, 1);
    if (FileExist(collectionfilename) == 1) DeleteFileA(collectionfilename);
    FILE* file = GG_fopen(collectionfilename, "w");
    if (!file) return false;
    bool success = WriteQuestCollectionTSV(file);
    if (fflush(file) != 0) success = false;
    if (fclose(file) != 0) success = false;
    if (success) timestampactivity(0, "DONE saving collection - quests.tsv");
    return success;
}

// IG-C3d1d2b.3a: stage current metadata and an exact copy of the committed ELE.
// No live entity reconstruction and no change to the source project or cache.
// The caller owns the fresh staging directory and removes it on failure.
bool rpg_stage_local_save_as(const char* sourceName, const char* destinationOwner,
    const char* stageDirectory, std::string& preparedOwner)
{
    try
    {
        preparedOwner.clear();
        const std::string source = ShadowProjectFile(sourceName);
        if (!destinationOwner || strlen(destinationOwner) < 3 ||
            !((destinationOwner[1] == ':' && (destinationOwner[2] == '\\' || destinationOwner[2] == '/')) ||
              (destinationOwner[0] == '\\' && destinationOwner[1] == '\\')))
            return CollectionSaveError("Save As destination owner must be an absolute path");
        std::string destination = ShadowPhysicalFile(destinationOwner);
        if (source.empty() || destination.empty() || stricmp(source.c_str(), destination.c_str()) == 0)
            return CollectionSaveError("Save As requires distinct valid project paths");
        if ((!g_shadowProjectFile.empty() && stricmp(source.c_str(), g_shadowProjectFile.c_str()) != 0) ||
            (g_shadowProjectFile.empty() && (!g_collectionList.empty() || !g_shadowTemplates.empty())))
            return CollectionSaveError("Save As source owner mismatch");
        if (g_bChangedGameCollectionList || g_shadowReading)
            return CollectionSaveError("Save As blocked: collection edits or load still pending");

        // Validate without assigning new identities during a copy operation.
        std::set<std::string> physical;
        for (auto& item : g_collectionList)
        {
            if (item.collectionFields.empty()) continue;
            if (item.collectionFields.size() < 2 || IsPersistentGUIDEmpty(item.definitionGUID))
                return CollectionSaveError("Save As requires committed collection identities");
            const char* profile = item.collectionFields[1].Get();
            if (stricmp(profile, "none") == 0) continue;
            const std::string key = PersistentGUIDToString(item.definitionGUID);
            if (!*profile || stricmp(profile, "default") == 0)
                return CollectionSaveError("Save As cannot verify a legacy physical profile", item.collectionFields[0].Get());
            auto cached = g_shadowTemplates.find(key);
            if (cached != g_shadowTemplates.end() && stricmp(cached->second.assetPath.c_str(), profile) != 0)
                return CollectionSaveError("Save As profile differs from committed template", item.collectionFields[0].Get());
            if (cached == g_shadowTemplates.end() && !g_shadowInitialDefinitions.count(key))
                return CollectionSaveError("Save As physical definition has not been committed", item.collectionFields[0].Get());
            physical.insert(key);
        }
        for (const auto& cached : g_shadowTemplates)
            if (!physical.count(cached.first))
                return CollectionSaveError("Save As cache membership differs from current collection");
        if (!ValidateItemCollectionForSave()) return false;
        if (g_collectionLabels.empty() && !g_collectionList.empty())
            return CollectionSaveError("Save As collection labels missing");

        const std::string prefix = std::string(stageDirectory) + "\\";
        const std::string tsv = prefix + "collection - items.tsv";
        const std::string ele = prefix + "collection - items.ele";
        const std::string tsvStage = tsv + ".tmp";
        const std::string eleStage = ele + ".ig-stage";
        const std::string quest = prefix + "collection - quests.tsv";
        if (eleStage.size() >= MAX_PATH || (ele + ".ig-rollback").size() >= MAX_PATH)
            return CollectionSaveError("Save As staging path too long");

        const DWORD attrs = GetFileAttributesA(source.c_str());
        const bool hasELE = attrs != INVALID_FILE_ATTRIBUTES;
        if (!hasELE && GetLastError() != ERROR_FILE_NOT_FOUND)
            return CollectionSaveError("Save As cannot inspect source ELE");
        if (!hasELE && (!physical.empty() || !g_shadowTemplates.empty()))
            return CollectionSaveError("Save As source ELE missing; source retained");
        if (hasELE)
        {
            const std::string sourceTSV = source.substr(0, source.size() - 3) + "tsv";
            const DWORD tsvAttrs = GetFileAttributesA(sourceTSV.c_str());
            if (tsvAttrs == INVALID_FILE_ATTRIBUTES || (tsvAttrs & FILE_ATTRIBUTE_DIRECTORY) ||
                (attrs & FILE_ATTRIBUTE_DIRECTORY) || !CopyFileA(source.c_str(), eleStage.c_str(), TRUE))
                return CollectionSaveError("Save As cannot copy committed ELE from writable source");
            // Validate the actual staged bytes, using the existing independent decoder.
            std::unique_ptr<FILE, decltype(&fclose)> file(fopen(eleStage.c_str(), "rb"), &fclose);
            if (!file || fseek(file.get(), 0, SEEK_END) != 0)
                return CollectionSaveError("Save As cannot read staged ELE");
            const long length = ftell(file.get());
            if (length < 8 || length > 64L * 1024 * 1024 || fseek(file.get(), 0, SEEK_SET) != 0)
                return CollectionSaveError("Save As invalid staged ELE size");
            std::vector<unsigned char> bytes(static_cast<size_t>(length));
            if (fread(bytes.data(), 1, bytes.size(), file.get()) != bytes.size() || ferror(file.get()))
                return CollectionSaveError("Save As short staged ELE read");
            std::set<std::string> matched;
            for (auto& record : DecodeShadowELE342(bytes))
            {
                auto* item = ShadowDiskDefinition(record);
                if (!item) continue; // historical retired/metadata-only rows may remain on disk
                const std::string key = PersistentGUIDToString(item->definitionGUID);
                if (!matched.insert(key).second)
                    return CollectionSaveError("Save As ambiguous physical record", item->collectionFields[0].Get());
            }
            if (matched != physical)
                return CollectionSaveError("Save As missing or unmatched committed physical record");
        }
        if (!g_collectionLabels.empty())
        {
            FILE* file = fopen(tsvStage.c_str(), "w");
            if (!file) return CollectionSaveError("Save As cannot open staged TSV");
            bool ok = WriteItemCollectionTSV(file);
            if (fflush(file) != 0) ok = false;
            if (fclose(file) != 0) ok = false;
            if (!ok) return CollectionSaveError("Save As staged TSV write failed");
            if (!PublishCollectionFiles(tsv.c_str(), tsvStage.c_str(),
                hasELE ? ele.c_str() : nullptr, hasELE ? eleStage.c_str() : nullptr)) return false;
        }
        else if (hasELE) return CollectionSaveError("Save As cannot publish ELE without labels");
        if (!g_collectionQuestLabels.empty())
        {
            FILE* file = fopen(quest.c_str(), "w");
            if (!file) return CollectionSaveError("Save As cannot open staged quests");
            bool ok = WriteQuestCollectionTSV(file);
            if (fflush(file) != 0) ok = false;
            if (fclose(file) != 0) ok = false;
            if (!ok) return CollectionSaveError("Save As staged quests write failed");
        }
        // Allocate the new owner before the directory publication boundary.
        preparedOwner.swap(destination);
        OutputDebugStringA("IG SAVE AS: collection staging complete; committed ELE preserved\n");
        return true;
    }
    catch (const std::exception& error)
    {
        OutputDebugStringA("IG SAVE AS: staging rejected: ");
        OutputDebugStringA(error.what()); OutputDebugStringA("\n");
        return false;
    }
    catch (...) { return CollectionSaveError("Save As staging exception"); }
}

// The only caller commits this after the complete destination directory is published.
// Swap a preallocated key: no reset, reseed, profile copy or allocation required.
void rpg_commit_local_save_as(std::string& preparedOwner) noexcept
{
    g_shadowProjectFile.swap(preparedOwner);
    g_collectionRetryAfter = 0;
    char message[MAX_PATH + 128];
    snprintf(message, sizeof(message), "IG SAVE AS: ownership transferred cached=%zu owner=%s\n",
        g_shadowTemplates.size(), g_shadowProjectFile.c_str());
    OutputDebugStringA(message);
}

bool save_rpg_system(char* name, bool bIncludeELEFile)
{
	if (save_rpg_system_items(name, bIncludeELEFile) == true)
	{
		save_rpg_system_quests(name);
		return true;
	}
	else
		return false;
}

// Both editor paths use the same pending flag. Do not clear it on failure
// or spin on filesystem errors every editor frame. Reset on project init.
void rpg_save_pending_collection_edits(char* name)
{
    if (!g_bChangedGameCollectionList || !name || !*name || g_collectionLabels.empty()) return;
    if (GetTickCount64() < g_collectionRetryAfter) return;
    // Do not publish pending edits belonging to another physical project.
    const std::string path = ShadowProjectFile(name);
    if (path.empty() || (!g_shadowProjectFile.empty() &&
        stricmp(g_shadowProjectFile.c_str(), path.c_str()) != 0))
    {
        g_collectionRetryAfter = GetTickCount64() + 5000;
        ShadowLog("pending collection save deferred; writable owner mismatch");
        return;
    }
    refresh_rpg_parents_of_items();
    if (save_rpg_system(name, true))
    {
        g_bChangedGameCollectionList = false;
        g_collectionRetryAfter = 0;
    }
    else
    {
        g_collectionRetryAfter = GetTickCount64() + 5000;
        OutputDebugStringA("IG COLLECTION SAVE: editor changes remain pending; retry deferred for 5 seconds\n");
    }
}

cstr get_rpg_imagefinalfile(cstr entityfile)
{
	extern cstr BackBufferCacheName;
	bool CreateBackBufferCacheName(char* file, int width, int height);
	CreateBackBufferCacheName(entityfile.Get(), 512, 288);
	LPSTR pAbsPathToFile = BackBufferCacheName.Get();
	cstr pRootDir = g.fpscrootdir_s + "\\Files\\";
	char pIconFile[MAX_PATH];
	strcpy(pIconFile, entityfile.Get());
	cstr pFinalImgFile;
	if (FileExist(pIconFile) == 1)
	{
		// found right away
		pFinalImgFile = pIconFile;
	}
	else
	{
		// find it elsewhere
		strcpy(pIconFile, pAbsPathToFile + strlen(pRootDir.Get()));
		pIconFile[strlen(pIconFile) - 4] = 0;
		strcat(pIconFile, ".png");
		pFinalImgFile = pIconFile;
		if (FileExist(pFinalImgFile.Get()) == 0)
		{
			// fall back
			pFinalImgFile = "imagebank\\HUD Library\\MAX\\object.png";
		}
	}
	return pFinalImgFile;
}

bool fill_rpg_item_defaults_passedin(collectionItemType* pItem, int entid, int e, LPSTR pPassedInTitle, LPSTR pPassedInImageFile)
{
	// only some entities can make an item
	int iAddThisItem = 0;
	if (entid > 0 && e > 0 && e < t.entityelement.size() )
	{
		if (t.entityelement[e].eleprof.iscollectable != 0) iAddThisItem = 2;
		if (t.entityelement[e].eleprof.isProjectGlobal != 0) iAddThisItem = 2;
		if (t.entityelement[e].eleprof.isProjectGlobal == 0)
		{
			// Discovery identifies weapons by their authored FPE name, not a
			// transient gun index (which may not be loaded in the editor).
			if (t.entityprofile[entid].isweapon_s.Len() > 0) iAddThisItem = 1;
			else if (t.entityprofile[entid].hasweapon > 0) iAddThisItem = 4;
		}
	}
	else
	{
		if (pPassedInTitle && pPassedInImageFile) iAddThisItem = 3;
		if (e > 0 && e < t.entityelement.size())
		{
			if (t.entityelement[e].eleprof.hasweapon_s.Len() > 0) iAddThisItem = 5;
		}
	}
	if (iAddThisItem > 0)
	{
		// Assign a persistent identity to new definitions.
		// Preserve identity if initializing an existing definition.
		if (!EnsurePersistentGUID(pItem->definitionGUID))
		{
			OutputDebugStringA(
				"RPG: Failed to generate definition GUID\n");
			return false;
		}

		pItem->iEntityID = entid;
		pItem->iEntityElementE = e;
		if (iAddThisItem == 5) pItem->iEntityElementE = 0;
		pItem->collectionFields.clear();
		for (int l = 0; l < g_collectionLabels.size(); l++)
		{
			int iKnownLabel = -1;
			LPSTR pLabel = g_collectionLabels[l].Get();
			if (stricmp(pLabel, "title") == NULL) iKnownLabel = 0;
			if (stricmp(pLabel, "profile") == NULL) iKnownLabel = 1;
			if (stricmp(pLabel, "image") == NULL) iKnownLabel = 2;
			if (stricmp(pLabel, "description") == NULL) iKnownLabel = 3;
			if (stricmp(pLabel, "cost") == NULL) iKnownLabel = 4;
			if (stricmp(pLabel, "value") == NULL) iKnownLabel = 5;
			if (stricmp(pLabel, "container") == NULL) iKnownLabel = 6;
			if (stricmp(pLabel, "ingredients") == NULL) iKnownLabel = 7;
			if (stricmp(pLabel, "style") == NULL) iKnownLabel = 8;
			bool bUseNoneValue = false;
			if (iAddThisItem == 3)
			{
				if (iKnownLabel == 0 || iKnownLabel == 2 || iKnownLabel == 3)
				{
					// we can fill these with passed in values
				}
				else
				{
					// we have no values, use 'None'
					bUseNoneValue = true;
				}
			}
			if (iKnownLabel >= 0 && bUseNoneValue == false)
			{
				if (iKnownLabel == 0)
				{
					LPSTR pTitle = "";
					if (iAddThisItem == 1) pTitle = t.entityelement[e].eleprof.name_s.Get();
					if (iAddThisItem == 2) pTitle = t.entityelement[e].eleprof.name_s.Get();
					if (iAddThisItem == 3) pTitle = pPassedInTitle;
					if (iAddThisItem == 4) pTitle = t.entityprofile[entid].hasweapon_s.Get();
					if (iAddThisItem == 5) pTitle = t.entityelement[e].eleprof.hasweapon_s.Get();
					pItem->collectionFields.push_back(pTitle);
				}
				if (iKnownLabel == 1)
				{
					if (iAddThisItem == 4 || iAddThisItem == 5)
						pItem->collectionFields.push_back("None");
					else
						pItem->collectionFields.push_back(t.entitybank_s[entid].Get());
				}
				if (iKnownLabel == 2)
				{
					cstr pFinalImgFile = "";
					cstr localiconfile = "";
					if (iAddThisItem == 1) localiconfile = cstr("gamecore\\guns\\") + t.entityprofile[entid].isweapon_s + cstr("\\item.png");
					if (iAddThisItem == 2) localiconfile = t.entityprofile[entid].collectable.image.Get();
					if (iAddThisItem == 3) localiconfile = pPassedInImageFile;
					if (iAddThisItem == 4) localiconfile = cstr("gamecore\\guns\\") + t.entityprofile[entid].hasweapon_s + cstr("\\item.png");
					if (iAddThisItem == 5) localiconfile = cstr("gamecore\\guns\\") + t.entityelement[e].eleprof.hasweapon_s + cstr("\\item.png");
					if (FileExist(localiconfile.Get()) == 1)
					{
						// use locally specified icon
						pFinalImgFile = localiconfile;
					}
					else
					{
						// use default out of the box icon
						cstr entityfile = t.entitybank_s[entid];
						pFinalImgFile = get_rpg_imagefinalfile(entityfile);
					}
					pItem->collectionFields.push_back(pFinalImgFile);
				}
				if (iKnownLabel == 3)
				{
					LPSTR pDesc = "";
					if (iAddThisItem == 1) pDesc = t.entityprofile[entid].collectable.description.Get();
					if (iAddThisItem == 2) pDesc = t.entityprofile[entid].collectable.description.Get();
					if (iAddThisItem == 3) pDesc = pPassedInTitle;
					if (iAddThisItem == 4) pDesc = "";
					if (iAddThisItem == 5) pDesc = "";
					pItem->collectionFields.push_back(pDesc);
				}
				if (entid > 0)
				{
					if (iKnownLabel == 4) pItem->collectionFields.push_back(t.entityprofile[entid].collectable.cost);
					if (iKnownLabel == 5) pItem->collectionFields.push_back(t.entityprofile[entid].collectable.value);
					if (iKnownLabel == 6) pItem->collectionFields.push_back(t.entityprofile[entid].collectable.container.Get());
					if (iKnownLabel == 7) pItem->collectionFields.push_back(t.entityprofile[entid].collectable.ingredients.Get());
				}
				else
				{
					if (iKnownLabel == 4) pItem->collectionFields.push_back("10");
					if (iKnownLabel == 5) pItem->collectionFields.push_back("5");
					if (iKnownLabel == 6) pItem->collectionFields.push_back("none");
					if (iKnownLabel == 7) pItem->collectionFields.push_back("none");
				}
				if (iKnownLabel == 8)
				{
					if (iAddThisItem == 1 || iAddThisItem == 4 || iAddThisItem == 5)
					{
						char pWeaponStyle[MAX_PATH];
						if (iAddThisItem == 1) sprintf(pWeaponStyle, "weapon=%s", t.entityprofile[entid].isweapon_s.Get());
						if (iAddThisItem == 4) sprintf(pWeaponStyle, "weapon=%s", t.entityprofile[entid].hasweapon_s.Get());
						if (iAddThisItem == 5) sprintf(pWeaponStyle, "weapon=%s", t.entityelement[e].eleprof.hasweapon_s.Get());
						pItem->collectionFields.push_back(pWeaponStyle);
					}
					else
					{
						pItem->collectionFields.push_back(t.entityprofile[entid].collectable.style.Get());
					}
				}
			}
			else
			{
				// empty field
				pItem->collectionFields.push_back("none");
			}
		}
		return true;
	}
	else
	{
		return false;
	}
}

bool fill_rpg_item_defaults(collectionItemType* pItem, int entid, int e)
{
	return fill_rpg_item_defaults_passedin(pItem, entid, e, NULL, NULL);
}

bool fill_rpg_quest_defaults(collectionQuestType* pItem, char* pName)
{
	pItem->collectionFields.clear();
	for (int l = 0; l < g_collectionQuestLabels.size(); l++)
	{
		int iKnownLabel = -1;
		LPSTR pLabel = g_collectionQuestLabels[l].Get();
		if (stricmp(pLabel, "title") == NULL) iKnownLabel = 0;
		if (stricmp(pLabel, "type") == NULL) iKnownLabel = 51;
		if (stricmp(pLabel, "image") == NULL) iKnownLabel = 2;
		if (stricmp(pLabel, "desc1") == NULL) iKnownLabel = 52;
		if (stricmp(pLabel, "desc2") == NULL) iKnownLabel = 53;
		if (stricmp(pLabel, "desc3") == NULL) iKnownLabel = 54;
		if (stricmp(pLabel, "object") == NULL) iKnownLabel = 55;
		if (stricmp(pLabel, "receiver") == NULL) iKnownLabel = 56;
		if (stricmp(pLabel, "level") == NULL) iKnownLabel = 57;
		if (stricmp(pLabel, "points") == NULL) iKnownLabel = 58;
		if (stricmp(pLabel, "value") == NULL) iKnownLabel = 59;
		if (stricmp(pLabel, "status") == NULL) iKnownLabel = 60;
		if (stricmp(pLabel, "activate") == NULL) iKnownLabel = 61;
		if (stricmp(pLabel, "quantity") == NULL) iKnownLabel = 62;
		if (stricmp(pLabel, "endmap") == NULL) iKnownLabel = 63;
		
		if (iKnownLabel >= 0)
		{
			if (iKnownLabel == 0)
			{
				LPSTR pTitle = pName;
				pItem->collectionFields.push_back(pTitle);
			}
			if (iKnownLabel == 51)
			{
				pItem->collectionFields.push_back("collect");
			}
			if (iKnownLabel == 2)
			{
				cstr pFinalImgFile = get_rpg_imagefinalfile("imagebank\\HUD Library\\RPG\\quest_scroll.png");
				pItem->collectionFields.push_back(pFinalImgFile);
			}
			if (iKnownLabel == 52) pItem->collectionFields.push_back("none");
			if (iKnownLabel == 53) pItem->collectionFields.push_back("none");
			if (iKnownLabel == 54) pItem->collectionFields.push_back("none");
			if (iKnownLabel == 55) pItem->collectionFields.push_back("none");
			if (iKnownLabel == 56) pItem->collectionFields.push_back("none");
			if (iKnownLabel == 57) pItem->collectionFields.push_back("1");
			if (iKnownLabel == 58) pItem->collectionFields.push_back("100");
			if (iKnownLabel == 59) pItem->collectionFields.push_back("100");
			if (iKnownLabel == 60) pItem->collectionFields.push_back("inactive");
			if (iKnownLabel == 61) pItem->collectionFields.push_back("none");
			if (iKnownLabel == 62) pItem->collectionFields.push_back("1");
			if (iKnownLabel == 63) pItem->collectionFields.push_back("none");
		}
		else
		{
			// empty field
			pItem->collectionFields.push_back("none");
		}
	}
	return true;
}

void refresh_rpg_parents_of_items(void)
{
	for (int n = 0; n < g_collectionList.size(); n++)
	{
		if (g_collectionList[n].collectionFields.size() > 1)
		{
			// also, ensure the parent now in the library shares some attributes in case want to add new collectable items newly to a level
			int entid = g_collectionList[n].iEntityID;
			if (entid > 0 && entid < t.entityprofile.size())
			{
				// all collectables in list are collectables, and resources are always favoured if flagged
				int e = g_collectionList[n].iEntityElementE;
				int iCollectableValue = 0;
				if (e > 0 && e < t.entityelement.size())
				{
					if (t.entityelement[e].eleprof.isProjectGlobal == 0)
					{
						iCollectableValue = t.entityelement[e].eleprof.iscollectable;
					}
				}
				if (iCollectableValue < 1) iCollectableValue = 1;
				if (iCollectableValue > t.entityprofile[entid].iscollectable) t.entityprofile[entid].iscollectable = iCollectableValue;
			}
		}
	}
}

bool refresh_collection_from_entities(bool bLoadingLevel)
{
#ifdef OPTICK_ENABLE
	OPTICK_EVENT();
#endif

	// must ALWAYS add missing weapons to collection list, user does not manually add these
	char pRefreshLogCount[MAX_PATH];
	sprintf(pRefreshLogCount, "Refresh Collection From Entities: %d", g.entityelementmax);
	timestampactivity(0, pRefreshLogCount);
    // Automatic discovery must not add to or pick an arbitrary member of a
    // committed shared-title group. Only explicit resolution can change it.
    const bool sharedDiscoveryOwner = !g_shadowProjectFile.empty() &&
        stricmp(ShadowProjectFile(Storyboard.gamename).c_str(), g_shadowProjectFile.c_str()) == 0;
    std::set<std::string> deferredSharedTitles;
    auto deferSharedWeapon = [&](const char* title, const char* weapon) {
        if (!sharedDiscoveryOwner || !title || !*title) return false;
        for (const auto& row : g_shadowTemplates)
        {
            const auto& saved = row.second;
            if (saved.equivalentDefinitionCount < 2 || stricmp(saved.title.c_str(), title) != 0) continue;
            if (deferredSharedTitles.insert(saved.title).second)
                OutputDebugStringA((std::string("IG COLLECTION: shared weapon discovery deferred; explicit resolution required | title=") +
                    saved.title + " | weapon=" + weapon + "\n").c_str());
            return true;
        }
        return false;
    };
	for (int e = 1; e <= g.entityelementlist && e < t.entityelement.size(); e++)
	{
        const auto& source = t.entityelement[e];
		int entid = source.bankindex;
        if (!source.maintype || entid <= 0 || entid > g.entidmaster ||
            entid >= t.entityprofile.size() || entid >= t.entitybank_s.size()) continue;
        if (!bLoadingLevel && (source.iWasSpawnedInGame > 0 || source.iIsSmarkobjectDummyObj ||
            (source.x == -99999 && source.y == -99999 && source.z == -99999))) continue;
		if (entid > 0)
		{
			bool bHoldingWeaponOnly = false;
			bool bHaveThisWeaponInList = false;
			LPSTR pThisWeaponName = t.entityprofile[entid].isweapon_s.Get();
			if (strlen(pThisWeaponName) == 0)
			{
				pThisWeaponName = t.entityelement[e].eleprof.hasweapon_s.Get();
				bHoldingWeaponOnly = true;
			}
			if (strlen(pThisWeaponName) > 0)
			{
				// find weapon in list
				int iCollectionListIndex = -1;
				cstr thisWeaponTitle = gun_names_tonormal(pThisWeaponName);
				for (int n = 0; n < g_collectionList.size(); n++)
				{
					if (g_collectionList[n].collectionFields.size() > 8)
					{
						// primary method to check style field for true weapon reference
						LPSTR pCollectionItemWeaponPath = g_collectionList[n].collectionFields[8].Get();
						if (strnicmp(pCollectionItemWeaponPath, "weapon=", 7) == NULL)
						{
							if (stricmp(pThisWeaponName, pCollectionItemWeaponPath + 7) == NULL)
							{
								bHaveThisWeaponInList = true;
								iCollectionListIndex = n;
								break;
							}
						}
						else
						{
							// fallback is item title (though not fool proof it preserves previous system for now)
							// but maybe leads to false positives if future weapons have same name as others (i.e pistol)
							// so do extra checks for older style weapons having NONE and NONE in PROFILE and STYLE
							if (stricmp (g_collectionList[n].collectionFields[8].Get(), "none") == NULL)
							{
								LPSTR pCollectionItemTitle = g_collectionList[n].collectionFields[0].Get();
								if (strlen(pCollectionItemTitle) > 0)
								{
									if (stricmp(thisWeaponTitle.Get(), pCollectionItemTitle) == NULL)
									{
										bHaveThisWeaponInList = true;
										iCollectionListIndex = n;
										break;
									}
								}
							}
						}
					}
				}
				if (bHaveThisWeaponInList == true)
				{
					// have the weapon, but if is not connected to a real inlevel object, can assign this now
					if (iCollectionListIndex != -1)
					{
                        if (deferSharedWeapon(g_collectionList[iCollectionListIndex].collectionFields[0].Get(), pThisWeaponName))
                            continue;
						// can assign this now if the entity found is the actual weapon
						if (bHoldingWeaponOnly == false)
						{
							if (g_collectionList[iCollectionListIndex].iEntityID == 0)
							{
								g_collectionList[iCollectionListIndex].iEntityID = entid;
								g_collectionList[iCollectionListIndex].iEntityElementE = e;
							}
						}

						// and save to collection list
						extern bool g_bChangedGameCollectionList;
						g_bChangedGameCollectionList = true;
					}
				}
				else
				{
					if (bLoadingLevel == true)
					{
						// not adding when this is called while loading the level as it would create a never-ending sequence of
						// detecting a weapon, adding to list, manually deleting TSV entry, deleting level entry, then re-adding when level loaded
						// so skipping this add will allow users to delete TSV weapon entries and level instances to FULLY remove the old weapon
					}
					else
					{
						// weapon not in list, add it (isweapon or hasweapon)
						bool bValid = false;
						collectionItemType collectionitem;
						if (bHoldingWeaponOnly == true)
						{
							// add just the weapon indicated
							bValid = fill_rpg_item_defaults(&collectionitem, 0, e); // uses iAddThisItem mode 5 (weapon in eleprof)
						}
						else
						{
							// entity itself is the collectible
							bValid = fill_rpg_item_defaults(&collectionitem, entid, e);
						}
						if (bValid && collectionitem.collectionFields.size() > 8)
						{
                            // The new item's authored title can differ from
                            // gun_names_tonormal(), which was used for lookup.
                            if (deferSharedWeapon(collectionitem.collectionFields[0].Get(), pThisWeaponName))
                                continue;
							g_collectionList.push_back(collectionitem);
                            OutputDebugStringA((std::string("IG COLLECTION: discovered weapon=") +
                                pThisWeaponName + " title=" + collectionitem.collectionFields[0].Get() + "\n").c_str());
                            g_bChangedGameCollectionList = true;
						}
                        else
                            OutputDebugStringA((std::string("IG COLLECTION: weapon discovery failed for ") +
                                pThisWeaponName + "\n").c_str());
					}
				}
			}
		}
	}

	// replace any default images with correct paths
	for (int n = 0; n < g_collectionList.size(); n++)
	{
		if (g_collectionList[n].collectionFields.size() > 2)
		{
			if (stricmp(g_collectionList[n].collectionFields[2].Get(), "default") == NULL)
			{
				cstr entityfile = "";
				LPSTR pFind = g_collectionList[n].collectionFields[0].Get();
				for (int ee = 1; ee < g.entityelementmax; ee++)
				{
					LPSTR pThisEnt = t.entityelement[ee].eleprof.name_s.Get();
					if (stricmp (pThisEnt, pFind) == NULL)
					{
						int entid = t.entityelement[ee].bankindex;
						entityfile = t.entitybank_s[entid].Get();
						break;
					}
				}
				if (strlen(entityfile.Get()) > 0)
				{
					g_collectionList[n].collectionFields[2] = get_rpg_imagefinalfile(entityfile);
				}
			}
		}
	}

    // Bind only a live entity with the requested title and asset. Do not stop
    // at stale slots, or overwrite an explicit profile with a different model.
    bool bNeedMoreEntitiesLoading = false;
    for (int n = 0; n < (int)g_collectionList.size(); ++n)
    {
        auto& item = g_collectionList[n];
        if (item.collectionFields.size() < 2 || !item.collectionFields[0].Len()) continue;
        const char* title = item.collectionFields[0].Get();
        int matchingTitles = 0;
        for (auto& other : g_collectionList)
            if (other.collectionFields.size() > 1 && stricmp(other.collectionFields[0].Get(), title) == 0)
                ++matchingTitles;
        if (matchingTitles != 1)
        {
            if (bLoadingLevel) item.iEntityElementE = 0;
            bNeedMoreEntitiesLoading = true;
            OutputDebugStringA("IG COLLECTION: ambiguous definition title; skipped refresh\n");
            continue;
        }
        const char* profile = item.collectionFields[1].Get();
        bool legacy = !*profile || stricmp(profile, "default") == 0 || stricmp(profile, "none") == 0;
        if (bLoadingLevel && MetadataOnlyWeapon(item))
        {
            item.iEntityID = 0;
            item.iEntityElementE = 0;
            bNeedMoreEntitiesLoading = true;
            continue;
        }
        bool found = false;
        for (int e = 1; e <= g.entityelementlist && e < t.entityelement.size(); ++e)
        {
            int bank = t.entityelement[e].bankindex;
            if (t.entityelement[e].maintype == 0 || bank <= 0 || bank > g.entidmaster ||
                bank >= t.entitybank_s.size()) continue;
            if (stricmp(t.entityelement[e].eleprof.name_s.Get(), title) != 0) continue;
            if (!legacy && stricmp(t.entitybank_s[bank].Get(), profile) != 0) continue;
            if (stricmp(profile, "default") == 0) item.collectionFields[1] = t.entitybank_s[bank];
            item.iEntityID = bank;
            item.iEntityElementE = e;
            found = true;
            break;
        }
        if (!found)
        {
            // Runtime/editor refresh may see a temporarily extracted source; leave
            // that lifecycle to the template-save audit. On load, resolve afresh.
            if (bLoadingLevel)
            {
                item.iEntityElementE = 0;
                item.iEntityID = 0;
            }
            bNeedMoreEntitiesLoading = true;
        }
    }

	// for init on each game project, where is the INGAME HUD screen (can change as working in storyboard after initial opening)
	extern int FindLuaScreenNode(char* name);
	t.game.ingameHUDScreen = FindLuaScreenNode("HUD0");

	// return true if some entities missing during refresh (causes a load elsewhere)
	return bNeedMoreEntitiesLoading;
}

int find_rpg_collectionindex (char* pName)
{
	int collectionID = 0;
	for (int n = 0; n < g_collectionList.size(); n++)
	{
		if (g_collectionList[n].collectionFields.size() > 0)
		{
			if (stricmp(pName, g_collectionList[n].collectionFields[0].Get()) == NULL)
			{
				collectionID = 1 + n;
				break;
			}
		}
	}
	return collectionID;
}

bool bQuestEditor_Window = false;
extern bool bImGuiGotFocus;
extern int refresh_gui_docking;
extern bool bDigAHoleToHWND;
int current_quest_selection = 0;
std::vector<collectionQuestType> g_collectionQuestList_backup;
bool bGotQuestChanges = false;
extern int iLibraryStingReturnToID;
extern int iSelectedLibraryStingReturnID;
extern cstr sMakeDefaultSelecting;
extern cstr sSelectedLibrarySting;
extern bool g_bChangedGameCollectionList;
extern int g_iIconImageInPropertiesLastEntIndex;
extern int g_iIconImageInProperties;
extern cstr g_iconImageInPropertiesLastName_s;
extern float fPropertiesColoumWidth;


int getNextUniqueQuestNumber()
{
	int highestNumber = 0;

	for (auto& quest : g_collectionQuestList)
	{
		if (quest.collectionFields.size() > 0)
		{
			std::string find = quest.collectionFields[0].Get();
			if (find.rfind("Quest ", 0) == 0)
			{
				try
				{
					int questNumber = std::stoi(find.substr(6));
					if (questNumber > highestNumber)
					{
						highestNumber = questNumber;
					}
				}
				catch (const std::exception& e) {
					continue;
				}
			}
		}
	}
	return highestNumber + 1;
}

bool bLastQuestEditor_Window = false;
bool bDelayedQuestEditor_Window = false;

void ProcessQuestEditor(void)
{
	if (bLastQuestEditor_Window != bQuestEditor_Window)
	{
		if (bGotQuestChanges)
		{
			if (current_quest_selection > 0 && current_quest_selection < g_collectionQuestList_backup.size())
			{
				int iAction = askBoxCancel("You have unsaved changes, save now ?", "Quest Editor Confirmation"); //1==Yes 2=Cancel 0=No
				if (iAction == 1)
				{
					int iCollectionItemIndex = current_quest_selection;

					g_collectionQuestList[iCollectionItemIndex] = g_collectionQuestList_backup[iCollectionItemIndex];
					save_rpg_system_quests(Storyboard.gamename);
					extern int iTriggerMessageFrames;
					extern char cSmallTriggerMessage[MAX_PATH];
					extern bool bTriggerSmallMessage;
					sprintf(cSmallTriggerMessage, "Quest has been saved!");
					iTriggerMessageFrames = 120;
					bTriggerSmallMessage = true;
					bGotQuestChanges = false;
				}
			}
		}

		//PE: Update DLUA quest settings when closing window.
		extern int fpe_current_loaded_script;
		fpe_current_loaded_script = -1;
		bLastQuestEditor_Window = bQuestEditor_Window;
	}

	if (g_collectionQuestLabels.size() == 0)
		return;
	if (!bQuestEditor_Window)
		return;

	float fs = ImGui::CalcTextSize("#").x;
	float but_gadget_size = ImGui::GetFontSize() * 12.0;

	if (refresh_gui_docking == 1)
	{
		ImGui::SetNextWindowSize(ImVec2(57 * ImGui::GetFontSize(), 50 * ImGui::GetFontSize()), ImGuiCond_Always);
		ImGui::SetNextWindowPosCenter(ImGuiCond_Always);
	}
	else
	{
		ImGui::SetNextWindowSize(ImVec2(57 * ImGui::GetFontSize(), 50 * ImGui::GetFontSize()), ImGuiCond_Once);
		ImGui::SetNextWindowPosCenter(ImGuiCond_Once);
	}

	static float fLastContentWidth = 0;
	static ImVec2 vLastWindowSize = ImVec2(0, 0);
	if (refresh_gui_docking >= 3)
	{
		if (fLastContentWidth > 0 && fLastContentWidth < 700.0f && vLastWindowSize.y > 0)
		{
			ImGui::SetNextWindowSize(ImVec2(700.0f, vLastWindowSize.y), ImGuiCond_Always);
		}
	}

	ImGuiWindowFlags window_flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings;
	if (bDigAHoleToHWND) window_flags |= ImGuiWindowFlags_ForceRender;

	ImGui::Begin("Quest Editor", &bQuestEditor_Window, window_flags);

	ImGuiWindow* bwindow = ImGui::GetCurrentWindow(); // ImGui::FindWindowByName("Save New Level##Storyboard");
	if (bDigAHoleToHWND && bwindow)
		bwindow->DrawList->AddCallback((ImDrawCallback)10, NULL); //force render.

	float columns_width[10];

	ImGui::Columns(7, "questeditorlistview");

	static bool bInitColumns = true;
	if (bInitColumns)
	{
		ImGui::SetColumnWidth(0, 200.0f);
		ImGui::SetColumnWidth(1, 90.0f);
		ImGui::SetColumnWidth(2, 110.0f);
		ImGui::SetColumnWidth(3, 90.0f);
		ImGui::SetColumnWidth(4, 90.0f);
		ImGui::SetColumnWidth(5, 90.0f);
		ImGui::SetColumnWidth(6, 200.0f);
		bInitColumns = false;
	}
	for(int i = 0; i < 7; i++)
		columns_width[i] = ImGui::GetColumnWidth(i);
	ImGui::Text("Title"); ImGui::NextColumn();
	ImGui::Text("Type"); ImGui::NextColumn();
	ImGui::Text("Object"); ImGui::NextColumn();
	ImGui::Text("Level"); ImGui::NextColumn();
	ImGui::Text("Qty"); ImGui::NextColumn();
	ImGui::Text("Status"); ImGui::NextColumn();
	ImGui::Text("End Map"); ImGui::NextColumn();
	ImGui::Columns(1);
	ImGui::Separator();

	#define TITLE_FIELD 0
	#define TYPE_FIELD 1
	#define IMAGE_FIELD 2
	#define DESC1_FIELD 3
	#define DESC2_FIELD 4
	#define DESC3_FIELD 5
	#define OBJECT_FIELD 6
	#define RECEIVER_FIELD 7
	#define LEVEL_FIELD 8
	#define POINTS_FIELD 9
	#define VALUE_FIELD 10
	#define STATUS_FIELD 11
	#define ACTIVATE_FIELD 12
	#define QUANTITY_FIELD 13
	#define ENDMAP_FIELD 14

	ImVec2  label_size = ImGui::CalcTextSize("#", NULL, true);
	static float line_height = (label_size.y + 4.0f);
	uint32_t entries = 5;
	float child_height = (line_height * entries);

	ImGui::BeginChild("##questscrollingregion", ImVec2(0, child_height),false , ImGuiWindowFlags_AlwaysVerticalScrollbar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize);
	float w = ImGui::GetContentRegionAvailWidth();
	ImGuiWindow* window = ImGui::GetCurrentWindow();

	static float clipYMin, clipYMax;
	clipYMin = window->DC.CursorPos.y;

	//PE: Calc exact line height.
	ImVec2 cpos = ImGui::GetCursorPos();
	ImGui::ItemSize(label_size);
	line_height = ImGui::GetCursorPos().y - cpos.y;
	ImGui::SetCursorPos(cpos);

	ImGui::Columns(7, "editorlistviewentries",false);
	for (int i = 0; i < 7; i++ )
		ImGui::SetColumnWidth(i,columns_width[i]);

	char unique[80];
	strcpy(unique, "##");
	if (current_quest_selection >= g_collectionQuestList.size())
		current_quest_selection = g_collectionQuestList.size() - 1;

	if (g_collectionQuestList_backup.empty() && g_collectionQuestList.size() > 0)
		g_collectionQuestList_backup = g_collectionQuestList;

	for (int n = 0; n < g_collectionQuestList.size(); n++)
	{
		if (g_collectionQuestList[n].collectionFields.size() > 0)
		{
			bool bSelected = false;
			if (n == current_quest_selection)
				bSelected = true;
			strcat(unique, std::to_string((n)).c_str());
			if (bSelected)
			{
				const ImU32 col = ImGui::GetColorU32(ImGuiCol_Header);
				ImVec2 pos = window->DC.CursorPos;
				pos.y += window->DC.CurrLineTextBaseOffset;
				ImVec2 size_draw(w - 18.0f, label_size.y); //-18.0f = scrollbar
				ImRect bb(pos, pos + size_draw);

				const float THICKNESS = 2.0f;
				const float DISTANCEX = 3.0f + THICKNESS * 0.5f;
				const float DISTANCE = THICKNESS * 0.5f;
				bb.Expand(ImVec2(DISTANCEX, DISTANCE));
				
				ImRect bbClip = bb;
				bbClip.Min.y = clipYMin + ImGui::GetScrollY();
				bbClip.Max.y = clipYMin + child_height + ImGui::GetScrollY();

				ImGui::PushClipRect(bbClip.Min, bbClip.Max, false);
				window->DrawList->AddRectFilled(bb.Min, bb.Max, col, 0);
				ImGui::PopClipRect();

			}
			ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0,0,0,0));

			int bret = ImGui::Selectable((g_collectionQuestList[n].collectionFields[TITLE_FIELD] + cstr(unique) + cstr("1")).Get(), &bSelected); ImGui::NextColumn();
			bret += ImGui::Selectable((g_collectionQuestList[n].collectionFields[TYPE_FIELD] + cstr(unique) + cstr("2")).Get(), &bSelected); ImGui::NextColumn();
			bret += ImGui::Selectable((g_collectionQuestList[n].collectionFields[OBJECT_FIELD] + cstr(unique) + cstr("3")).Get(), &bSelected); ImGui::NextColumn();
			bret += ImGui::Selectable((g_collectionQuestList[n].collectionFields[LEVEL_FIELD] + cstr(unique) + cstr("4")).Get(), &bSelected); ImGui::NextColumn();
			bret += ImGui::Selectable((g_collectionQuestList[n].collectionFields[QUANTITY_FIELD] + cstr(unique) + cstr("5")).Get(), &bSelected); ImGui::NextColumn();
			bret += ImGui::Selectable((g_collectionQuestList[n].collectionFields[STATUS_FIELD] + cstr(unique) + cstr("6")).Get(), &bSelected); ImGui::NextColumn();
			
			cstr tmp = g_collectionQuestList[n].collectionFields[ENDMAP_FIELD];
			if (tmp == "none")
				tmp = "Current Level";
			bret += ImGui::Selectable((tmp + cstr(unique) + cstr("7")).Get(), &bSelected); ImGui::NextColumn();
			ImGui::PopStyleColor();
			if (bret > 0)
			{
				if (bGotQuestChanges)
				{
					if (current_quest_selection > 0 && current_quest_selection < g_collectionQuestList_backup.size())
					{
						int iAction = askBoxCancel("You have unsaved changes, save now ?", "Quest Editor Confirmation"); //1==Yes 2=Cancel 0=No
						if (iAction == 1)
						{
							int iCollectionItemIndex = current_quest_selection;

							g_collectionQuestList[iCollectionItemIndex] = g_collectionQuestList_backup[iCollectionItemIndex];
							save_rpg_system_quests(Storyboard.gamename);
							extern int iTriggerMessageFrames;
							extern char cSmallTriggerMessage[MAX_PATH];
							extern bool bTriggerSmallMessage;
							sprintf(cSmallTriggerMessage, "Quest has been saved!");
							iTriggerMessageFrames = 120;
							bTriggerSmallMessage = true;
							bGotQuestChanges = false;
						}
					}
				}
				current_quest_selection = n;
				g_collectionQuestList_backup = g_collectionQuestList; //PE: Copy everything so we work on a backup.
				bGotQuestChanges = false;
				g_iIconImageInProperties = 0;
			}
		}
	}
	ImGui::Columns(1);
	ImGui::EndChild();
	ImGui::Separator();
	
	ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 2.0f);

	float px = (ImGui::GetContentRegionAvailWidth()) - 4.0f;
	px -= but_gadget_size;
	px += ImGui::GetCursorPosX();

	ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 1.0f);

	if (ImGui::StyleButton("Insert", ImVec2(but_gadget_size, 0)))
	{
		std::string newname = "Quest " + std::to_string(getNextUniqueQuestNumber());
		collectionQuestType item;
		fill_rpg_quest_defaults(&item, (char *) newname.c_str());
		int i = current_quest_selection + 1;
		if (current_quest_selection >= 0 && i <= g_collectionQuestList.size())
		{
			g_collectionQuestList.insert(g_collectionQuestList.begin() + i, item);
			current_quest_selection++;
		}
		else
		{
			g_collectionQuestList.push_back(item);
			current_quest_selection = g_collectionQuestList.size() - 1;
		}
		g_collectionQuestList_backup = g_collectionQuestList;
		bGotQuestChanges = false;
		g_iIconImageInProperties = 0;
	}
	if (current_quest_selection >= 0 && current_quest_selection < g_collectionQuestList.size())
	{
		ImGui::SameLine();
		if (ImGui::StyleButton("Delete", ImVec2(but_gadget_size, 0)))
		{
			int iAction = askBoxCancel("This will delete the selected quest, are you sure?", "Confirmation"); //1==Yes 2=Cancel 0=No
			if (iAction == 1)
			{
				g_collectionQuestList.erase(g_collectionQuestList.begin() + current_quest_selection);
				if (current_quest_selection >= g_collectionQuestList.size())
					current_quest_selection = g_collectionQuestList.size() - 1;
				g_collectionQuestList_backup = g_collectionQuestList;
				bGotQuestChanges = false;
				g_iIconImageInProperties = 0;
			}

		}
	}
	ImGui::SameLine();
	ImGui::SetCursorPosX(px);
	if (ImGui::StyleButton("Exit", ImVec2(but_gadget_size, 0)))
	{
		bQuestEditor_Window = false;
	}

	ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 1.0f);

	//-----------------------------------------------
	if (ImGui::StyleCollapsingHeader("Quest Settings", ImGuiTreeNodeFlags_DefaultOpen))
	{
		if (current_quest_selection != -1 && g_collectionQuestList_backup.size() == g_collectionQuestList.size())
		{
			ImGuiWindow* window = ImGui::GetCurrentWindow();
			int iCollectionItemIndex = current_quest_selection;
			ImGui::Columns(2, "questeditorcolumns2", false);  //false no border

			{
				int iEntityIndex = 0; //PE: TODO need the selected item here.
				int GetActiveEditorEntity(void);
				iEntityIndex = GetActiveEditorEntity();
				if (iEntityIndex >= t.entityelement.size())
				{
					iEntityIndex = 0;
				}
				int iMasterID = t.entityelement[iEntityIndex].bankindex;
				extern bool bDraggingActive;
				if (bDraggingActive && t.widget.pickedEntityIndex > 0 && t.gridentity > 0)
				{
					//PE: Keep displaying old info, while dragging a gridentity around.
					iMasterID = t.gridentity;
				}

				// show collectable details
				bool bQuestTypeIsCollect = false;
				ImGui::Indent(10);
				int iCount = g_collectionQuestList_backup[iCollectionItemIndex].collectionFields.size();
				for (int l = 0; l < iCount; l++)
				{
					int iKnownLabel = -1;
					LPSTR pLabel = "";
					pLabel = g_collectionQuestLabels[l].Get();
					if (stricmp(pLabel, "title") == NULL) iKnownLabel = 0;
					if (stricmp(pLabel, "image") == NULL) iKnownLabel = 2;
					if (stricmp(pLabel, "type") == NULL) iKnownLabel = 51;
					if (stricmp(pLabel, "desc1") == NULL) iKnownLabel = 52;
					if (stricmp(pLabel, "desc2") == NULL) iKnownLabel = 53;
					if (stricmp(pLabel, "desc3") == NULL) iKnownLabel = 54;
					if (stricmp(pLabel, "object") == NULL) iKnownLabel = 55;
					if (stricmp(pLabel, "receiver") == NULL) iKnownLabel = 56;
					if (stricmp(pLabel, "level") == NULL) iKnownLabel = 57;
					if (stricmp(pLabel, "points") == NULL) iKnownLabel = 58;
					if (stricmp(pLabel, "value") == NULL) iKnownLabel = 59;
					if (stricmp(pLabel, "status") == NULL) iKnownLabel = 60;
					if (stricmp(pLabel, "activate") == NULL) iKnownLabel = 61;
					if (stricmp(pLabel, "quantity") == NULL) iKnownLabel = 62;
					if (stricmp(pLabel, "endmap") == NULL) iKnownLabel = 63;
					if (iKnownLabel == 55)
					{
						ImGui::NextColumn();
					}
					if (iKnownLabel >= 0)
					{
						// Any tip
						LPSTR pShowTop = "";
						pShowTop = "Enter a value for this quest";
						if (iKnownLabel == 2) pShowTop = "Select an image that will be used to represent this quest in your HUD screens";
						if (iKnownLabel == 51) pShowTop = "Enter a quest type for the quest task";
						if (iKnownLabel == 52) pShowTop = "Enter a description for the quest task";
						if (iKnownLabel == 53) pShowTop = "Enter a description for the quest task";
						if (iKnownLabel == 54) pShowTop = "Enter a description for the quest task";
						if (iKnownLabel == 55) pShowTop = "Enter the name of an object that will represent the quest object";
						if (iKnownLabel == 56) pShowTop = "Enter the name of an object that will represent the quest receiver";
						if (iKnownLabel == 57) pShowTop = "Enter the player level required to activate this quest";
						if (iKnownLabel == 58) pShowTop = "Enter the number of XP points awarded when this quest is completed";
						if (iKnownLabel == 59) pShowTop = "Enter the money earned by completing this quest";
						if (iKnownLabel == 60) pShowTop = "Enter the initial status of this quest when the game starts";
						if (iKnownLabel == 61) pShowTop = "Enter the object to activate when this quest is completed";
						if (iKnownLabel == 62) pShowTop = "Enter a quantity associated with this quest";
						if (iKnownLabel == 63) pShowTop = "Enter the level name that this quest is active on";

						// Attrib Label
						if (iKnownLabel == 2)
						{
							// can change image
							LPSTR pImageLabel = "";
							pImageLabel = "Quest Icon Image";
							ImGui::TextCenter(pImageLabel);
							float w = ImGui::GetContentRegionAvailWidth();
							cstr UniqueCollectionItemImage = "##UniqueCollectionItemImage";
							if (iSelectedLibraryStingReturnID == window->GetID(UniqueCollectionItemImage.Get()))
							{
								g_collectionQuestList_backup[iCollectionItemIndex].collectionFields[l] = sSelectedLibrarySting.Get();
								g_bChangedGameCollectionList = true;
								sSelectedLibrarySting = "";
								iSelectedLibraryStingReturnID = -1; //disable.
								g_iIconImageInPropertiesLastEntIndex = -1;// trigger reload
							}

							int entid = 0;
							if (iEntityIndex > 0) entid = t.entityelement[iEntityIndex].bankindex;
							if (g_iIconImageInPropertiesLastEntIndex != iEntityIndex)
							{
								g_iIconImageInPropertiesLastEntIndex = iEntityIndex;
								g_iconImageInPropertiesLastName_s = "";
								if (entid > 0) g_iconImageInPropertiesLastName_s = t.entitybank_s[entid];
								g_iIconImageInProperties = 0;
							}
							else
							{
								if (entid > 0)
								{
									// even if sale element index, can delete and quickly create another collectable in same index slot, need to be aware of this
									if (strcmp(g_iconImageInPropertiesLastName_s.Get(), t.entitybank_s[entid].Get()) != NULL)
									{
										g_iconImageInPropertiesLastName_s = t.entitybank_s[entid];
										g_iIconImageInProperties = 0;
									}
								}
							}
							LPSTR pIconImageInProperties = "";
							pIconImageInProperties = g_collectionQuestList_backup[iCollectionItemIndex].collectionFields[l].Get();

							if (g_iIconImageInProperties == 0)
							{
								if (FileExist(pIconImageInProperties) == 0)
								{
									// image specified does not exist, original file could have moved/deleted, so revert to default
									pIconImageInProperties = "default";
								}
								cstr actualImgFile_s = "";
								if (stricmp(pIconImageInProperties, "default") == NULL)
								{
									// replace with actual img file if viewing property
									cstr entityfile = "noentityselected";
									if(iMasterID > 0)
										entityfile = t.entitybank_s[iMasterID];
									actualImgFile_s = get_rpg_imagefinalfile(entityfile);
									pIconImageInProperties = actualImgFile_s.Get();
									g_collectionQuestList_backup[iCollectionItemIndex].collectionFields[l] = pIconImageInProperties;
									g_bChangedGameCollectionList = true;
								}
								g_iIconImageInProperties = g.iconimagebankoffset;
								if (GetImageExistEx(g_iIconImageInProperties) == 1) DeleteImage(g_iIconImageInProperties);
								image_setlegacyimageloading(true);
								if (FileExist(pIconImageInProperties) == 1)
								{
									// actual icon image
									LoadImage(pIconImageInProperties, g_iIconImageInProperties);
								}
								else
								{
									// specified image not found, use placeholder
									pIconImageInProperties = "imagebank\\HUD Library\\MAX\\object.png";
									LoadImage(pIconImageInProperties, g_iIconImageInProperties);
								}
								image_setlegacyimageloading(false);
							}
							int iTextureID = g_iIconImageInProperties;
							ImVec2 ImageSize = ImVec2((ImGui::GetWindowContentRegionWidth()*0.5f) - 34.0f, ImGui::GetFontSize());
							float centerx = ImageSize.x;
							ID3D11ShaderResourceView* lpTexture = GetImagePointerView(iTextureID);
							if (lpTexture)
							{
								float img_w = ImageWidth(iTextureID);
								float img_h = ImageHeight(iTextureID);
								ImageSize.y = img_h * (ImageSize.x / img_w);
								if (ImageSize.y > 220)
								{
									ImageSize.y = 220;
									ImageSize.x = img_w * (ImageSize.y / img_h);
								}
								if (ImageSize.y > img_h && ImageSize.x > img_h)
								{
									ImageSize.y = img_h;
									ImageSize.x = img_h;
								}
							}

							ImVec2 vImagePos = ImGui::GetCursorPos();
							centerx = vImagePos.x + ((centerx * 0.5f) - (ImageSize.x * 0.5f));
							vImagePos.x = centerx;
							ImGui::SetCursorPosX(centerx);
							ImGui::Dummy(ImageSize);
							ImVec4 color = ImVec4(1.0, 1.0, 1.0, 1.0);
							ImVec4 back_color = ImVec4(0.2, 0.2, 0.2, 0.75);

							extern cstr sStartLibrarySearchString;
							extern bool bExternal_Entities_Window;
							extern int iDisplayLibraryType;
							if (ImGui::IsItemHovered())
							{
								color.w = 0.75;
								if (ImGui::IsMouseReleased(0))
								{
									sStartLibrarySearchString = "Icon";
									bExternal_Entities_Window = true;
									iDisplayLibraryType = 2; //Image
									iLibraryStingReturnToID = window->GetID(UniqueCollectionItemImage.Get());
									bGotQuestChanges = true;
								}
							}
							
							ImVec2 img_pos = ImGui::GetWindowPos() + vImagePos;
							img_pos.y -= ImGui::GetScrollY();
							window->DrawList->AddRectFilled(img_pos, img_pos + ImageSize, ImGui::GetColorU32(back_color));
							if (lpTexture)
							{
								window->DrawList->AddImage((ImTextureID)lpTexture, img_pos, img_pos + ImageSize, ImVec2(0, 0), ImVec2(1, 1), ImGui::GetColorU32(color));
							}
							else
							{
								window->DrawList->AddRectFilled(img_pos, img_pos + ImageSize, ImGui::GetColorU32(color));
							}
							lpTexture = GetImagePointerView(TOOL_PENCIL); //Add pencil
							if (lpTexture)
							{
								ImVec2 vDrawPos;// = { ImGui::GetCursorScreenPos().x + (ImGui::GetContentRegionAvail().x - 30.0f) ,ImGui::GetCursorScreenPos().y - ImageSize.y - 3.0f };
								vDrawPos = img_pos + ImVec2(ImageSize.x - 20.0f, 4.0f);
								window->DrawList->AddImage((ImTextureID)lpTexture, vDrawPos, vDrawPos + ImVec2(16, 16), ImVec2(0, 0), ImVec2(1, 1), ImGui::GetColorU32(ImVec4(1, 1, 1, 1)));
							}
							if (ImGui::IsItemHovered() && pShowTop) ImGui::SetTooltip(pShowTop);
						}
						else
						{
							if (iKnownLabel == 63)
							{
								char cTmpInput[MAX_PATH];
								char title[MAX_PATH] = "none";
								char preview[MAX_PATH];

								strcpy(cTmpInput, g_collectionQuestList_backup[iCollectionItemIndex].collectionFields[l].Get());
								strcpy(preview, cTmpInput);
								if (stricmp(cTmpInput, "none") == 0)
								{
									strcpy(title, "Current Level");
									strcpy(preview, title);
								}

								ImGui::PushItemWidth(-10);

								ImGui::TextCenter("End Map");

								if (ImGui::BeginCombo("##SELECTLEVELCOMBO", preview))
								{
									bool bSelected = false;
									if (stricmp(cTmpInput, "none") == 0)
									{
										bSelected = true;
									}
									if (ImGui::Selectable(title, &bSelected))
									{
										g_collectionQuestList_backup[iCollectionItemIndex].collectionFields[l] = "none";
										bGotQuestChanges = true;
									}

									for (int i = 0; i < STORYBOARD_MAXNODES; i++)
									{
										if (Storyboard.Nodes[i].used && strlen(Storyboard.Nodes[i].level_name) > 0)
										{
											title[0] = 0;
											int offset = 0;
											if (strstr(Storyboard.Nodes[i].level_name, "mapbank"))
												offset = 8;
											strcpy(title, Storyboard.Nodes[i].level_name + offset);
											if(strlen(title) > 4)
												title[strlen(title) - 4] = 0;
											ImGui::PushID(92679 + i);
											bSelected = false;
											if (stricmp(cTmpInput, title) == 0)
											{
												bSelected = true;
											}
											if (ImGui::Selectable(title,&bSelected))
											{
												g_collectionQuestList_backup[iCollectionItemIndex].collectionFields[l] = title;
												bGotQuestChanges = true;
											}
											ImGui::PopID();
										}
									}
									ImGui::EndCombo();
								}
								ImGui::PopItemWidth();
								
							}
							else if (iKnownLabel == 51)
							{
								// drop down to make life easier
								char cTmpInput[MAX_PATH];
								strcpy(cTmpInput, g_collectionQuestList_backup[iCollectionItemIndex].collectionFields[l].Get());
								const char* items[] = { "Collect", "Destroy", "Deliver", "Activate" };
								int item_current = 0;
								if (stricmp(cTmpInput, "collect") == NULL) item_current = 0;
								if (stricmp(cTmpInput, "destroy") == NULL) item_current = 1;
								if (stricmp(cTmpInput, "deliver") == NULL) item_current = 2;
								if (stricmp(cTmpInput, "activate") == NULL) item_current = 3;
								ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX(), ImGui::GetCursorPosY() + 3));
								ImGui::TextCenter("Quest Type");
								//ImGui::SameLine();
								ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX(), ImGui::GetCursorPosY() - 3));
								//ImGui::SetCursorPos(ImVec2(fPropertiesColoumWidth, ImGui::GetCursorPosY()));
								ImGui::PushItemWidth(-10);
								if (ImGui::Combo("##combostaticQuestType2", &item_current, items, IM_ARRAYSIZE(items)))
								{
									bGotQuestChanges = true;
									if (item_current == 0) g_collectionQuestList_backup[iCollectionItemIndex].collectionFields[l] = "collect";
									if (item_current == 1) g_collectionQuestList_backup[iCollectionItemIndex].collectionFields[l] = "destroy";
									if (item_current == 2) g_collectionQuestList_backup[iCollectionItemIndex].collectionFields[l] = "deliver";
									if (item_current == 3) g_collectionQuestList_backup[iCollectionItemIndex].collectionFields[l] = "activate";
								}
								ImGui::PopItemWidth();

								// optional quantity property only applicable to some quest types
								if (item_current == 0)
								{
									// later in loop we use this flag to allow quantity to show
									bQuestTypeIsCollect = true;
								}
							}
							else
							{
								// good old typing out your entry
								bool bAllowEditing = true;
								if (iKnownLabel == 1) bAllowEditing = false;
								if (t.entityprofile[iMasterID].isweapon > 0 && iKnownLabel >= 7) bAllowEditing = false;
								if (iKnownLabel == 62 && bQuestTypeIsCollect == false) bAllowEditing = false;
								if (bAllowEditing == true)
								{
									char pNameOfAttrib[MAX_PATH];
									strcpy(pNameOfAttrib, "Quest ");
									char pCap[2];
									pCap[0] = pLabel[0];
									pCap[1] = 0;
									strupr(pCap);
									strcat(pNameOfAttrib, pCap);
									strcat(pNameOfAttrib, pLabel + 1);
									ImGui::TextCenter(pNameOfAttrib);
									ImGui::PushItemWidth(-10);
									char cTmpInput[MAX_PATH];
									strcpy(cTmpInput, g_collectionQuestList_backup[iCollectionItemIndex].collectionFields[l].Get());
									int inputFlags = 0;
									char pNameOfAttribUnique[MAX_PATH];
									strcpy(pNameOfAttribUnique, "##CollectableItem");
									strcat(pNameOfAttribUnique, pLabel);
									if (ImGui::InputText(pNameOfAttribUnique, &cTmpInput[0], 1024, inputFlags))
									{
										g_collectionQuestList_backup[iCollectionItemIndex].collectionFields[l] = cTmpInput;
										bImGuiGotFocus = true;
										g_bChangedGameCollectionList = true;
										bGotQuestChanges = true;
									}
									if (ImGui::IsItemHovered() && pShowTop) ImGui::SetTooltip(pShowTop);
									if (ImGui::MaxIsItemFocused()) bImGuiGotFocus = true;
									ImGui::PopItemWidth();
								}
							}
						}
					}
				}

				ImGui::Text("");
				if (strlen(Storyboard.gamename) > 0)
				{
					if (Storyboard.project_readonly != 1)
					{
						float px = (ImGui::GetWindowContentRegionWidth() * 0.5f) - 24.0f;
						px -= but_gadget_size;
						ImGui::SetCursorPosX(ImGui::GetCursorPosX() + px);

						bool changes = bGotQuestChanges;
						if (!changes)
						{
							ImGui::PushItemFlag(ImGuiItemFlags_Disabled, true);
							ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
						}

						if (ImGui::StyleButton("Save", ImVec2(but_gadget_size, 0)))
						{
							g_collectionQuestList[iCollectionItemIndex] = g_collectionQuestList_backup[iCollectionItemIndex];
							save_rpg_system_quests(Storyboard.gamename);
							extern int iTriggerMessageFrames;
							extern char cSmallTriggerMessage[MAX_PATH];
							extern bool bTriggerSmallMessage;
							sprintf(cSmallTriggerMessage, "Quest has been saved!");
							iTriggerMessageFrames = 120;
							bTriggerSmallMessage = true;
							bGotQuestChanges = false;
						}

						if (!changes)
						{
							ImGui::PopItemFlag();
							ImGui::PopStyleVar();
						}

					}
					else
						ImGui::Text("Error: read only storyboard.");
				}
				else
				{
					ImGui::Text("Error: No storyboard found.");
				}
			}
			ImGui::Indent(-10);
			ImGui::Columns(1);
		}
	}

	ImGui::Text("");
	ImVec2 ws = ImGui::GetWindowSize();
	ImGui::Indent();
	if (ImGui::GetCursorPosY() < ws.y - (fs * 4))
		ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX(), ws.y - (fs * 4) + ImGui::GetScrollY()));

	vLastWindowSize = ImGui::GetWindowSize();
	fLastContentWidth = ImGui::GetContentRegionAvailWidth();

	bImGuiGotFocus = true;

	ImGui::End();
	if (bDigAHoleToHWND && bwindow)
		bwindow->DrawList->AddCallback((ImDrawCallback)11, NULL); //disable force render.

}
