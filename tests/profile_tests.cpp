#include "check.hpp"
#include "profiles.hpp"
#include <windows.h>
#include <fstream>
#include <algorithm>
using namespace smb;
using namespace smb::zones;
namespace fs=std::filesystem;
namespace {
Screens demo() {
    Screen a,b;
    a.id="1234567890abcdef";a.area=a.work={0,0,1600,900};a.primary=true;
    b.id="1234567890aaaaaa";b.area={-1120,-2200,2720,0};b.work={-1120,-2200,2720,-40};
    return {a,b};
}
void profileOperations() {
    auto displays=demo();auto s=defaults(displays);
    auto d=workspace(s,displays);
    auto presets=examples(d);
    CHECK(presets.layouts.size()==5 && presets.active==0 && !presets.layouts.back().enabled);
    for(auto& preset:presets.layouts) {
        CHECK(!problems(preset,d) && validProfile(preset) && !preset.remember && !preset.reflow);
    }
    CHECK(parseBook(serialize(presets))==presets);
    auto b=starter(d);
    CHECK(b.layouts.size()==1 && b.profile().items.size()==4);
    CHECK(!deleteProfile(b));
    CHECK(!newProfile(b,L"",true));
    CHECK(newProfile(b,L"Edição",true));
    CHECK(!newProfile(b,L"EDIÇÃO",false));
    CHECK(b.active==1 && b.profile().items==b.layouts.front().items);
    CHECK(newProfile(b,L"Live",false));
    CHECK(b.profile().items.empty());
    CHECK(deleteProfile(b) && b.active==1);
    b.profile().remember=true;b.profile().reflow=true;
    auto id=b.profile().items.front().id;
    CHECK(remember(b.profile(),L"Exemplo.exe",id));
    CHECK(!remember(b.profile(),L"exemplo.EXE",id));
    CHECK(remembered(b.profile(),L"EXEMPLO.EXE")==id);
    CHECK(!remember(b.profile(),L"app.exe",999));
    auto encoded=serialize(b);
    CHECK(parseBook(encoded)==b);
    auto q=b;
    q.profile().items.back().id=q.profile().items.front().id;
    CHECK(!validProfile(q.profile()));
    q=b;q.profile().items.back().unit.l=-1e100;
    CHECK(!validProfile(q.profile()));
    q=b;q.profile().rules.push_back({L"app.exe",888});
    CHECK(!validProfile(q.profile()));
    q=b;q.profile().opacity=95;
    CHECK(!validProfile(q.profile()));
    for(auto raw:std::vector<std::string>{"{}","{","[]",encoded+"xx",std::string("z\0",2)}) {
        bool refused=false;
        try{(void)parseBook(raw);}catch(...){refused=true;}
        CHECK(refused);
    }
}
void profilePersistence() {
    auto displays=demo();auto s=defaults(displays);
    auto d=workspace(s,displays);
    auto b=starter(d);b.profile().remember=true;
    CHECK(remember(b.profile(),L"Tela.exe",b.profile().items.front().id));
    auto root=fs::temp_directory_path()/(L"SMBDisplay-layouts-"+std::to_wstring(GetCurrentProcessId())+
                       L"-"+std::to_wstring(GetTickCount64()));
    CHECK(fs::create_directory(root));
    auto file=bookFile(root/L"app.json",s.signature),out=root/L"export.json";
    auto bak=file;bak+=L".bak";
    CHECK(readBook(file,d).source==Source::Missing);
    saveBook(file,b);CHECK(readBook(file,d).book==b);
    auto next=b;next.profile().gap=32;
    saveBook(file,next);
    {std::ofstream broken(file);broken<<"{}";}
    auto recovered=readBook(file,d);
    CHECK(recovered.source==Source::Backup && recovered.book==b);
    {std::ofstream broken(bak);broken<<"bad";}
    CHECK(readBook(file,d).source==Source::Invalid && !readBook(file,d).book.profile().enabled);
    exportProfile(out,b.profile());
    auto imported=importProfile(out);
    CHECK(imported.items==b.profile().items);
    CHECK(!imported.remember && !imported.reflow && imported.rules.empty());
    {std::ifstream stream(out);std::string text;std::getline(stream,text);
        CHECK(text.find("Tela.exe")==text.npos && text.find(s.signature)==text.npos);}
    bool rejected=false;try{(void)bookFile(root,"../malformed");}catch(...){rejected=true;}
    CHECK(rejected);
    auto other=displays;other[0].id="0000000000000001";
    CHECK(bookFile(root/L"app.json",fingerprint(other))!=file);
    fs::remove(file);fs::remove(bak);fs::remove(out);fs::remove(root);
}
} // namespace
namespace {
std::string loadBytes(const fs::path& path) {
    std::ifstream in(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(in),{}};
}
void oneApply() {
    auto screens=demo();auto config=defaults(screens);
    auto desk=workspace(config,screens);auto b=examples(desk);
    auto root=fs::temp_directory_path()/(L"SMBDisplay-pair-"+std::to_wstring(GetCurrentProcessId())+
                       L"-"+std::to_wstring(GetTickCount64()));
    CHECK(fs::create_directory(root));
    auto main=root/L"SMBDisplay.json";
    auto layout=bookFile(main,config.signature);
    auto journal=main;journal+=L".pending";
    auto mainBak=main;mainBak+=L".bak";
    auto layoutBak=layout;layoutBak+=L".bak";
    saveDesk(main,config,screens,b);
    CHECK(!fs::exists(journal));
    CHECK(load(main,screens).value==config && readBook(layout,desk).book==b);
    saveDesk(main,config,screens,b);
    CHECK(!fs::exists(mainBak) && !fs::exists(layoutBak));
    auto orig=loadBytes(main);auto old=loadBytes(layout);
    auto legacy=old;
    auto at=legacy.find("\"schema\":2");CHECK(at!=std::string::npos);
    legacy.replace(at,10,"\"schema\":1,\"editorKey\":120,\"editorMods\":3");
    CHECK(parseBook(legacy)==b);
    writeDocument(layout,legacy);
    saveDesk(main,config,screens,b);
    CHECK(loadBytes(layout)==legacy && !fs::exists(layoutBak));
    auto prior=config;
    auto next=b;
    next.profile().items.front().name=L"Primeira zona";
    config.physical.notebook.l+=.025;
    // Creating a directory where the settings backup belongs forces the second
    // write to fail after the first has succeeded. Neither document may change.
    CHECK(fs::create_directory(mainBak));
    bool refused=false;
    try{saveDesk(main,config,screens,next);}catch(...){refused=true;}
    CHECK(refused && !fs::exists(journal));
    CHECK(loadBytes(layout)==legacy && loadBytes(main)==orig);
    fs::remove(mainBak);
    saveDesk(main,config,screens,next);
    CHECK(load(main,screens).value==config && readBook(layout,desk).book==next);
    CHECK(loadBytes(mainBak)==orig && loadBytes(layoutBak)==legacy);
    CHECK(loadBytes(layout).find("editorMods")==std::string::npos);
    auto field=[](std::string bytes){return std::to_string(bytes.size())+"\n"+bytes;};
    auto checkpoint=std::string("SMBDisplay.Desk/1\n")+field(encode(config))+field(legacy)+field(serialize(next));
    writeDocument(journal,checkpoint);
    CHECK(recoverDesk(main) && !fs::exists(journal) && readBook(layout,desk).book==next);
    writeDocument(main,orig);writeDocument(journal,checkpoint);
    CHECK(recoverDesk(main) && !fs::exists(journal));
    CHECK(loadBytes(layout)==legacy && load(main,screens).value==prior);
    writeDocument(journal,"bad input");CHECK(!recoverDesk(main));
    CHECK(loadBytes(layout)==legacy && loadBytes(main)==orig);
    fs::remove(journal);
    auto broken=b;broken.profile().opacity=1;
    refused=false;
    try{saveDesk(main,config,screens,broken);}catch(...){refused=true;}
    CHECK(refused && loadBytes(layout)==legacy && loadBytes(main)==orig);
    for(auto file:{main,layout,mainBak,layoutBak})fs::remove(file);
    CHECK(fs::is_empty(root));fs::remove(root);
}
}
void profileTests() {RUN(profileOperations);RUN(profilePersistence);RUN(oneApply);}
