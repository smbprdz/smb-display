#include "profiles.hpp"
#include <algorithm>
#include <cmath>
#include <cwctype>
#include <fstream>
#include <stdexcept>
#include <windows.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>

namespace smb::zones {
namespace fs=std::filesystem;
namespace {
using namespace winrt::Windows::Data::Json;
using winrt::to_hstring;
using winrt::to_string;
using Object=JsonObject;
using Array=JsonArray;
using Value=JsonValue;
constexpr auto maxFile=2*1024*1024;
void require(bool ok) {if(!ok) throw std::runtime_error("Invalid zone profile");}
unsigned number(double x,unsigned max) {
    require(x>=0 && x<=max && x==std::floor(x));return unsigned(x);
}
bool equal(const std::wstring& a,const std::wstring& b) {
    return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_EQUAL;
}
bool bounded(Rect r,double limitValue) {
    for(double x:{r.l,r.t,r.r,r.b})if(!std::isfinite(x) || std::abs(x)>limitValue)return false;
    return r.width()>.000001 && r.height()>.000001;
}
Array box(Rect r) {
    Array a;for(auto x:{r.l,r.t,r.r,r.b})a.Append(Value::CreateNumberValue(x));return a;
}
Rect rect(const Array& a) {
    require(a.Size()==4);return {a.GetNumberAt(0),a.GetNumberAt(1),a.GetNumberAt(2),a.GetNumberAt(3)};
}
void set(const Object& obj,const wchar_t* key,auto value) {
    using T=decltype(value);
    if constexpr(std::is_same_v<T,bool>)obj.SetNamedValue(key,Value::CreateBooleanValue(value));
    else if constexpr(std::is_arithmetic_v<T>)obj.SetNamedValue(key,Value::CreateNumberValue(double(value)));
    else if constexpr(std::is_same_v<T,Array> || std::is_same_v<T,Object>)obj.SetNamedValue(key,value);
    else obj.SetNamedValue(key,Value::CreateStringValue(winrt::hstring(value)));
}
Object profileObject(const Profile& p) {
    require(validProfile(p));
    Object o;Array items,rules;
    set(o,L"name",p.name);set(o,L"gap",p.gap);set(o,L"margin",p.margin);set(o,L"opacity",p.opacity);
    set(o,L"modifier",unsigned(p.modifier));set(o,L"enabled",p.enabled);set(o,L"magnets",p.magnets);
    set(o,L"adapt",p.adapt);set(o,L"reflow",p.reflow);set(o,L"restore",p.restore);
    set(o,L"maximize",p.maximize);set(o,L"remember",p.remember);
    for(auto& z:p.items) {
        Object item;
        if(!z.extra.empty())set(item,L"display",to_hstring(z.extra));
        set(item,L"id",z.id);set(item,L"name",z.name);set(item,L"front",z.front);
        set(item,L"locked",z.locked);set(item,L"aspect",z.aspect);set(item,L"color",z.color);
        set(item,L"anchor",unsigned(z.anchor));set(item,L"relative",box(z.unit));set(item,L"offsets",box(z.pixels));
        items.Append(item);
    }
    for(auto& r:p.rules) {
        Object item;set(item,L"application",r.app);set(item,L"zone",r.zone);rules.Append(item);
    }
    set(o,L"zones",items);set(o,L"rules",rules);return o;
}
Profile fromObject(const Object& o) {
    require(o.Size()==14);
    Profile p;
    p.name=o.GetNamedString(L"name");
    p.gap=int(number(o.GetNamedNumber(L"gap"),100));
    p.margin=int(number(o.GetNamedNumber(L"margin"),100));
    p.opacity=int(number(o.GetNamedNumber(L"opacity"),90));
    p.modifier=Modifier(number(o.GetNamedNumber(L"modifier"),unsigned(Modifier::Count)-1));
    p.enabled=o.GetNamedBoolean(L"enabled");p.magnets=o.GetNamedBoolean(L"magnets");
    p.adapt=o.GetNamedBoolean(L"adapt");p.reflow=o.GetNamedBoolean(L"reflow");
    p.restore=o.GetNamedBoolean(L"restore");p.maximize=o.GetNamedBoolean(L"maximize");
    p.remember=o.GetNamedBoolean(L"remember");
    auto items=o.GetNamedArray(L"zones"),rules=o.GetNamedArray(L"rules");
    require(items.Size()<=limit && rules.Size()<=maxRules);
    for(auto item:items) {
        auto a=item.GetObject();Zone z;
        require(a.Size()==9 || a.Size()==10);
        if(a.Size()==10) {z.extra=to_string(a.GetNamedString(L"display"));require(!z.extra.empty());}
        z.id=number(a.GetNamedNumber(L"id"),999999);z.name=a.GetNamedString(L"name");
        z.front=a.GetNamedBoolean(L"front");z.locked=a.GetNamedBoolean(L"locked");
        z.aspect=a.GetNamedBoolean(L"aspect");z.color=number(a.GetNamedNumber(L"color"),0xffffff);
        z.anchor=Anchor(number(a.GetNamedNumber(L"anchor"),unsigned(Anchor::Count)-1));
        z.unit=rect(a.GetNamedArray(L"relative"));z.pixels=rect(a.GetNamedArray(L"offsets"));
        p.items.push_back(std::move(z));
    }
    for(auto item:rules) {
        auto a=item.GetObject();require(a.Size()==2);
        Rule r;r.app=a.GetNamedString(L"application");r.zone=number(a.GetNamedNumber(L"zone"),999999);
        p.rules.push_back(std::move(r));
    }
    require(validProfile(p));return p;
}
Object document(std::string_view buf) {
    require(!buf.empty() && buf.size()<=maxFile && buf.find('\0')==buf.npos);
    if(buf.starts_with("\xef\xbb\xbf")) buf.remove_prefix(3);
    require(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,buf.data(),int(buf.size()),nullptr,0)>0);
    return Object::Parse(to_hstring(buf));
}
std::string read(const fs::path& path) {
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    require(bool(in));auto n=static_cast<std::streamoff>(in.tellg());require(n>0 && n<=maxFile);
    std::string value(size_t(n),'\0');in.seekg(0);in.read(value.data(),n);require(in.good());return value;
}
fs::path backup(fs::path dst) {dst+=L".bak";return dst;}
bool validBook(const Profiles& b) {
    if(b.layouts.empty() || b.layouts.size()>maxProfiles || b.active>=b.layouts.size() ||
       b.modifiers<3 || b.modifiers>7 || b.modifiers==4) return false;
    for(size_t i=0;i<b.layouts.size();++i)
        if(!validProfile(b.layouts[i]) || !uniqueName(b,b.layouts[i].name,int(i)))return false;
    return true;
}
}
void populateExtras(Desk& d,const Settings& s,const Screens& screens) {
    d.extras.clear();
    for(const auto& screen:screens) {
        if(screen.id==s.front || screen.id==s.rear)continue;
        require(screen.area.includes(screen.work) && usable(screen.work));
        d.extras.emplace_back(screen.id,Surface{screen.area,screen.work,{}});
    }
}
Desk workspace(const Settings& s,const Screens& screens) {
    auto geo=compile(s,screens);
    auto rear=findScreen(screens,s.rear),front=findScreen(screens,s.front);
    if(!rear || !front)throw std::runtime_error("Missing zone display");
    require(rear->area.includes(rear->work) && front->area.includes(front->work));
    Desk d{{{Surface{geo.rear,rear->work,{geo.frame}},Surface{geo.front,front->work,{}}}}};
    populateExtras(d,s,screens);
    for(auto& r:geo.extra)d.displays[0].holes.push_back(r);
    return d;
}
Book starter(const Desk& d) {
    Book b;b.layouts.emplace_back();
    preset(b.profile(),d,false,Preset::Columns);
    preset(b.profile(),d,true,Preset::Columns);
    return b;
}
Book examples(const Desk& d) {
    Book book=starter(d);
    auto build=[&](std::wstring name,Preset pattern) -> Profile& {
        Profile p;p.name=std::move(name);
        preset(p,d,false,pattern);preset(p,d,true,Preset::Columns);
        book.layouts.push_back(std::move(p));return book.layouts.back();
    };
    auto& live=build(L"Live",Preset::Header);
    for(auto& z:live.items) {
        if(z.front)z.name=L"Controle";
        else if(z.anchor==Anchor::AboveAll)z.name=L"Programa";
        else if(z.anchor==Anchor::LeftLow)z.name=L"Chat";
        else if(z.anchor==Anchor::RightLow)z.name=L"Monitoramento";
    }
    auto& video=build(L"Edição",Preset::Columns);
    for(auto& z:video.items) {
        if(z.front)z.name=L"Linha do tempo";
        else if(z.anchor==Anchor::LeftOf)z.name=L"Mídia";
        else if(z.anchor==Anchor::Over)z.name=L"Prévia";
        else if(z.anchor==Anchor::RightOf)z.name=L"Propriedades";
    }
    auto& work=build(L"Desenvolvimento",Preset::Columns);
    unsigned sideId=0;
    for(auto& z:work.items) {
        if(z.front)z.name=L"Terminal";
        else if(z.anchor==Anchor::LeftOf)z.name=L"Código";
        else if(z.anchor==Anchor::Over)z.name=L"Prévia";
        else if(z.anchor==Anchor::RightOf) {z.name=L"Referências";sideId=z.id;}
    }
    if(sideId && split(work,d,sideId,false,.60)==Problem::Ok)work.items.back().name=L"Saída";
    auto& game=build(L"Gameplay",Preset::Columns);
    game.enabled=false;
    return book;
}
fs::path bookFile(const fs::path& calibration,std::string_view signature) {
    require(signature.size()==16 && signature.find_first_not_of("0123456789abcdef")==signature.npos);
    return calibration.parent_path()/(L"SMBDisplay.zonas."+std::wstring(signature.begin(),signature.end())+L".json");
}
bool validName(std::wstring_view name) {
    return !name.empty() && name.size()<=maxName &&
        std::none_of(name.begin(),name.end(),[](auto c){return c<32 || c==127;}) &&
        std::any_of(name.begin(),name.end(),[](auto c){return !iswspace(c);});
}
bool validProfile(const Profile& p) {
    if(!validName(p.name) || p.items.size()>limit || p.rules.size()>maxRules ||
       p.gap<0 || p.gap>100 || p.margin<0 || p.margin>100 || p.opacity<15 || p.opacity>90 ||
       p.modifier>=Modifier::Count)return false;
    for(auto& z:p.items) {
        if(!z.extra.empty() && (!z.front || z.extra.size()!=16 ||
           z.extra.find_first_not_of("0123456789abcdef")!=z.extra.npos || z.anchor>=Anchor::LeftOf))return false;
        if(z.id==0 || z.id>999999 || !validName(z.name) || z.color>0xffffff ||
           z.anchor>=Anchor::Count || lookup(p,z.id)!=&z || !bounded(z.unit,100000.) ||
           !bounded(z.pixels,1000000.))return false;
    }
    for(size_t i=0;i<p.rules.size();++i) {
        auto& r=p.rules[i];
        if(!appName(r.app) || !lookup(p,r.zone))return false;
        for(size_t j=0;j<i;++j)if(equal(p.rules[j].app,r.app))return false;
    }
    return true;
}
bool uniqueName(const Profiles& b,const std::wstring& label,int except) {
    if(!validName(label))return false;
    for(size_t i=0;i<b.layouts.size();++i)
        if(int(i)!=except && equal(b.layouts[i].name,label))return false;
    return true;
}
std::wstring freshName(const Book& b,std::wstring stem) {
    if(uniqueName(b,stem))return stem;
    if(!validName(stem))stem=L"Perfil";
    for(unsigned i=2;i<1000;++i){
        auto candidate=stem.substr(0,34)+L" "+std::to_wstring(i);
        if(uniqueName(b,candidate))return candidate;
    }
    throw std::runtime_error("Profile name");
}
bool newProfile(Book& b,std::wstring name,bool copy) {
    if(b.layouts.size()>=maxProfiles || !uniqueName(b,name))return false;
    Profile p=copy?b.profile():Profile{};p.name=std::move(name);
    b.layouts.push_back(std::move(p));b.active=unsigned(b.layouts.size()-1);return true;
}
bool deleteProfile(Book& b) {
    if(b.layouts.size()<2 || b.active>=b.layouts.size())return false;
    b.layouts.erase(b.layouts.begin()+b.active);if(b.active>=b.layouts.size())--b.active;return true;
}
unsigned remembered(const Profile& p,const std::wstring& process) {
    for(auto& rule:p.rules) if(equal(process,rule.app))return rule.zone;
    return 0;
}
bool remember(Profile& p,const std::wstring& app,unsigned id) {
    if(!appName(app) || !lookup(p,id))return false;
    for(auto& rule:p.rules) if(equal(app,rule.app)) {
        if(rule.zone==id)return false;
        rule.zone=id;return true;
    }
    if(p.rules.size()>=maxRules)p.rules.erase(p.rules.begin());
    p.rules.push_back({app,id});return true;
}
bool availableName(const Book& b,const std::wstring& name) {
    return validName(name) && !equal(b.deskName,name) &&
        std::none_of(b.others.begin(),b.others.end(),[&](const auto& other){return equal(other.name,name);});
}
std::wstring freshDesk(const Book& b,std::wstring stem) {
    if(!validName(stem))stem=L"Mesa";
    if(availableName(b,stem))return stem;
    for(unsigned i=2;i<1000;++i) {
        auto name=stem.substr(0,34)+L" "+std::to_wstring(i);
        if(availableName(b,name))return name;
    }
    throw std::runtime_error("Desk name");
}
bool copyDesk(Book& b,const Settings& setup,std::wstring name) {
    if(b.others.size()+1>=maxDesks || !availableName(b,name))return false;
    b.others.insert(b.others.begin(),DeskVersion{b.deskName,setup,b});
    b.deskName=std::move(name);return true;
}
bool switchDesk(Book& b,Settings& setup,const Screens& screens,size_t index,bool discard) {
    if(index>=b.others.size())return false;
    auto next=b.others[index];
    // Keep the current emergency and editor shortcuts across all versions.
    next.setup.prefs.keys=setup.prefs.keys;
    next.setup.prefs.capture=setup.prefs.capture;
    if(issue(next.setup,screens)!=Issue::Ok)return false;
    suggestDocks(next.setup,screens);
    if(!knownExtras(next.setup,screens))return false;
    if(discard)b.others.erase(b.others.begin()+index);
    else b.others[index]=DeskVersion{b.deskName,setup,b};
    setup=std::move(next.setup);b.deskName=std::move(next.name);
    static_cast<Profiles&>(b)=std::move(next.profiles);
    return true;
}
namespace {
void storeProfiles(const Object& root,const Profiles& b) {
    require(validBook(b));Array list;
    set(root,L"active",b.active);set(root,L"resume",b.resume);
    set(root,L"hotkeys",b.hotkeys);set(root,L"modifiers",b.modifiers);
    for(const auto& p:b.layouts)list.Append(profileObject(p));
    set(root,L"layouts",list);
}
Profiles loadProfiles(const Object& root) {
    Profiles b;
    b.active=number(root.GetNamedNumber(L"active"),unsigned(maxProfiles-1));
    b.hotkeys=root.GetNamedBoolean(L"hotkeys");b.resume=root.GetNamedBoolean(L"resume");
    b.modifiers=number(root.GetNamedNumber(L"modifiers"),7);
    auto list=root.GetNamedArray(L"layouts");require(list.Size()<=maxProfiles);
    for(auto item:list)b.layouts.push_back(fromObject(item.GetObject()));
    require(validBook(b));return b;
}
}
std::string serialize(const Book& b) {
    require(validName(b.deskName) && b.others.size()<maxDesks);
    const bool named=b.deskName!=L"Principal" || !b.others.empty();
    Object root;
    set(root,L"format",L"SMBDisplay.Layouts");set(root,L"schema",named?3:2);
    storeProfiles(root,b);
    if(named) {
        set(root,L"desk",b.deskName);
        Array others;
        for(const auto& other:b.others) {
            Object item;
            require(validName(other.name) && !equal(b.deskName,other.name));
            for(const auto& earlier:b.others) {
                if(&other==&earlier)break;
                require(!equal(earlier.name,other.name));
            }
            set(item,L"name",other.name);
            set(item,L"setup",document(encode(other.setup)));
            storeProfiles(item,other.profiles);
            others.Append(item);
        }
        set(root,L"others",others);
    }
    auto result=to_string(root.Stringify())+"\n";
    require(result.size()<=maxFile);return result;
}
Book parseBook(std::string_view input) {
    auto root=document(input);
    auto version=number(root.GetNamedNumber(L"schema"),3);
    require(root.GetNamedString(L"format")==L"SMBDisplay.Layouts" &&
            ((version==1 && root.Size()==9) || (version==2 && root.Size()==7) ||
             (version==3 && root.Size()==9)));
    Book b;
    static_cast<Profiles&>(b)=loadProfiles(root);
    if(version==1) {
        (void)root.GetNamedNumber(L"editorMods");
        (void)root.GetNamedNumber(L"editorKey");
    } else if(version==3) {
        b.deskName=root.GetNamedString(L"desk");
        const auto others=root.GetNamedArray(L"others");
        require(validName(b.deskName) && others.Size()<maxDesks);
        for(auto item:others) {
            auto obj=item.GetObject();require(obj.Size()==7);
            std::wstring name(obj.GetNamedString(L"name"));require(availableName(b,name));
            auto setup=decode(to_string(obj.GetNamedObject(L"setup").Stringify()));
            b.others.push_back({std::move(name),std::move(setup),loadProfiles(obj)});
        }
    }
    return b;
}
ReadBook readBook(const fs::path& path,const Desk& d) {
    auto other=backup(path);
    bool present=false;
    for(auto& file:{path,other}) {
        try {
            if(!fs::exists(file))continue;
            present=true;
            return {parseBook(read(file)),file==path?Source::Primary:Source::Backup};
        }catch(...){present=true;}
    }
    auto b=examples(d);
    if(present)b.profile().enabled=false;
    return {std::move(b),present?Source::Invalid:Source::Missing};
}
void saveBook(const fs::path& dst,const Book& b) {
    auto bytes=serialize(b);require(bytes.size()<=maxFile);
    (void)parseBook(bytes);
    std::string prior;
    if(fs::exists(dst)) {
        try {
            auto old=read(dst);(void)parseBook(old);prior=std::move(old);
        }catch(...) {}
    }
    if(!prior.empty())writeDocument(backup(dst),prior);
    writeDocument(dst,bytes);
}
Profile importProfile(const fs::path& path) {
    auto root=document(read(path));
    require(root.Size()==3 && root.GetNamedString(L"format")==L"SMBDisplay.Profile" &&
            root.GetNamedNumber(L"schema")==1);
    auto p=fromObject(root.GetNamedObject(L"profile"));
    // Never let an imported file reposition a user's windows without consent.
    p.rules.clear();p.remember=false;p.reflow=false;
    return p;
}
void exportProfile(const fs::path& path,const Profile& value) {
    Profile p=value;p.rules.clear();p.remember=false;p.reflow=false;
    // Public/portable profile documents never contain a local monitor id.
    std::erase_if(p.items,[](const Zone& z){return !z.extra.empty();});
    Object root;
    set(root,L"format",L"SMBDisplay.Profile");set(root,L"schema",1);
    set(root,L"profile",profileObject(p));
    writeDocument(path,to_string(root.Stringify())+"\n");
}
} // namespace smb::zones
