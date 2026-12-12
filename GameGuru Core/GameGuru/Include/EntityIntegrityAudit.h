#pragma once
// Include after gameguru.h. Diagnostics only; no repair or GUID generation.
#include "M-RPG.h"
#include "PersistentGUID.h"
#include <sstream>
#include <iomanip>
#include <set>
#include <locale>
extern GUID g_currentLevelGUID;
inline std::string IntegrityEscape(const char* s)
{
    std::string result;
    if (!s) return result;
    for (; *s; ++s) {
        switch (*s) {
        case '\\': result += "\\\\"; break;
        case '\t': result += "\\t"; break;
        case '\r': result += "\\r"; break;
        case '\n': result += "\\n"; break;
        default: result += *s; break;
        }
    }
    return result;
}
inline void DumpEntityIntegritySnapshot(const char* stage)
{
    // Enable temporarily for detailed entity identity diagnostics.
    static constexpr bool enabled = false;
    if (!enabled) return;
    static unsigned long sequence = 0;
    std::ostringstream log;
    log.imbue(std::locale::classic());
    log << std::setprecision(9);
    log << "IG\tBEGIN\t" << ++sequence << '\t' << stage
        << '\t' << PersistentGUIDToString(g_currentLevelGUID)
        << '\t' << IntegrityEscape(t.elementsfilename_s.Get())
        << "\tlist=" << g.entityelementlist << "\tmax=" << g.entityelementmax
        << "\tsize=" << t.entityelement.size() << "\tcapacity=" << t.entityelement.capacity()
        << "\tstorage=" << static_cast<const void*>(t.entityelement.data()) << '\n';
    OutputDebugStringA(log.str().c_str());
    std::set<std::string> identities;
    for (size_t e = 1; e < t.entityelement.size() && e <= static_cast<size_t>(g.entityelementlist > 0 ? g.entityelementlist : 0); ++e) {
        auto& item = t.entityelement[e];
        if (item.bankindex <= 0) continue;
        auto& profile = item.eleprof;
        auto guid = PersistentGUIDToString(item.persistentGUID);
        bool duplicate = !guid.empty() && !identities.insert(guid).second;
        log.str(""); log.clear();
        log << "IG\tENTITY\t" << e << '\t' << guid << '\t' << item.bankindex
            << '\t' << IntegrityEscape(profile.name_s.Get()) << '\t' << IntegrityEscape(profile.aimain_s.Get())
            << '\t' << profile.physics << '\t' << profile.iscollectable << '\t' << profile.isProjectGlobal
            << '\t' << profile.quantity << '\t' << profile.spawnatstart << '\t' << item.x << '\t' << item.y << '\t' << item.z
            << '\t' << item.rx << '\t' << item.ry << '\t' << item.rz << '\t' << item.obj
            << '\t' << item.maintype << '\t' << item.specialentityloadflag
            << '\t' << (duplicate ? "DUPLICATE_GUID" : "")
            << '\t' << (static_cast<size_t>(item.bankindex) >= t.entityprofile.size() ? "BANK_OUT_OF_RANGE" : "") << '\n';
        OutputDebugStringA(log.str().c_str());
    }
    for (size_t b = 1; b < t.entityprofile.size() && b <= static_cast<size_t>(g.entidmaster > 0 ? g.entidmaster : 0); ++b) {
        auto& profile = t.entityprofile[b];
        log.str(""); log.clear();
        log << "IG\tBANK\t" << b
            << '\t' << IntegrityEscape(profile.aimain_s.Get()) << '\t' << profile.physics
            << '\t' << profile.iscollectable << '\t' << profile.quantity << '\n';
        OutputDebugStringA(log.str().c_str());
    }
    for (int master = 0; master < 2; ++master) {
        auto& list = master ? g_collectionMasterList : g_collectionList;
        for (size_t i = 0; i < list.size(); ++i) {
            auto& row = list[i];
            log.str(""); log.clear();
            log << "IG\t" << (master ? "MASTER" : "COLLECTION") << '\t' << i << '\t'
                << PersistentGUIDToString(row.definitionGUID) << '\t' << row.iEntityID << '\t' << row.iEntityElementE;
            for (auto& field : row.collectionFields) log << '\t' << IntegrityEscape(field.Get());
            log << '\n'; OutputDebugStringA(log.str().c_str());
        }
    }
    OutputDebugStringA("IG\tEND\n");
}
