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
    return p.capture.macro<=MacroKey::Numpad0 && validKey(p.keys.stop) && validKey(p.keys.edit) && p.keys.edit!=p.keys.stop &&
           p.pauseApps.size()<=64 && std::all_of(p.pauseApps.begin(),p.pauseApps.end(),appName);
}
bool validDocks(const Settings& s) {
    if(s.docks.size()>maxDocks)return false;
    for(const auto& d:s.docks) {
        for(const auto& earlier:s.docks) {
            if(&earlier==&d)break;
            if(d.edge==Edge::None || earlier.front!=d.front || earlier.edge!=d.edge)continue;
            const bool disjoint=(earlier.band==Band::First && d.band==Band::Last) ||
                                (earlier.band==Band::Last && d.band==Band::First);
            if(!disjoint)return false;
        }
        if(d.id.size()!=16 || d.id.find_first_not_of("0123456789abcdef")!=d.id.npos ||
           d.id==s.front || d.id==s.rear || d.edge>Edge::None || d.band>Band::Last ||
           dockFor(s,d.id)!=&d)return false;
    }
    return true;
}
// Trim an outer band to its largest continuous visible interval. In
// particular the notebook often hides the centre of the bottom edge.
bool addSeams(Layout& g,const Settings& s,const Screens& screens) {
    if(!validDocks(s))return false;
    for(const auto& dock:s.docks) {
        auto extra=findScreen(screens,dock.id);
        if(!extra || dock.edge==Edge::None)continue;
        auto host=dock.front?g.front:g.rear;
        auto guest=extra->area;
        if(guest.width()<32 || guest.height()<32 || guest.overlaps(g.rear) || guest.overlaps(g.front))return false;
        auto edge=dock.edge;
        const bool alongY=side(edge);
        double first=alongY?host.t:host.l,last=alongY?host.b:host.r;
        const auto length=last-first;
        if(dock.band==Band::First)last-=std::ceil(length/2);
        if(dock.band==Band::Last)first+=std::floor(length/2);
        if(dock.band==Band::Middle){first+=std::floor(length/4);last-=std::ceil(length/4);}
        if(!dock.front) {
            std::vector<std::pair<double,double>> cuts;
            auto consider=[&](Rect r) {
                if((edge==Edge::Left && r.l<=host.l) || (edge==Edge::Right && r.r>=host.r) ||
                   (edge==Edge::Top && r.t<=host.t) || (edge==Edge::Bottom && r.b>=host.b))
                    cuts.emplace_back(alongY?r.t:r.l,alongY?r.b:r.r);
            };
            consider(g.frame);
            for(auto block:g.extra)consider(block);
            std::sort(cuts.begin(),cuts.end());
            double left=first,best=first,width=0;
            auto offer=[&](double end){
                if(end-left>width){best=left;width=end-left;}
            };
            for(auto [a,b]:cuts) {
                if(a>=last)break;
                offer(a);left=std::max(left,b);
            }
            offer(last);first=best;last=first+width;
        }
        if(last-first<16)return false;
        for(const auto& other:g.seams) {
            if(other.guest.overlaps(guest) ||
               (other.host==host && other.edge==edge && other.first<last && first<other.last))return false;
        }
        g.seams.push_back({host,guest,edge,first,last});
    }
    return true;
}
void schema(const Settings& s) {
    require(validDocks(s));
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
Chord photoKey(MacroKey value) {
    switch(value) {
    case MacroKey::CtrlAltF9:return {MOD_CONTROL|MOD_ALT,VK_F9};
    case MacroKey::CtrlAltP:return {MOD_CONTROL|MOD_ALT,'P'};
    case MacroKey::F6:return {0,VK_F6};
    case MacroKey::F14:return {0,VK_F14};
    case MacroKey::Numpad0:return {0,VK_NUMPAD0};
    default:return {};
    }
}
std::wstring photoLabel(MacroKey key,bool window) {
    auto chord=photoKey(key);
    if(!chord.key)return L"Desligada";
    if(window)chord.mods|=MOD_SHIFT;
    if(chord.key=='P')return window?L"Ctrl + Alt + Shift + P":L"Ctrl + Alt + P";
    if(chord.key==VK_NUMPAD0)return window?L"Ctrl + Num 0":L"Num 0";
    return chordName(chord);
}
bool appName(std::wstring_view v) {
    if(v.size()<=4 || v.size()>160 || v.find_first_of(L"\\/:*?\"<>|")!=v.npos) return false;
    if(std::any_of(v.begin(),v.end(),[](wchar_t ch){return ch<32;})) return false;
    return _wcsnicmp(v.data()+v.size()-4,L".exe",4)==0;
}
Settings defaults(const Screens& screens) {
    Settings s;
    if(screens.size()<2) return s;
    for(auto& screen:screens) if(screen.primary) s.front=screen.id;
    if(s.front.empty()) s.front=screens.front().id;
    double largest=0;
    for(auto& screen:screens) {
        auto area=screen.area.width()*screen.area.height();
        if(screen.id!=s.front && area>largest) {s.rear=screen.id;largest=area;}
    }
    s.signature=pairKey(s,screens);
    return s;
}
std::string pairKey(const Settings& s,const Screens& screens) {
    auto front=findScreen(screens,s.front),rear=findScreen(screens,s.rear);
    if(!front || !rear || front==rear)return {};
    return fingerprint({*front,*rear});
}
const Dock* dockFor(const Settings& s,std::string_view id) {
    for(const auto& d:s.docks)if(d.id==id)return &d;
    return nullptr;
}
bool knownExtras(const Settings& s,const Screens& screens) {
    for(const auto& screen:screens)
        if(screen.id!=s.front && screen.id!=s.rear && !dockFor(s,screen.id))return false;
    return true;
}
bool connectScreen(Settings& s,const Screens& screens,Dock dock) {
    if(!findScreen(screens,dock.id))return false;
    Settings next=s;
    std::erase_if(next.docks,[&](const auto& x){return x.id==dock.id;});
    next.docks.push_back(std::move(dock));
    if(issue(next,screens)!=Issue::Ok)return false;
    s=std::move(next);return true;
}
bool suggestDocks(Settings& s,const Screens& screens) {
    auto rear=findScreen(screens,s.rear);
    if(!rear)return false;
    bool changed=false;
    for(const auto& screen:screens) {
        if(screen.id==s.front || screen.id==s.rear || dockFor(s,screen.id))continue;
        auto delta=screen.area.centre()-rear->area.centre();
        const auto x=delta.x<0?Edge::Left:Edge::Right,y=delta.y<0?Edge::Top:Edge::Bottom;
        const bool horizontal=std::abs(delta.x)>=std::abs(delta.y);
        for(auto edge:{horizontal?x:y,horizontal?y:x,opposite(x),opposite(y),Edge::None}) {
            if(connectScreen(s,screens,{screen.id,false,edge})) {changed=true;break;}
        }
    }
    return changed;
}
bool matches(const Settings& s,const Screens& screens) {
    return s.front!=s.rear && findScreen(screens,s.front) && findScreen(screens,s.rear) &&
           (s.signature==pairKey(s,screens) || s.signature==fingerprint(screens));
}
Issue issue(const Settings& s,const Screens& screens) {
    if(!matches(s,screens)) return Issue::Screen;
    if(!preferences(s)) return Issue::Parameters;
    auto rear=findScreen(screens,s.rear)->area,front=findScreen(screens,s.front)->area;
    auto valid=validate(rear,front,s.physical.geometry(),s.tuning);
    if(valid!=Issue::Ok || s.docks.empty())return valid;
    auto g=makeLayout(rear,front,s.physical.geometry(),s.tuning);
    return addSeams(g,s,screens)?Issue::Ok:Issue::Docking;
}
Layout compile(const Settings& s,const Screens& screens) {
    require(issue(s,screens)==Issue::Ok);
    auto g=makeLayout(findScreen(screens,s.rear)->area,findScreen(screens,s.front)->area,s.physical.geometry(),s.tuning);
    require(addSeams(g,s,screens));return g;
}
std::string encode(const Settings& s) {
    schema(s);
    JsonObject root,desk,physical,tuning,prefs;
    JsonArray extras,portals,exclusions;
    const bool customPhoto=s.prefs.capture!=CaptureKeys{};
    root.SetNamedValue(L"schema",JsonValue::CreateNumberValue(customPhoto?4:s.docks.empty()?2:3));
    if(!s.docks.empty() || customPhoto) {
        JsonArray docks;
        for(auto& d:s.docks) {
            JsonObject o;
            o.SetNamedValue(L"id",JsonValue::CreateStringValue(to_hstring(d.id)));
            o.SetNamedValue(L"front",JsonValue::CreateBooleanValue(d.front));
            o.SetNamedValue(L"edge",JsonValue::CreateNumberValue(index(d.edge)));
            o.SetNamedValue(L"band",JsonValue::CreateNumberValue(unsigned(d.band)));
            docks.Append(o);
        }
        root.SetNamedValue(L"docks",docks);
    }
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
    if(customPhoto) {
        prefs.SetNamedValue(L"print",JsonValue::CreateBooleanValue(p.capture.print));
        prefs.SetNamedValue(L"macro",JsonValue::CreateNumberValue(unsigned(p.capture.macro)));
    }
    root.SetNamedValue(L"preferences",prefs);
    return to_string(root.Stringify())+"\n";
}
Settings decode(std::string_view input) {
    require(!input.empty() && input.size()<=maxBytes && input.find('\0')==input.npos);
    if(input.starts_with("\xef\xbb\xbf")) input.remove_prefix(3);
    require(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,input.data(),int(input.size()),nullptr,0)>0);
    auto root=JsonObject::Parse(to_hstring(input));
    auto version=number(root.GetNamedNumber(L"schema"));
    require((root.Size()==5 && (version==1 || version==2)) || (root.Size()==6 && (version==3 || version==4)));
    auto desk=root.GetNamedObject(L"displays");
    auto physical=root.GetNamedObject(L"physical");
    auto tuning=root.GetNamedObject(L"cursor");
    auto prefs=root.GetNamedObject(L"preferences");
    require(desk.Size()==3 && physical.Size()==(version==1?5u:2u) && tuning.Size()==4 && prefs.Size()==(version==4?9u:7u));
    Settings s;
    s.signature=to_string(desk.GetNamedString(L"signature"));
    s.front=to_string(desk.GetNamedString(L"front"));s.rear=to_string(desk.GetNamedString(L"rear"));
    if(version==4) {
        s.prefs.capture.print=prefs.GetNamedBoolean(L"print");
        s.prefs.capture.macro=MacroKey(number(prefs.GetNamedNumber(L"macro")));
    }
    if(version>=3) {
        const auto docks=root.GetNamedArray(L"docks");
        require(docks.Size()<=maxDocks);
        for(auto item:docks) {
            auto o=item.GetObject();require(o.Size()==4);
            s.docks.push_back({to_string(o.GetNamedString(L"id")),o.GetNamedBoolean(L"front"),
                Edge(number(o.GetNamedNumber(L"edge"))),Band(number(o.GetNamedNumber(L"band")))});
        }
    }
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
