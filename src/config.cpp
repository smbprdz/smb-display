#include "config.hpp"
#include <algorithm>
#include <cmath>
#include <cwctype>
#include <fstream>
#include <stdexcept>
#include <windows.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>

namespace smb {
namespace fs=std::filesystem;
namespace {
using namespace winrt::Windows::Data::Json;
using winrt::to_hstring;
using winrt::to_string;
constexpr std::size_t maxBytes=65536;
void require(bool ok) { if(!ok) throw std::runtime_error("Invalid settings"); }
unsigned number(double x) {
    require(x>=0 && x<=65535 && std::floor(x)==x);
    return static_cast<unsigned>(x);
}
JsonArray rectangle(Rect r) {
    JsonArray arr;
    for(auto n:{r.l,r.t,r.r,r.b}) arr.Append(JsonValue::CreateNumberValue(n));
    return arr;
}
Rect coordinates(JsonArray const& a) {
    require(a.Size()==4);
    return {a.GetNumberAt(0),a.GetNumberAt(1),a.GetNumberAt(2),a.GetNumberAt(3)};
}
JsonArray shortcut(Chord k) {
    JsonArray a;
    a.Append(JsonValue::CreateNumberValue(k.mods));
    a.Append(JsonValue::CreateNumberValue(k.key));
    return a;
}
Chord fromShortcut(JsonArray const& a) {
    require(a.Size()==2);
    return {number(a.GetNumberAt(0)),number(a.GetNumberAt(1))};
}
bool preferences(const Settings& s) {
    const auto& p=s.prefs;
    return validKey(p.keys.stop) && validKey(p.keys.edit) && p.keys.edit!=p.keys.stop &&
           p.pauseApps.size()<=64 && std::all_of(p.pauseApps.begin(),p.pauseApps.end(),appName);
}
void schema(const Settings& s) {
    for(const auto* id:{&s.front,&s.rear,&s.signature})
        require(id->size()==16 && id->find_first_not_of("0123456789abcdef")==std::string::npos);
    require(s.front!=s.rear && preferences(s) && s.physical.extra.size()<=maxBlocks);
}
std::string read(const fs::path& path) {
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    require(bool(in));
    auto n=static_cast<std::streamoff>(in.tellg());
    require(n>0 && n<=static_cast<std::streamoff>(maxBytes));
    std::string s(static_cast<size_t>(n),'\0');
    in.seekg(0);in.read(s.data(),n);
    require(in.good());
    return s;
}
fs::path backup(fs::path p) { return p+=L".bak"; }
void writeAtomic(const fs::path& path,std::string_view bytes) {
    auto temp=path;
    temp+=L".tmp."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetTickCount64());
    auto h=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot create temporary file");
    DWORD written{};
    bool ok=WriteFile(h,bytes.data(),static_cast<DWORD>(bytes.size()),&written,nullptr) &&
            written==bytes.size() && FlushFileBuffers(h);
    if(!CloseHandle(h)) ok=false;
    if(!ok || !MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temp.c_str());throw std::runtime_error("Cannot commit settings");
    }
}
} // namespace

void writeDocument(const fs::path& file,std::string_view bytes) {writeAtomic(file,bytes);}
bool validKey(Chord k) {
    return k.mods<=7 && (k.mods&3)!=0 && k.key>=VK_F1 && k.key<=VK_F11;
}
std::wstring chordName(Chord k) {
    std::wstring r;
    if(k.mods&MOD_CONTROL) r+=L"Ctrl + ";
    if(k.mods&MOD_ALT) r+=L"Alt + ";
    if(k.mods&MOD_SHIFT) r+=L"Shift + ";
    return r+L"F"+std::to_wstring(k.key-VK_F1+1);
}
bool appName(std::wstring_view v) {
    if(v.size()<=4 || v.size()>160 || v.find_first_of(L"\\/:*?\"<>|")!=v.npos) return false;
    if(std::any_of(v.begin(),v.end(),[](wchar_t ch){return ch<32;})) return false;
    return _wcsnicmp(v.data()+v.size()-4,L".exe",4)==0;
}
Settings defaults(const Screens& screens) {
    Settings s;
    if(screens.size()<2) return s;
    s.signature=fingerprint(screens);
    for(auto& screen:screens) if(screen.primary) s.front=screen.id;
    if(s.front.empty()) s.front=screens.front().id;
    double largest=0;
    for(auto& screen:screens) {
        auto area=screen.area.width()*screen.area.height();
        if(screen.id!=s.front && area>largest) {s.rear=screen.id;largest=area;}
    }
    return s;
}
bool matches(const Settings& s,const Screens& screens) {
    return s.front!=s.rear && findScreen(screens,s.front) && findScreen(screens,s.rear) &&
           s.signature==fingerprint(screens);
}
Issue issue(const Settings& s,const Screens& screens) {
    if(!matches(s,screens)) return Issue::Screen;
    if(!preferences(s)) return Issue::Parameters;
    return validate(findScreen(screens,s.rear)->area,findScreen(screens,s.front)->area,s.physical.geometry(),s.tuning);
}
Layout compile(const Settings& s,const Screens& screens) {
    require(issue(s,screens)==Issue::Ok);
    return makeLayout(findScreen(screens,s.rear)->area,findScreen(screens,s.front)->area,s.physical.geometry(),s.tuning);
}
std::string encode(const Settings& s) {
    schema(s);
    JsonObject root,desk,physical,tuning,prefs;
    JsonArray extras,portals,exclusions;
    root.SetNamedValue(L"schema",JsonValue::CreateNumberValue(2));
    desk.SetNamedValue(L"signature",JsonValue::CreateStringValue(to_hstring(s.signature)));
    desk.SetNamedValue(L"front",JsonValue::CreateStringValue(to_hstring(s.front)));
    desk.SetNamedValue(L"rear",JsonValue::CreateStringValue(to_hstring(s.rear)));
    root.SetNamedValue(L"displays",desk);
    auto& c=s.physical;
    physical.SetNamedValue(L"notebook",rectangle(c.notebook));
    for(auto r:c.extra) extras.Append(rectangle(r));
    physical.SetNamedValue(L"blocks",extras);root.SetNamedValue(L"physical",physical);
    for(bool open:s.tuning.portals) portals.Append(JsonValue::CreateBooleanValue(open));
    tuning.SetNamedValue(L"portals",portals);
    tuning.SetNamedValue(L"speed",JsonValue::CreateNumberValue(s.tuning.speed));
    tuning.SetNamedValue(L"threshold",JsonValue::CreateNumberValue(s.tuning.threshold));
    tuning.SetNamedValue(L"hysteresis",JsonValue::CreateNumberValue(s.tuning.hysteresis));
    root.SetNamedValue(L"cursor",tuning);
    auto& p=s.prefs;
    prefs.SetNamedValue(L"magnets",JsonValue::CreateBooleanValue(p.magnets));
    prefs.SetNamedValue(L"labels",JsonValue::CreateBooleanValue(p.labels));
    prefs.SetNamedValue(L"rawEdges",JsonValue::CreateBooleanValue(p.rawEdges));
    prefs.SetNamedValue(L"pauseFullScreen",JsonValue::CreateBooleanValue(p.pauseFullScreen));
    for(auto& name:p.pauseApps) exclusions.Append(JsonValue::CreateStringValue(name));
    prefs.SetNamedValue(L"pauseApps",exclusions);
    prefs.SetNamedValue(L"emergency",shortcut(p.keys.stop));
    prefs.SetNamedValue(L"editor",shortcut(p.keys.edit));
    root.SetNamedValue(L"preferences",prefs);
    return to_string(root.Stringify())+"\n";
}
Settings decode(std::string_view input) {
    require(!input.empty() && input.size()<=maxBytes && input.find('\0')==input.npos);
    if(input.starts_with("\xef\xbb\xbf")) input.remove_prefix(3);
    require(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,input.data(),int(input.size()),nullptr,0)>0);
    auto root=JsonObject::Parse(to_hstring(input));
    auto version=number(root.GetNamedNumber(L"schema"));
    require(root.Size()==5 && (version==1 || version==2));
    auto desk=root.GetNamedObject(L"displays");
    auto physical=root.GetNamedObject(L"physical");
    auto tuning=root.GetNamedObject(L"cursor");
    auto prefs=root.GetNamedObject(L"preferences");
    require(desk.Size()==3 && physical.Size()==(version==1?5u:2u) && tuning.Size()==4 && prefs.Size()==7);
    Settings s;
    s.signature=to_string(desk.GetNamedString(L"signature"));
    s.front=to_string(desk.GetNamedString(L"front"));s.rear=to_string(desk.GetNamedString(L"rear"));
    auto& c=s.physical;
    if(version==1) {
        // Keep the last frame drawn by the user. A displaced former base
        // must not expand the notebook or leave a second, invisible obstacle.
        c.notebook=coordinates(physical.GetNamedArray(L"frame"));
        (void)coordinates(physical.GetNamedArray(L"face"));
        (void)coordinates(physical.GetNamedArray(L"base"));
        (void)physical.GetNamedBoolean(L"baseEnabled");
    } else c.notebook=coordinates(physical.GetNamedArray(L"notebook"));
    auto extras=physical.GetNamedArray(L"blocks");
    require(extras.Size()<=maxBlocks);
    for(auto item:extras) c.extra.push_back(coordinates(item.GetArray()));
    auto ports=tuning.GetNamedArray(L"portals");
    require(ports.Size()==3);
    for(unsigned i=0;i<3;++i) s.tuning.portals[i]=ports.GetBooleanAt(i);
    s.tuning.speed=tuning.GetNamedNumber(L"speed");
    s.tuning.threshold=tuning.GetNamedNumber(L"threshold");
    s.tuning.hysteresis=tuning.GetNamedNumber(L"hysteresis");
    auto& p=s.prefs;
    p.magnets=prefs.GetNamedBoolean(L"magnets");
    p.labels=prefs.GetNamedBoolean(L"labels");
    p.rawEdges=prefs.GetNamedBoolean(L"rawEdges");
    p.pauseFullScreen=prefs.GetNamedBoolean(L"pauseFullScreen");
    auto apps=prefs.GetNamedArray(L"pauseApps");
    require(apps.Size()<=64);
    for(auto item:apps) p.pauseApps.emplace_back(item.GetString());
    p.keys.stop=fromShortcut(prefs.GetNamedArray(L"emergency"));
    p.keys.edit=fromShortcut(prefs.GetNamedArray(L"editor"));
    schema(s);return s;
}
Loaded load(const fs::path& path,const Screens& screens) {
    auto other=backup(path);
    bool any=false;
    for(auto& file:{path,other}) {
        try {
            if(!fs::exists(file)) continue;
            any=true;
            Settings s=decode(read(file));
            if(!matches(s,screens)) return {defaults(screens),Source::Mismatch};
            if(issue(s,screens)==Issue::Ok)
                return {std::move(s),file==path?Source::Primary:Source::Backup};
        } catch(...) { any=true; }
    }
    return {defaults(screens),any?Source::Invalid:Source::Missing};
}
void save(const fs::path& path,const Settings& s,const Screens& screens) {
    require(issue(s,screens)==Issue::Ok);
    auto bytes=encode(s);
    require(issue(decode(bytes),screens)==Issue::Ok);
    std::string old;
    if (fs::exists(path)) {
        try {
            auto prior=read(path);
            auto previous=decode(prior);
            if(!matches(previous,screens) || issue(previous,screens)==Issue::Ok) old=std::move(prior);
        } catch(...) { /* Never overwrite a good backup with damaged data. */ }
    }
    if(!old.empty()) writeAtomic(backup(path),old);
    writeAtomic(path,bytes);
}
} // namespace smb
