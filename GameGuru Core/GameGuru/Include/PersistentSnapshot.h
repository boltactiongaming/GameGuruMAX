#pragma once

// Phase 5A: versioned, bounded, deterministic item-session snapshot.
// Decoding builds independent registries; it never alters gameplay state.
#include "PersistentItemRegistry.h"
#include "PersistentContainerRegistry.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <unordered_set>
#include <utility>
#include <stdexcept>
#include <type_traits>
#include <cstdint>

namespace PersistentSnapshot
{
    using GuidSet = std::unordered_set<GUID, PersistentGUIDHash, PersistentGUIDEqual>;
    using LevelPaths = std::unordered_map<GUID, std::string, PersistentGUIDHash, PersistentGUIDEqual>;
    using Origins = std::unordered_map<GUID, GUID, PersistentGUIDHash, PersistentGUIDEqual>;
    using Bytes = std::vector<std::uint8_t>;
    constexpr size_t MaxBytes = 64u * 1024u * 1024u;
    constexpr size_t MaxRecords = 250000;
    constexpr size_t MaxString = 4096;
    struct Session
    {
        GUID player{}, project{}, level{};
        PersistentItemRegistry items;
        PersistentContainerRegistry containers;
        LevelPaths levels;
        Origins origins;
    };

    inline bool ValidString(const std::string& s)
    {
        return !s.empty() && s.size() <= MaxString && s.find('\0') == std::string::npos;
    }
    inline bool Validate(const Session& s, const GuidSet& definitions)
    {
        if (IsPersistentGUIDEmpty(s.player) || IsPersistentGUIDEmpty(s.project) ||
            IsPersistentGUIDEmpty(s.level) || IsEqualGUID(s.player,s.project) ||
            !s.levels.count(s.level) || !s.items.AuditIntegrity() ||
            s.items.Count() > MaxRecords || s.containers.Count() > MaxRecords ||
            s.levels.size() > MaxRecords || s.origins.size() > MaxRecords) return false;
        std::unordered_set<std::string> paths;
        for (const auto& row : s.levels)
            if (IsPersistentGUIDEmpty(row.first) || !ValidString(row.second) || !paths.insert(row.second).second) return false;
        std::unordered_map<std::string, ContainerScope> scopes;
        for (const auto& row : s.containers.Records())
        {
            const auto& c = row.second;
            if (!IsEqualGUID(row.first,c.containerGUID) || !ValidString(c.name) ||
                IsPersistentGUIDEmpty(c.containerGUID) || IsPersistentGUIDEmpty(c.ownerGUID)) return false;
            if (c.scope == ContainerScope::Player ? !IsEqualGUID(c.ownerGUID,s.player) :
                c.scope == ContainerScope::Project ? !IsEqualGUID(c.ownerGUID,s.project) :
                c.scope == ContainerScope::Level ? !s.levels.count(c.ownerGUID) : true) return false;
            // Entity-owned containers have no supported runtime binding yet.
            const auto* found = s.containers.FindByOwner(c.scope,c.ownerGUID,c.name);
            if (!found || !IsEqualGUID(found->containerGUID,c.containerGUID)) return false;
            std::string name=c.name;
            for(auto& ch:name) if(ch>='A' && ch<='Z') ch=static_cast<char>(ch-'A'+'a');
            if ((name=="inventory:player" || name=="inventory:hotkeys") && c.scope!=ContainerScope::Player) return false;
            auto inserted=scopes.emplace(name,c.scope);
            if(!inserted.second && inserted.first->second!=c.scope) return false;
        }
        for (const auto& row : s.items.Records())
        {
            const auto& i = row.second;
            const auto& l = i.location;
            if (l.type != ItemLocationType::Destroyed && !definitions.count(i.definitionGUID)) return false;
            if (l.type == ItemLocationType::World && !s.levels.count(l.levelGUID)) return false;
            if (l.type == ItemLocationType::Container && !s.containers.Contains(l.containerGUID)) return false;
            if (!std::isfinite(l.x)||!std::isfinite(l.y)||!std::isfinite(l.z)||
                !std::isfinite(l.rx)||!std::isfinite(l.ry)||!std::isfinite(l.rz)) return false;
        }
        for (const auto& row : s.origins)
            if (!s.items.Contains(row.first) || !s.levels.count(row.second)) return false;
        return true;
    }

    inline std::uint32_t CRC(const Bytes& b, size_t n)
    {
        std::uint32_t crc=0xffffffffu;
        for(size_t i=0;i<n;++i)
        {
            crc^=b[i];
            for(int j=0;j<8;++j) crc=(crc>>1) ^ ((crc&1u)?0xedb88320u:0u);
        }
        return ~crc;
    }
    struct Writer
    {
        Bytes b;
        void byte(std::uint8_t v) { if(b.size()>=MaxBytes) throw std::length_error("snapshot too large"); b.push_back(v); }
        void u32(std::uint32_t v) { for(int j=0;j<4;++j) byte(static_cast<std::uint8_t>(v>>(j*8))); }
        void guid(const GUID& v) {
            u32(v.Data1); byte(static_cast<std::uint8_t>(v.Data2));byte(static_cast<std::uint8_t>(v.Data2>>8));
            byte(static_cast<std::uint8_t>(v.Data3));byte(static_cast<std::uint8_t>(v.Data3>>8));
            for(auto x:v.Data4) byte(x);
        }
        void real(float v) { static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559,"IEEE float required"); std::uint32_t bits;std::memcpy(&bits,&v,4);u32(bits); }
        void str(const std::string& v) { u32(static_cast<std::uint32_t>(v.size()));for(unsigned char ch:v) byte(ch); }
    };
    struct Reader
    {
        const Bytes& b; size_t p=0, end;
        explicit Reader(const Bytes& in):b(in),end(in.size()-4){}
        std::uint8_t byte() { if(p>=end) throw std::runtime_error("truncated snapshot");return b[p++]; }
        std::uint32_t u32() { std::uint32_t v=0;for(int j=0;j<4;++j)v|=static_cast<std::uint32_t>(byte())<<(8*j);return v; }
        GUID guid() { GUID v{};v.Data1=u32();v.Data2=byte();v.Data2|=static_cast<unsigned short>(byte())<<8;v.Data3=byte();v.Data3|=static_cast<unsigned short>(byte())<<8;for(auto& x:v.Data4)x=byte();return v; }
        float real() { auto bits=u32();float v;std::memcpy(&v,&bits,4);return v; }
        size_t count() { auto v=u32();if(v>MaxRecords)throw std::runtime_error("record limit");return v; }
        int nonnegative() { auto v=u32();if(v>0x7fffffffu)throw std::runtime_error("integer range");return static_cast<int>(v); }
        int slot() { auto v=u32();if(v==0xffffffffu)return -1;if(v>0x7fffffffu)throw std::runtime_error("slot range");return static_cast<int>(v); }
        std::string str() { auto n=u32();if(!n||n>MaxString||n>end-p)throw std::runtime_error("string length");std::string s(reinterpret_cast<const char*>(b.data()+p),n);p+=n;if(!ValidString(s))throw std::runtime_error("invalid string");return s; }
    };
    // Sort by canonical GUID fields, not hash iteration order.
    inline bool GuidLess(const GUID& a,const GUID& b)
    {
        if(a.Data1!=b.Data1)return a.Data1<b.Data1;
        if(a.Data2!=b.Data2)return a.Data2<b.Data2;
        if(a.Data3!=b.Data3)return a.Data3<b.Data3;
        return std::memcmp(a.Data4,b.Data4,8)<0;
    }
    template<class Map> inline std::vector<const typename Map::value_type*> Sorted(const Map& map)
    {
        std::vector<const typename Map::value_type*> rows;
        rows.reserve(map.size());for(const auto& row:map)rows.push_back(&row);
        std::sort(rows.begin(),rows.end(),[](const auto* a,const auto* b){return GuidLess(a->first,b->first);});return rows;
    }
    inline bool Encode(const Session& s,const GuidSet& defs,Bytes& out)
    {
        try
        {
            if(!Validate(s,defs))return false;
            Writer w;for(auto c:std::string("GGPS"))w.byte(static_cast<std::uint8_t>(c));w.u32(1);
            w.guid(s.player);w.guid(s.project);w.guid(s.level);
            w.u32(static_cast<std::uint32_t>(s.levels.size()));
            w.u32(static_cast<std::uint32_t>(s.origins.size()));
            w.u32(static_cast<std::uint32_t>(s.containers.Count()));
            w.u32(static_cast<std::uint32_t>(s.items.Count()));
            for(auto r:Sorted(s.levels)){w.guid(r->first);w.str(r->second);}
            for(auto r:Sorted(s.origins)){w.guid(r->first);w.guid(r->second);}
            for(auto r:Sorted(s.containers.Records())){const auto& c=r->second;w.guid(c.containerGUID);w.guid(c.ownerGUID);w.byte(static_cast<std::uint8_t>(c.scope));w.str(c.name);}
            for(auto r:Sorted(s.items.Records()))
            {
                const auto& i=r->second;const auto& l=i.location;
                w.guid(i.instanceGUID);w.guid(i.definitionGUID);w.u32(static_cast<std::uint32_t>(i.quantity));w.byte(static_cast<std::uint8_t>(l.type));
                w.guid(l.levelGUID);w.guid(l.containerGUID);w.u32(static_cast<std::uint32_t>(l.slot));
                w.real(l.x);w.real(l.y);w.real(l.z);w.real(l.rx);w.real(l.ry);w.real(l.rz);
            }
            w.u32(CRC(w.b,w.b.size()));out.swap(w.b);return true;
        }
        catch(...){return false;}
    }
    inline bool Decode(const Bytes& in,const GuidSet& defs,Session& out)
    {
        try
        {
            // Publication is to a detached session only; never bypass a live integrity latch.
            if(in.size()<76 || in.size()>MaxBytes || out.items.IsIntegrityBlocked())return false;
            size_t n=in.size()-4;std::uint32_t expected=0;
            for(int j=0;j<4;++j)expected|=static_cast<std::uint32_t>(in[n+j])<<(j*8);
            if(CRC(in,n)!=expected)return false;
            Reader r(in);for(auto c:std::string("GGPS"))if(r.byte()!=static_cast<std::uint8_t>(c))return false;
            if(r.u32()!=1)return false;
            Session s;s.player=r.guid();s.project=r.guid();s.level=r.guid();
            const auto nl=r.count(),no=r.count(),nc=r.count(),ni=r.count();
            for(size_t j=0;j<nl;++j){auto g=r.guid();auto p=r.str();if(!s.levels.emplace(g,std::move(p)).second)return false;}
            for(size_t j=0;j<no;++j){auto g=r.guid();auto l=r.guid();if(!s.origins.emplace(g,l).second)return false;}
            for(size_t j=0;j<nc;++j){PersistentContainer c;c.containerGUID=r.guid();c.ownerGUID=r.guid();c.scope=static_cast<ContainerScope>(r.byte());c.name=r.str();if(!s.containers.Register(c))return false;}
            for(size_t j=0;j<ni;++j)
            {
                PersistentItemInstance i;i.instanceGUID=r.guid();i.definitionGUID=r.guid();i.quantity=r.nonnegative();
                auto& l=i.location;l.type=static_cast<ItemLocationType>(r.byte());l.levelGUID=r.guid();l.containerGUID=r.guid();l.slot=r.slot();
                l.x=r.real();l.y=r.real();l.z=r.real();l.rx=r.real();l.ry=r.real();l.rz=r.real();
                if(!s.items.Register(i))return false;
            }
            if(r.p!=r.end || !Validate(s,defs))return false;
            // Standard-allocator registry maps move without allocating. Keep the
            // destination unchanged on all parse/validation failures.
            static_assert(std::is_nothrow_move_assignable<Session>::value,"snapshot publication must not throw");
            out=std::move(s);return true;
        }
        catch(...){return false;}
    }
}

// Native integration; definitions must come from the current committed project.
bool CapturePersistentSessionSnapshot(PersistentSnapshot::Session&, PersistentSnapshot::GuidSet&);
bool ReadPersistentSnapshotFile(const char*,const PersistentSnapshot::GuidSet&,PersistentSnapshot::Session&);
bool WritePersistentSnapshotFile(const char*,const PersistentSnapshot::Session&,const PersistentSnapshot::GuidSet&);
bool RunPersistentSessionSnapshotQA();
