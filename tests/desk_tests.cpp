#include "check.hpp"
#include "zone_editor.hpp"
#include "recognition.hpp"
#include "photo.hpp"
#include "input.hpp"
#include "startup.hpp"
#include <algorithm>
#include <cmath>
#include <random>
#include <fstream>

namespace {
using namespace smb;
using namespace smb::zones;
namespace fs=std::filesystem;
Screens deskScreens() {
    Screen front,rear,tv;
    front.id="cccccccccccccccc";front.area={0,0,1600,900};front.work={0,0,1600,852};
    front.primary=true;front.name=L"Tela principal";
    rear.id="dddddddddddddddd";rear.area={-1000,-2000,3000,0};
    rear.work={-1000,-2000,3000,-44};rear.name=L"Monitor da mesa";
    tv.id="aaaaaaaaaaaaaaaa";tv.area={-3200,0,0,1800};tv.work={-3200,0,0,1752};
    tv.name=L"TV da sala";
    return {front,rear,tv};
}
Point exitPoint(Rect host,Edge e,double along) {
    if(side(e))return {e==Edge::Left?host.l+.5:host.r-.5,along};
    return {along,e==Edge::Top?host.t+.5:host.b-.5};
}
Point outward(Edge e) {
    if(side(e))return {e==Edge::Left?-1.:1.,0};
    return {0,e==Edge::Top?-1.:1.};
}
void bidirectionalEdges() {
    const auto screens=deskScreens();
    auto s=defaults(screens);auto pair=screens;pair.pop_back();
    CHECK(matches(s,pair));CHECK(!knownExtras(s,screens));
    Resident entry{s.signature};Registration request{StartupMode::Automatic,s.signature};
    CHECK(!entry.allowed(request,{s,Source::Primary},screens));
    CHECK(suggestDocks(s,screens));
    CHECK(!suggestDocks(s,screens));
    CHECK(entry.allowed(request,{s,Source::Primary},screens));
    CHECK(entry.allowed(request,{s,Source::Primary},pair));
    CHECK(compile(s,pair).seams.empty());
    const auto monitor=screens.back().id;
    CHECK(dockFor(s,monitor)->edge==Edge::Left && !dockFor(s,monitor)->front);
    auto g=compile(s,screens);
    Motion motion;
    auto blocked=advance(g,motion,{.5,400},{-7,0});
    CHECK(g.rear.has(blocked.position) && !g.guestAt(blocked.position));
    motion.reset();
    auto through=advance(g,motion,{-999.5,-1250},{-2,0});
    CHECK(g.guestAt(through.position) && through.crossings==1);
    motion.reset();
    auto back=advance(g,motion,{-.5,675},{1,0});
    CHECK(g.rear.has(back.position) && std::abs(back.position.y+1250)<.01);
    for(bool front:{false,true})for(auto edge:{Edge::Left,Edge::Right,Edge::Top,Edge::Bottom})
    for(auto band:{Band::All,Band::First,Band::Middle,Band::Last}) {
        CHECK(connectScreen(s,screens,{monitor,front,edge,band}));
        CHECK(encode(decode(encode(s)))==encode(s));
        auto geo=compile(s,screens);
        CHECK(geo.seams.size()==1);
        auto seam=geo.seams.front();auto d=outward(edge);
        CHECK(seam.host==(front?geo.front:geo.rear));
        for(int i=0;i<500;++i) {
            const double fraction=(i+.5)/500.;
            double along=seam.first+fraction*(seam.last-seam.first);
            auto at=exitPoint(seam.host,edge,along);
            Motion state;
            auto r=advance(geo,state,at,d);
            CHECK(r.crossings==1 && geo.guestAt(r.position) && geo.visible(r.position));
            auto q=exitPoint(seam.guest,opposite(edge),side(edge)?r.position.y:r.position.x);
            state.reset();
            r=advance(geo,state,q,d*(-1));
            CHECK(r.crossings==1 && geo.visible(r.position) && seam.host.has(r.position));
            CHECK(std::abs(at.x-r.position.x)<.01 && std::abs(at.y-r.position.y)<.01);
        }
    }
    CHECK(connectScreen(s,screens,{monitor,true,Edge::Left,Band::First}));
    g=compile(s,screens);motion.reset();
    CHECK(g.guestAt(advance(g,motion,{.5,24.5},{-2,0}).position));
    motion.reset();CHECK(g.rear.has(advance(g,motion,{.5,600},{-2,0}).position));
    CHECK(connectScreen(s,screens,{monitor,false,Edge::None}));
    CHECK(knownExtras(s,screens) && compile(s,screens).seams.empty());
    auto bad=s;bad.docks.push_back(s.docks[0]);CHECK(issue(bad,screens)==Issue::Docking);
    bool refused=false;
    try{(void)encode(bad);}catch(...){refused=true;}
    CHECK(refused);
    CHECK(!connectScreen(s,screens,{s.rear,false,Edge::Left}));
    auto other=screens;auto tv=screens.back();tv.id="bbbbbbbbbbbbbbbb";
    tv.area=tv.work={1600,0,3520,1080};other.push_back(tv);
    CHECK(!entry.allowed(request,{s,Source::Primary},other));
    CHECK(connectScreen(s,other,{tv.id,false,Edge::Left,Band::First}));
    CHECK(!connectScreen(s,other,{monitor,false,Edge::Left,Band::All}));
    CHECK(connectScreen(s,other,{monitor,false,Edge::Left,Band::Last}));
    g=compile(s,other);CHECK(g.seams.size()==2);
    motion.reset();CHECK(tv.area.has(advance(g,motion,{-999.5,-1700},{-3,0}).position));
    motion.reset();CHECK(screens.back().area.has(advance(g,motion,{-999.5,-100},{-3,0}).position));
    std::mt19937 random(419);
    Point p=g.front.centre();
    for(int i=0;i<35000;++i) {
        Point delta{double(random()%5001)-2500,double(random()%5001)-2500};
        auto outcome=advance(g,motion,p,delta);
        CHECK(g.visible(outcome.position) && !g.hidden(outcome.position));
        p=outcome.position;
    }
    EdgeIntent raw;
    CHECK(raw.observe(tv.area,{1800,1079},{4,3},200,200,90,true)==Point{0,3});
    raw.reset();CHECK(raw.observe(tv.area,{1800,1079},{4,3},200,200,90,false)==Point{});
}
std::vector<Rect> windows() {
    return {{-992,-1992,250,-1046},{262,-1992,1720,-1046},{1732,-1992,2992,-1046},
            {-992,-1034,-540,-52},{-528,-1034,314,-52},{1886,-1034,2992,-52},
            {8,8,1592,844}};
}
void readWindows() {
    auto screens=deskScreens();auto s=defaults(screens);
    CHECK(suggestDocks(s,screens));
    auto original=s;
    auto book=examples(workspace(s,screens));auto old=book;
    auto rects=windows();
    rects.push_back(rects[0]);rects.push_back({-990,-1990,246,-1120});
    rects.push_back(screens[1].area);
    rects.push_back({0,0,4,3});rects.push_back({-20.,-10.,15.,15.});
    auto report=recognize(s,book,screens,rects);
    CHECK(report.inferred && report.count()==7 && report.rear==6 && report.front==1);
    CHECK(compile(s,screens).frame==Rect{320,-1040,1880,0});
    auto d=workspace(s,screens);
    CHECK(book.others.size()==1 && book.others.front().profiles==old);
    CHECK(book.others.front().setup==original && book.profile().items.size()==7);
    CHECK(!problems(book.profile(),d) && book.profile().modifier==Modifier::Shift);
    CHECK(!book.profile().remember && !book.profile().reflow);
    for(auto r:windows()) {
        auto z=at(book.profile(),d,r.centre());CHECK(z);
        CHECK(resolve(*z,book.profile(),d).frame==r);
    }
    auto encoded=serialize(book);CHECK(parseBook(encoded)==book);
    auto matched=s;auto current=book;
    auto twice=recognize(s,book,screens,windows());
    CHECK(twice.inferred && book.profile()==current.profile() && matched==s);
    CHECK(book.others.size()==2 && book.deskName!=current.deskName);
    CHECK(switchDesk(book,s,screens,1));
    CHECK(s==original && book.profile()==old.profile());
    book=old;
    CHECK(!recognize(s,book,screens,{}).count() && book==old && s==original);
    auto gaps=windows();gaps.erase(gaps.begin()+1);
    CHECK(!recognize(s,book,screens,gaps).inferred && s==original);
    book=old;gaps=windows();gaps.insert(gaps.begin(),{500,-725,1462,-100});
    CHECK(!recognize(s,book,screens,gaps).inferred && s==original);
    book=old;gaps=windows();gaps.pop_back();
    CHECK(recognize(s,book,screens,gaps).front==0);
    CHECK(std::any_of(book.profile().items.begin(),book.profile().items.end(),[](auto& z){return z.front;}));
    auto room=book;
    CHECK(recognize(s,room,screens,{screens.back().area}).extras==1);
    CHECK(!problems(room.profile(),workspace(s,screens)));
    auto tmp=book;tmp.profile().items.front().locked=true;
    CHECK(recognize(s,tmp,screens,windows()).count()>0 && tmp.profile().items.front().locked);
}
void desksOnDisk() {
    auto screens=deskScreens();auto s=defaults(screens);
    CHECK(suggestDocks(s,screens));auto desk=workspace(s,screens);
    auto initial=examples(desk);auto b=initial;
    CHECK(!copyDesk(b,s,L"PRINCIPAL") && !copyDesk(b,s,L"   "));
    CHECK(copyDesk(b,s,L"Edição com TV"));
    CHECK(!copyDesk(b,s,L"principal"));
    b.active=2;b.profile().name=L"Meu desenho";b.profile().opacity=27;
    s.tuning.speed=1.25;s.physical.notebook.t=.49;
    CHECK(connectScreen(s,screens,{screens.back().id,false,Edge::Top,Band::Middle}));
    s.prefs.capture={false,MacroKey::CtrlAltP};
    auto root=fs::temp_directory_path()/(L"DeskCollection-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    CHECK(fs::create_directory(root));const auto file=root/L"SMBDisplay.json",layouts=bookFile(file,s.signature);
    saveDesk(file,s,screens,b);
    auto cfg=load(file,screens);auto stored=readBook(layouts,workspace(s,screens));
    CHECK(cfg.source==Source::Primary && cfg.value==s && stored.source==Source::Primary && stored.book==b);
    auto working=stored.book;auto state=cfg.value;
    CHECK(switchDesk(working,state,screens,0));
    CHECK(static_cast<const Profiles&>(working)==initial && working.deskName==L"Principal");
    CHECK(state.tuning.speed==1. && state.prefs.capture==s.prefs.capture && state.physical.notebook.t==.45);
    CHECK(dockFor(state,screens.back().id)->edge==Edge::Left);
    CHECK(switchDesk(working,state,screens,0) && state==s);
    CHECK(working.profile()==b.profile() && working.active==2 && working.deskName==b.deskName);
    auto changed=screens;changed.front().dpi=144;auto prior=working;
    CHECK(!switchDesk(working,state,changed,0) && working==prior);
    CHECK(switchDesk(working,state,screens,0,true) && working.others.empty());
    for(size_t i=1;i<maxDesks;++i)CHECK(copyDesk(working,state,freshDesk(working,L"Mesa")));
    CHECK(!copyDesk(working,state,L"Cheia") && parseBook(serialize(working))==working);
    auto invalid=working;invalid.others[0].name=invalid.deskName;bool failed=false;
    try{(void)serialize(invalid);}catch(...){failed=true;}
    CHECK(failed);
    CHECK(fs::remove(file) && fs::remove(layouts) && fs::remove(root));
}
void extraScreenZones() {
    auto screens=deskScreens();auto cfg=defaults(screens);CHECK(suggestDocks(cfg,screens));
    auto desk=workspace(cfg,screens);auto book=examples(desk);
    auto main=book.profile();auto monitor=screens[2];auto id=monitor.id;
    Draft ui(cfg,screens,book);
    ui.action(Action::ExtraZones);CHECK(ui.front && ui.surfaceId==id && ui.shown().empty());
    ui.choose(Preset::Halves);CHECK(ui.shown().size()==2 && ui.profile().items.size()==main.items.size()+2);
    CHECK(!problems(ui.profile(),desk));
    auto first=ui.shown()[0],last=ui.shown()[1];
    auto a=lookup(ui.profile(),first),b=lookup(ui.profile(),last);CHECK(a && b);
    CHECK(a->extra==id && b->extra==id);
    auto left=resolve(*a,ui.profile(),desk),right=resolve(*b,ui.profile(),desk);
    CHECK(left.valid() && right.valid() && monitor.work.includes(left.frame) && monitor.work.includes(right.frame));
    CHECK(at(ui.profile(),desk,left.frame.centre())==a);
    CHECK(merge(ui.profile(),desk,first,4)==Problem::Incompatible);
    CHECK(distribute(ui.profile(),desk,{first,4},true)==Problem::Incompatible);
    auto portableDoc=serialize(ui.book);CHECK(parseBook(portableDoc)==ui.book);
    auto pair=screens;pair.pop_back();auto unplugged=workspace(cfg,pair);
    CHECK(problems(ui.profile(),unplugged)==0 && !at(ui.profile(),unplugged,left.frame.centre()));
    CHECK(resolve(*a,ui.profile(),unplugged).problem==Problem::Disconnected);
    CHECK(resolve(*a,ui.profile(),workspace(cfg,screens)).frame==left.frame);
    ui.action(Action::Front);CHECK(ui.surfaceId.empty() && ui.shown().size()==1);
    ui.action(Action(int(Action::QuickZone)+4));CHECK(ui.surfaceId==id && ui.selected()->id==first);
    ui.action(Action::Clear);CHECK(ui.profile()==main && ui.shown().empty());
    ui.action(Action::DrawZone);ui.begin({-3000,120},{3,3},false);
    ui.track({-1900,800},true);ui.finish();
    CHECK(ui.shown().size()==1 && ui.selected() && ui.selected()->extra==id);
    ui.action(Action::Rear);CHECK(ui.surfaceId.empty() && ui.shown().size()==3);
    auto rects=windows();rects.push_back(left.frame);rects.push_back(right.frame);
    auto report=recognize(cfg,book,screens,rects);
    CHECK(report.extras==2 && report.count()==9 && report.inferred);
    CHECK(at(book.profile(),workspace(cfg,screens),right.frame.centre())->extra==id);
    auto path=fs::temp_directory_path()/(L"DeskExport-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64())+L".json");
    CHECK(!fs::exists(path));exportProfile(path,book.profile());
    CHECK(importProfile(path).items.size()==7);
    std::ifstream stream(path);std::string bytes{std::istreambuf_iterator<char>(stream),{}};
    CHECK(bytes.find(id)==bytes.npos);stream.close();CHECK(fs::remove(path));
}
void photoSelection() {
    using namespace photo;
    photo::Selection rectangle;rectangle.desktop={-12,-10,30,20};
    rectangle.update({0,0});CHECK(!rectangle.valid());
    rectangle.start({-3,-1});CHECK(!rectangle.valid());
    rectangle.update({-8,-7});CHECK(rectangle.valid());
    CHECK(rectangle.area==Rect{-8,-7,-2,0});
    rectangle.update({45,300});
    CHECK(rectangle.valid() && rectangle.area==Rect{-3,-1,30,20});
    photo::Selection window;window.mode=Mode::Window;window.desktop=rectangle.desktop;
    window.windows={{-5,-6,8,10},{-25,-15,25,13}};
    window.update({-4,-2});CHECK(!window.valid() && window.area==window.windows[0]);
    window.start({-4,-2});CHECK(window.valid() && window.area==window.windows[0]);
    window.update({-11,-2});CHECK(window.area==Rect{-12,-10,25,13});
    window.update({28,18});CHECK(!window.valid());
    std::array<DWORD,24> data{};
    for(unsigned i=0;i<data.size();++i)data[i]=0x00010000u+i;
    Rect screen{-4,-3,2,1};
    auto h=crop(data,screen,{-3,-2,0,0});
    CHECK(h);
    auto head=static_cast<BITMAPINFOHEADER*>(GlobalLock(h));CHECK(head);
    CHECK(head->biWidth==3 && head->biHeight==2 && head->biBitCount==32 && head->biSizeImage==24);
    auto out=reinterpret_cast<const DWORD*>(head+1);
    for(unsigned i=0;i<6;++i)CHECK(out[i]==(0xff000000u|data[(i<3?13:7)+i%3]));
    GlobalUnlock(h);CHECK(!GlobalFree(h));
    CHECK(!crop(data,screen,{0,-2,3,0}));
    CHECK(!crop(std::span<const DWORD>{data}.first(21),screen,screen));
    CHECK(!crop(data,screen,{}));CHECK(!imageBytes({0,0,100000,200000}));
    CHECK(!imageBytes({0,0,5.5,6}) && !imageBytes({2,2,1,1}));
    CHECK(imageBytes({-4200,-2200,3000,2600})==7200u*4800u*4u);
    HWND owner=CreateWindowExW(0,L"STATIC",L"Isolated test",0,0,0,0,0,HWND_MESSAGE,nullptr,GetModuleHandleW(nullptr),nullptr);
    CHECK(owner && !IsWindowVisible(owner));
    Safety safety;Picker picker;CHECK(!picker.open(owner,{},Mode::Window,safety));
    CHECK(!picker.visible());picker.close();CHECK(DestroyWindow(owner));
}
void photoCommands() {
    using namespace photo;
    const CaptureKeys normal{};
    CHECK(binding(normal,0)==smb::Chord{0,VK_SNAPSHOT});CHECK(binding(normal,1)==smb::Chord{MOD_SHIFT,VK_SNAPSHOT});
    CHECK(binding(normal,2)==smb::Chord{3,VK_F9});CHECK(binding(normal,3)==smb::Chord{7,VK_F9});
    CHECK(binding({false,MacroKey::Numpad0},2)==smb::Chord{0,VK_NUMPAD0});
    CHECK(binding({true,MacroKey::Numpad0},3)==smb::Chord{MOD_CONTROL,VK_NUMPAD0});
    CHECK(!requested(normal,15,firstPhoto,MAKELPARAM(MOD_ALT,VK_SNAPSHOT)));
    CHECK(!requested(normal,15,firstPhoto+1,MAKELPARAM(0,VK_SNAPSHOT)));
    CHECK(!requested(normal,0,firstPhoto,MAKELPARAM(0,VK_SNAPSHOT)));
    CHECK(!requested(normal,15,firstPhoto+4,MAKELPARAM(0,VK_SNAPSHOT)));
    for(bool print:{false,true})for(unsigned m=0;m<=unsigned(MacroKey::Numpad0);++m) {
        CaptureKeys keys{print,MacroKey(m)};
        auto setup=defaults(deskScreens());setup.prefs.capture=keys;
        CHECK(decode(encode(setup))==setup);
        for(unsigned i=0;i<4;++i) {
            auto key=binding(keys,i);
            auto mode=requested(keys,15,firstPhoto+i,MAKELPARAM(key.mods|MOD_NOREPEAT,key.key));
            CHECK(bool(mode)==(i<2?print:m!=0));if(mode)CHECK(*mode==(i&1?Mode::Window:Mode::Rectangle));
        }
    }
    HWND owner=CreateWindowExW(0,L"STATIC",L"Keys test",0,0,0,0,0,HWND_MESSAGE,nullptr,GetModuleHandleW(nullptr),nullptr);
    CHECK(owner && !IsWindowVisible(owner));
    photo::Shortcuts keys;keys.bind(owner,{false,MacroKey::Off});CHECK(!keys.active() && !keys.missing());
    bool reserved=RegisterHotKey(owner,firstPhoto-1,MOD_NOREPEAT,VK_F14)!=0;
    keys.bind(owner,{false,MacroKey::F14});
    CHECK((keys.missing()&4) && !(keys.active()&4));
    CHECK((keys.missing()|keys.active())==12);
    if(reserved) {
        CHECK(UnregisterHotKey(owner,firstPhoto-1));
        keys.bind(owner,{false,MacroKey::F14});CHECK(keys.active()&4);
    }
    keys.release();CHECK(!keys.active() && !keys.missing());CHECK(DestroyWindow(owner));
}
void deskPanel() {
    auto screens=deskScreens();auto settings=defaults(screens);CHECK(suggestDocks(settings,screens));
    auto initial=examples(workspace(settings,screens));Draft ui(settings,screens,initial);
    ui.confirmed=true;
    ui.action(Action::TabDocks);CHECK(ui.tab==6 && ui.currentDock().edge==Edge::Left);
    ui.action(Action::DockRight);CHECK(ui.currentDock().edge==Edge::Right);
    ui.undo();CHECK(ui.currentDock().edge==Edge::Left);
    ui.redo();CHECK(ui.currentDock().edge==Edge::Right);
    ui.action(Action::NativeDock);CHECK(ui.currentDock().edge==Edge::None);
    ui.action(Action::DockLeft);CHECK(ui.setup==settings);
    ui.action(Action::TabDesks);CHECK(ui.tab==5);
    ui.editVersion(Action::DeskCopy,L"Outra");CHECK(ui.book.others.size()==1 && ui.tab==5);
    ui.action(Action::DockTop);
    ui.editVersion(Action::DeskRename,L"Terceira");CHECK(ui.book.deskName==L"Terceira");
    ui.editVersion(Action::DeskMenu);CHECK(ui.book.deskName==L"Principal" && ui.setup==settings);
    ui.editVersion(Action::DeskDelete);CHECK(ui.book.others.empty() && ui.book.deskName==L"Terceira");
    ui.undo();CHECK(ui.book.deskName==L"Principal" && ui.book.others.size()==1);
    auto before=static_cast<const DeskState&>(ui);
    ui.detect(windows());CHECK(ui.book.others.size()==2 && ui.profile().items.size()==7 && ui.tab==5);
    ui.undo();CHECK(static_cast<const DeskState&>(ui)==before);
    ui.redo();CHECK(ui.profile().items.size()==7);
    ui.action(Action::TabPhotos);CHECK(ui.tab==7);
    ui.action(Action::PhotoPrint);CHECK(!ui.setup.prefs.capture.print);
    ui.undo();CHECK(ui.setup.prefs.capture.print);
    ui.action(Action::Simulate);CHECK(ui.preview);
    ui.preview->start({.001,.25});ui.preview->step({-50,0});
    CHECK(ui.preview->onExtra() && ui.preview->crossings==1);
    ui.preview->step({65,0});CHECK(!ui.preview->onExtra() && ui.preview->crossings==2);
    ui.cancelPreview();
    Gdiplus::GdiplusStartupInput input;ULONG_PTR token{};
    CHECK(Gdiplus::GdiplusStartup(&token,&input,nullptr)==Gdiplus::Ok);
    const CLSID png{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
    for(int tab:{5,6,7})for(double scale:{.75,1.,1.25,1.5}) {
        ui.tab=tab;
        Gdiplus::Bitmap picture(int(panelWidth*scale),int(panelHeight*scale),PixelFormat32bppPARGB);
        {Gdiplus::Graphics g(&picture);paintStudio(g,ui,scale);CHECK(g.GetLastStatus()==Gdiplus::Ok);}
        CHECK(ui.button({125,195})==Action::Recognize);
        CHECK(ui.button({578,117})==Action::TabDocks);
        CHECK(ui.button({831,33})==Action::TabPhotos);
        CHECK(ui.button({1041,119})==Action::TabDesks);
        for(const auto& control:ui.controls) {
            CHECK(Rect{0,0,panelWidth,panelHeight}.includes(control.r));
            CHECK(ui.button(control.r.centre())==control.action);
        }
        if(scale==1.)CHECK(picture.Save((L"desk-"+std::to_wstring(tab)+L".png").c_str(),&png,nullptr)==Gdiplus::Ok);
    }
    Gdiplus::GdiplusShutdown(token);
}
}
void deskTests() {
    RUN(bidirectionalEdges);RUN(readWindows);RUN(desksOnDisk);RUN(extraScreenZones);RUN(photoSelection);RUN(photoCommands);RUN(deskPanel);
}
