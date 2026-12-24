#include "check.hpp"
#include "config.hpp"
#include "startup.hpp"
#include <windows.h>
#include <winrt/base.h>
#include <fstream>
#include <algorithm>
using namespace smb;
namespace {
namespace fs=std::filesystem;
Screens pair() {
    Screen a,b;
    a.area=a.work={0,0,1760,990}; a.primary=true;a.id="0123456789abcdef";
    b.area=b.work={-950,-1900,3050,0}; b.dpi=144; b.id="fedcba9876543210";
    return {a,b};
}
void topologyChanges() {
    auto screens=pair();auto config=defaults(screens);
    CHECK(issue(config,screens)==Issue::Ok);
    std::reverse(screens.begin(),screens.end());
    CHECK(sameWorkspace(pair(),screens));
    auto shifted=screens;shifted.front().work.b-=40;
    CHECK(!sameWorkspace(screens,shifted));
    shifted=screens;shifted.front().device=L"renamed";
    CHECK(sameWorkspace(screens,shifted));
    shifted=screens;shifted.front().dpi+=24;
    CHECK(!sameWorkspace(screens,shifted));
    shifted=screens;shifted.pop_back();
    CHECK(!sameWorkspace(screens,shifted));
    CHECK(!sameWorkspace({},{}));
    CHECK(matches(config,screens));
    screens[0].device=L"new ordinal";
    CHECK(matches(config,screens));
    screens[0].dpi=96;
    CHECK(!matches(config,screens));
    screens=pair(); screens[0].area.l-=2;
    CHECK(!matches(config,screens));
    screens=pair(); screens.front().id="1234567890abcdef";
    CHECK(!matches(config,screens));
    screens=pair(); screens.pop_back();
    CHECK(!matches(config,screens));
    screens=pair(); screens[1].rotation=90;
    CHECK(issue(config,screens)==Issue::Screen);
    screens=pair();
    Screen c;c.id="1122334455667788";c.area=c.work={1760,0,3600,1440};
    screens.push_back(c);
    CHECK(matches(config,screens));
    CHECK(!knownExtras(config,screens));
    CHECK(suggestDocks(config,screens));
    CHECK(knownExtras(config,screens));
    CHECK(issue(config,screens)==Issue::Ok);
    CHECK(decode(encode(config))==config);
    CHECK(matches(config,pair()));
    CHECK(compile(config,pair()).seams.empty());
    CHECK(issue(defaults(screens),screens)==Issue::Ok);
}
void legacyNotebook() {
    auto screens=pair();
    auto s=defaults(screens);
    s.tuning.speed=1.3;s.prefs.labels=false;
    s.physical.extra.push_back({.11,.2,.2,.3});
    auto current=encode(s);
    CHECK(current.find("\"notebook\"")!=std::string::npos);
    CHECK(current.find("\"base\"")==std::string::npos);
    auto replace=[](std::string& json,const char* field,const std::string& value) {
        auto k=json.find(field);CHECK(k!=std::string::npos);
        json.replace(k,strlen(field),value);
    };
    std::string legacy=current;
    replace(legacy,"\"schema\":2","\"schema\":1");
    auto k=legacy.find("\"notebook\":");
    auto end=legacy.find(']',k);
    CHECK(k!=std::string::npos && end!=std::string::npos);
    legacy.replace(k,end-k+1,R"("face":[0.31,0.46,0.69,0.8],"frame":[0.30,0.45,0.70,1],"base":[0.01,0.02,0.02,0.04],"baseEnabled":true)");
    auto loaded=decode(legacy);
    CHECK(loaded==s);
    CHECK(decode(encode(loaded))==loaded);
    auto g=compile(loaded,screens);
    CHECK(g.frame==g.face && !g.baseOn && g.extra.size()==1);
    CHECK(g.visible({g.rear.l+60,g.rear.t+55}));
    CHECK(!g.visible({g.rear.l+600,g.rear.t+475}));
    replace(legacy,"\"schema\":1","\"schema\":3");
    bool refused=false;
    try{(void)decode(legacy);}catch(...){refused=true;}
    CHECK(refused);
}
void jsonFormat() {
    auto screens=pair();auto s=defaults(screens);
    s.prefs.pauseApps={L"Aplicação.exe",L"Editor 42.EXE"};
    s.physical.extra.push_back({.04,.1,.14,.2});
    s.prefs.keys.edit={5,0x74};
    s.tuning.hysteresis=4.5;s.tuning.speed=.57;s.tuning.portals[0]=false;
    const auto raw=encode(s);
    auto again=decode(raw);
    CHECK(again==s);
    CHECK(issue(again,screens)==Issue::Ok);
    for(std::string bytes:std::vector<std::string>{"", "null","{}", "[4]", "{", raw+"garbage",
        std::string(66000,' '),std::string("abc\0abc",7),"\xff\xff"}) {
        bool failed=false;
        try { (void)decode(bytes); } catch(...) {failed=true;}
        CHECK(failed);
    }
    s.tuning.speed=7;CHECK(issue(s,screens)==Issue::Parameters);
    s.tuning.speed=1;s.prefs.keys.edit=s.prefs.keys.stop;CHECK(issue(s,screens)==Issue::Parameters);
    CHECK(!appName(L"bad/path.exe") && !appName(L"*.exe"));
    CHECK(!validKey({0,0x71}) && !validKey({7,VK_F12}));
    CHECK(chordName({7,VK_F10})==L"Ctrl + Alt + Shift + F10");
}
struct Temp {
    fs::path root;
    Temp():root(fs::temp_directory_path()/(L"SMBDisplay-test-"+std::to_wstring(GetCurrentProcessId())+
                                   L"-"+std::to_wstring(GetTickCount64()))) {
        CHECK(fs::create_directory(root));
    }
    ~Temp() {
        std::error_code ec;
        fs::remove(root/L"test.json",ec);fs::remove(root/L"test.json.bak",ec);fs::remove(root,ec);
    }
};
void safeAutostart() {
    auto displays=pair();
    auto s=defaults(displays);
    Loaded current{s,Source::Primary};
    Resident run{s.signature};
    Registration target{StartupMode::Automatic,s.signature};
    CHECK(run.allowed(target,current,displays));
    CHECK(!Resident{}.allowed(target,current,displays));
    for(auto mode:{StartupMode::Off,StartupMode::Tray,StartupMode::Foreign})
        CHECK(!run.allowed({mode,s.signature},current,displays));
    for(auto src:{Source::Backup,Source::Missing,Source::Invalid,Source::Mismatch})
        CHECK(!run.allowed(target,{s,src},displays));
    auto altered=displays;
    altered.pop_back();
    CHECK(!run.allowed(target,current,altered));
    altered=displays; altered[1].dpi=216;
    CHECK(!run.allowed(target,current,altered));
    altered=displays; altered[0].area.r+=10;
    CHECK(!run.allowed(target,current,altered));
    CHECK(!run.allowed({StartupMode::Automatic,"ffffffffffffffff"},current,displays));
    auto broken=current;broken.value.tuning.speed=-1;
    CHECK(!run.allowed(target,broken,displays));
    run.locked=true;CHECK(!run.allowed(target,current,displays));
    run.locked=false;run.sleeping=true;CHECK(!run.allowed(target,current,displays));
    run.sleeping=false;run.disconnected=true;CHECK(!run.allowed(target,current,displays));
    run.disconnected=false;CHECK(run.allowed(target,current,displays));
    run.paused=true;CHECK(!run.allowed(target,current,displays));
    run.locked=true;run.sleeping=true;run.locked=false;run.sleeping=false;
    CHECK(!run.allowed(target,current,displays));
    auto argument=startArgument(target);
    CHECK(startSignature(argument)==s.signature);
    CHECK(startRegistration(argument)==target && !target.promptForAdmin);
    auto admin=target;admin.promptForAdmin=true;
    CHECK(startArgument(admin)==L"--iniciar-admin="+std::wstring(s.signature.begin(),s.signature.end()));
    CHECK(startRegistration(startArgument(admin))==admin);
    CHECK(!run.allowed(admin,current,displays)); // A paused session stays paused.
    CHECK(Resident{s.signature}.allowed(admin,current,displays));
    CHECK(!startRegistration(L"--iniciar-admin=0123456789abcdef --extra"));
    CHECK(!startRegistration(L"--iniciar-admin=0123"));
    CHECK(!startRegistration(L"--iniciar-admin=FFFFFFFFFFFFFFFF"));
    CHECK(startArgument({StartupMode::Tray,{},true}).empty());
    CHECK(replacementParent(L"--substituir=1")==1);
    CHECK(replacementParent(L"--substituir=4294967295")==4294967295ul);
    for(auto invalid:{L"--substituir=",L"--substituir=0",L"--substituir=-1",L"--substituir=2 texto",
                      L"--substituir=0001",L"--substituir=4294967296",L"--substituir=99999999999999"})
        CHECK(!replacementParent(invalid));
    for(auto invalid:{L"--iniciar",L"--iniciar=",L"--iniciar=0123456789abcdefx",
                      L"--iniciar=0123456789abcdeç",L"--iniciar=0123456789abcdE0",
                      L"--iniciar=0123456789abcdef --suspenso",L"--medir",L"--suspenso"})
        CHECK(!startSignature(invalid));
}
void isolatedShortcut() {
    Temp folder;
    auto target=folder.root/L"Teste local com espaço.lnk";
    StartupLink link(executablePath(),target);
    CHECK(link.read()==Registration{});
    Registration autostart{StartupMode::Automatic,"1122334455667788"};
    Registration tray{StartupMode::Tray,{}};
    CHECK(link.write(autostart));
    CHECK(link.read()==autostart && link.write(autostart));
    auto admin=autostart;admin.promptForAdmin=true;
    CHECK(link.write(admin) && link.read()==admin);
    CHECK(link.write(admin) && link.read()==admin);
    CHECK(link.write(autostart) && !link.read().promptForAdmin);
    StartupLink foreign(folder.root/L"outro.exe",target);
    CHECK(foreign.read().mode==StartupMode::Foreign);
    CHECK(!foreign.write({}) && !foreign.write(tray) && link.read()==autostart);
    CHECK(!link.write({StartupMode::Automatic,"invalid"}) && link.read()==autostart);
    CHECK(link.write(tray) && link.read()==tray && link.write(autostart));
    CHECK(link.write({}) && !fs::exists(target) && link.write({}));
    {std::ofstream junk(target);junk<<"unknown";}
    CHECK(link.read().mode==StartupMode::Foreign && !link.write({}));
    CHECK(fs::file_size(target)==7);
    fs::remove(target);
}
void diskRecovery() {
    auto screens=pair();auto s=defaults(screens);
    Temp dir;
    auto file=dir.root/L"test.json";
    CHECK(load(file,screens).source==Source::Missing);
    save(file,s,screens);
    CHECK(load(file,screens).value==s && load(file,screens).source==Source::Primary);
    auto revised=s;revised.tuning.speed=1.75; save(file,revised,screens);
    CHECK(load(file,screens).value==revised);
    {std::ofstream bad(file);bad<<"{";}
    CHECK(load(file,screens).source==Source::Backup && load(file,screens).value==s);
    save(file,revised,screens);
    screens.back().dpi=168;
    CHECK(load(file,screens).source==Source::Mismatch);
    bool refused=false;
    try {save(file,revised,screens);}catch(...){refused=true;}
    CHECK(refused);
    {std::ofstream bad(file);bad<<"0";}
    {std::ofstream bad(dir.root/L"test.json.bak");bad<<"[]";}
    CHECK(load(file,pair()).source==Source::Invalid);
}
} // namespace
void profileTests();
void configTests() {
    try { RUN(safeAutostart);RUN(isolatedShortcut);RUN(legacyNotebook);RUN(topologyChanges);RUN(jsonFormat);RUN(diskRecovery);profileTests(); }
    catch(const winrt::hresult_error& ex) {throw std::runtime_error(winrt::to_string(ex.message()));}
}
