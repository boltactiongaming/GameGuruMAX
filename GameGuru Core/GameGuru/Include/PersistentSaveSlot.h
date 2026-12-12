#pragma once
// Single-file save envelope: stock five-line header and Lua state, followed
// by a versioned, checksummed native payload. No independent sidecar commit.
#include "PersistentSnapshot.h"
namespace PersistentSaveSlot {
using namespace PersistentSnapshot;
constexpr size_t MaxLegacy=32u*1024u*1024u;
constexpr size_t MaxFile=MaxLegacy+2u*MaxBytes+128u;
struct Hotkey { GUID definition{}; int slot=-1; };
using WorldDeathSet = GuidSet;
using WorldDeathMap = std::unordered_map<GUID, WorldDeathSet, PersistentGUIDHash, PersistentGUIDEqual>;
using RenewableItemInstances = Origins;
using ContainerStock = std::unordered_map<GUID, GuidSet, PersistentGUIDHash, PersistentGUIDEqual>;
struct Data { Session session; std::string project, legacy, target; std::vector<Hotkey> hotkeys;
    WorldDeathMap worldDeaths; RenewableItemInstances renewables; ContainerStock stocked; };
// Saved death rows are separate from inventory identities. Every renewed
// instance must refer to a real authored spawn and a distinct registry record.
inline bool ValidateTimeline(const Data& d) {
    const auto& s=d.session;
    if(d.worldDeaths.size()>MaxRecords || d.renewables.size()>MaxRecords)return false;
    GuidSet dead, latest;
    size_t total=0;
    for(const auto& map:d.worldDeaths) {
        if(!s.levels.count(map.first)||map.second.empty()||map.second.size()>MaxRecords-total)return false;
        total+=map.second.size();
        for(const auto& guid:map.second)
            if(IsPersistentGUIDEmpty(guid)||s.items.Contains(guid)||!dead.insert(guid).second)return false;
    }
    for(const auto& row:d.renewables) {
        const auto origin=s.origins.find(row.first);
        const auto* original=s.items.Find(row.first);const auto* current=s.items.Find(row.second);
        if(origin==s.origins.end()||!s.levels.count(origin->second)||!original||!current||
            !IsEqualGUID(original->definitionGUID,current->definitionGUID)||
            s.origins.count(row.second)||!latest.insert(row.second).second)return false;
    }
    return true;
}
inline bool ValidateStock(const Data& d,const GuidSet& defs) {
    if(d.stocked.size()>MaxRecords)return false;
    size_t total=0;
    for(const auto& row:d.stocked) {
        if(!d.session.containers.Contains(row.first)||row.second.empty()||row.second.size()>MaxRecords-total)return false;
        total+=row.second.size();
        for(const auto& definition:row.second)if(!defs.count(definition)||IsPersistentGUIDEmpty(definition))return false;
    }
    return true;
}
inline std::string Lower(std::string s) { for(auto& c:s){if(c=='/')c='\\';if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');}return s; }
inline bool SafeTarget(const std::string& raw) {
    const auto s=Lower(raw); if(s.empty()||s.size()>=256||s.front()=='\\'||s.find(':')!=std::string::npos||s.find('\0')!=std::string::npos||s.find('\r')!=std::string::npos||s.find('\n')!=std::string::npos||s.size()<5||s.substr(s.size()-4)!=".fpm")return false;
    size_t p=0;while(p<s.size()){auto q=s.find('\\',p);auto part=s.substr(p,q==std::string::npos?q:q-p);if(part.empty()||part=="."||part=="..")return false;if(q==std::string::npos)break;p=q+1;}return true;
}
inline bool Header(const std::string& body,std::string& target) {
    if(body.empty()||body.size()>MaxLegacy||body.find('\0')!=std::string::npos)return false;
    size_t p=0;std::string lines[5];for(auto& line:lines){auto q=body.find('\n',p);if(q==std::string::npos)return false;line=body.substr(p,q-p);if(!line.empty()&&line.back()=='\r')line.pop_back();p=q+1;}
    if(lines[0]!="123"||lines[4]!="5"||!SafeTarget(lines[3]))return false;
    const std::string end="successful=1\n";if(body.size()<end.size()||body.compare(body.size()-end.size(),end.size(),end)!=0)return false;
    target=lines[3];return true;
}
inline bool Validate(const Data& d,const GuidSet& defs,const char** reason=nullptr) {
    if(reason)*reason=nullptr;
    auto fail=[&](const char* why){if(reason)*reason=why;return false;};
    std::string target;
    if(!Header(d.legacy,target)||target!=d.target)return fail("legacy header or target mismatch");
    if(!ValidString(d.project))return fail("invalid project name");
    if(!PersistentSnapshot::Validate(d.session,defs))return fail("registry snapshot validation failed");
    if(!ValidateTimeline(d))return fail("N3D timeline validation failed");
    if(!ValidateStock(d,defs))return fail("N4G container stock validation failed");
    const auto it=d.session.levels.find(d.session.level);if(it==d.session.levels.end())return fail("current level missing from snapshot");
    auto suffix=Lower(target);if(suffix.compare(0,8,"mapbank\\")!=0)suffix="mapbank\\"+suffix;
    suffix="\\"+suffix;auto path=Lower(it->second);if(path.size()<suffix.size()||path.compare(path.size()-suffix.size(),suffix.size(),suffix)!=0)return fail("saved map header does not match canonical map path");
    auto* player=d.session.containers.FindByOwner(ContainerScope::Player,d.session.player,"inventory:player");
    auto* hot=d.session.containers.FindByOwner(ContainerScope::Player,d.session.player,"inventory:hotkeys");
    if(!player||!hot)return fail("missing native player or hotkey container");
    if(d.hotkeys.size()>1024)return fail("too many metadata hotkeys");
    std::unordered_set<int> slots;for(const auto& h:d.hotkeys){if(h.slot<0||!defs.count(h.definition)||!slots.insert(h.slot).second)return fail("invalid or duplicate metadata hotkey");}
    for(const auto& row:d.session.items.Records())if(row.second.location.type==ItemLocationType::Container&&IsEqualGUID(row.second.location.containerGUID,hot->containerGUID)&&slots.count(row.second.location.slot))return fail("metadata hotkey overlaps physical inventory slot");
    return true;
}
inline std::uint32_t TextCRC(const std::string& s){Bytes b(s.begin(),s.end());return CRC(b,b.size());}
inline bool Encode(const Data& d,const GuidSet& defs,std::string& out){try{
    if(!Validate(d,defs))return false;Bytes snap;if(!PersistentSnapshot::Encode(d.session,defs,snap))return false;
    Writer w;w.u32(3);w.str(d.project);w.u32(TextCRC(d.legacy));w.u32(static_cast<std::uint32_t>(d.hotkeys.size()));for(const auto& h:d.hotkeys){w.guid(h.definition);w.u32(static_cast<std::uint32_t>(h.slot));}w.u32(static_cast<std::uint32_t>(snap.size()));for(auto x:snap)w.byte(x);
    // Deterministic order independent of hash insertion order.
    w.u32(static_cast<std::uint32_t>(d.worldDeaths.size()));
    for(auto row:Sorted(d.worldDeaths)) {
        w.guid(row->first);w.u32(static_cast<std::uint32_t>(row->second.size()));
        std::vector<GUID> ids(row->second.begin(),row->second.end());std::sort(ids.begin(),ids.end(),GuidLess);
        for(const auto& id:ids)w.guid(id);
    }
    w.u32(static_cast<std::uint32_t>(d.renewables.size()));
    for(auto row:Sorted(d.renewables)){w.guid(row->first);w.guid(row->second);}
    w.u32(static_cast<std::uint32_t>(d.stocked.size()));
    for(auto row:Sorted(d.stocked)) {
        w.guid(row->first);w.u32(static_cast<std::uint32_t>(row->second.size()));
        std::vector<GUID> ids(row->second.begin(),row->second.end());std::sort(ids.begin(),ids.end(),GuidLess);
        for(const auto& id:ids)w.guid(id);
    }
    if(w.b.size()>MaxBytes-4)return false;
    w.u32(CRC(w.b,w.b.size()));
    static const char* hex="0123456789abcdef";std::string s=d.legacy+"--GGPS5C:";s.reserve(s.size()+w.b.size()*2+1);for(auto x:w.b){s.push_back(hex[x>>4]);s.push_back(hex[x&15]);}s.push_back('\n');out.swap(s);return true;
}catch(...){return false;}}
inline int Digit(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;}
inline bool Decode(const std::string& text,const GuidSet& defs,const std::string& project,Data& out){try{
    if(text.size()>MaxFile||text.empty()||text.back()!='\n')return false;const std::string tag="\n--GGPS5C:";auto p=text.rfind(tag);if(p==std::string::npos)return false;size_t start=p+tag.size(),n=text.size()-start-1;if(n%2||n<24||n/2>MaxBytes)return false;
    Bytes b;b.reserve(n/2);for(size_t i=start;i<text.size()-1;i+=2){int a=Digit(text[i]),z=Digit(text[i+1]);if(a<0||z<0)return false;b.push_back(static_cast<std::uint8_t>((a<<4)|z));}
    size_t end=b.size()-4;std::uint32_t crc=0;for(int i=0;i<4;++i)crc|=static_cast<std::uint32_t>(b[end+i])<<(8*i);if(CRC(b,end)!=crc)return false;
    Reader r(b);if(r.u32()!=3)return false;Data d;d.project=r.str();if(d.project!=project)return false;d.legacy=text.substr(0,p+1);if(r.u32()!=TextCRC(d.legacy)||!Header(d.legacy,d.target))return false;
    auto count=r.count();if(count>1024)return false;for(size_t j=0;j<count;++j){Hotkey h;h.definition=r.guid();h.slot=r.nonnegative();d.hotkeys.push_back(h);}auto size=r.u32();if(size>r.end-r.p)return false;Bytes snap(b.begin()+r.p,b.begin()+r.p+size);r.p+=size;
    if(!PersistentSnapshot::Decode(snap,defs,d.session))return false;
    const auto maps=r.count();size_t total=0;
    for(size_t j=0;j<maps;++j){
        auto level=r.guid();auto count=r.count();if(!count||count>MaxRecords-total)return false;total+=count;
        WorldDeathSet deaths;for(size_t k=0;k<count;++k)if(!deaths.insert(r.guid()).second)return false;
        if(!d.worldDeaths.emplace(level,std::move(deaths)).second)return false;
    }
    const auto renewals=r.count();for(size_t j=0;j<renewals;++j){auto spawn=r.guid();auto instance=r.guid();if(!d.renewables.emplace(spawn,instance).second)return false;}
    const auto stocks=r.count();total=0;
    for(size_t j=0;j<stocks;++j) {
        const auto owner=r.guid();const auto count=r.count();if(!count||count>MaxRecords-total)return false;total+=count;
        GuidSet definitions;for(size_t k=0;k<count;++k)if(!definitions.insert(r.guid()).second)return false;
        if(!d.stocked.emplace(owner,std::move(definitions)).second)return false;
    }
    if(r.p!=r.end||!Validate(d,defs))return false;out=std::move(d);return true;
}catch(...){return false;}}
}
