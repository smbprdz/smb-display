#include "snap.hpp"
#include "check.hpp"
#include <cmath>
#include <future>
#include <thread>

namespace {
using namespace smb;
using namespace smb::zones;
Desk testSpace() {
    return {{{Surface{{-1300,-2100,2500,0},{-1300,-2100,2500,-50},{{250,-1200,1680,0}}},
              Surface{{0,0,1920,1080},{0,0,1920,1032},{}}}}};
}
void terminalPermissions() {
    const DWORD normal=SECURITY_MANDATORY_MEDIUM_RID,high=SECURITY_MANDATORY_HIGH_RID;
    CHECK(terminalPeer(true,true,high,high,true,true));
    CHECK(terminalPeer(false,false,normal,normal,true,true));
    CHECK(terminalPeer(true,false,high,normal,true,true));
    CHECK(!terminalPeer(false,true,normal,high,true,true));
    CHECK(!terminalPeer(true,true,normal,high,true,true));
    CHECK(!terminalPeer(false,true,high,high,true,true));
    CHECK(!terminalPeer(true,true,high,high,false,true));
    CHECK(!terminalPeer(true,true,high,high,true,false));
    CHECK(!terminalPeer(true,true,0,high,true,true));
    CHECK(!terminalPeer(false,false,normal,0,true,true));
    CHECK(!terminalPeer(false,false,normal,high,true,true));
    CHECK(!terminalPeer(true,true,SECURITY_MANDATORY_SYSTEM_RID,SECURITY_MANDATORY_SYSTEM_RID,true,true));
    CHECK(!terminalPeer(true,true,high,high+1,true,true));
    CHECK(!terminalPeer(false,false,normal,normal,false,true));
}
void terminalFamilies() {
    CHECK(terminalIdentity(L"CASCADIA_HOSTING_WINDOW_CLASS",L"WindowsTerminal.exe"));
    CHECK(terminalIdentity(L"CASCADIA_HOSTING_WINDOW_CLASS",L"WINDOWSTERMINALPREVIEW.EXE"));
    CHECK(terminalIdentity(L"ConsoleWindowClass",L"conhost.exe"));
    CHECK(terminalIdentity(L"ConsoleWindowClass",L"OpenConsole.exe"));
    CHECK(terminalIdentity(L"mintty",L"mintty.exe"));
    CHECK(terminalIdentity(L"Alacritty",L"alacritty.exe"));
    CHECK(terminalIdentity(L"org.wezfurlong.wezterm",L"wezterm-gui.exe"));
    CHECK(!terminalIdentity(L"ConsoleWindowClass",L"WindowsTerminal.exe"));
    CHECK(!terminalIdentity(L"#32770",L"conhost.exe"));
    CHECK(!terminalIdentity(L"PseudoConsoleWindow",L"pwsh.exe"));
    CHECK(!terminalIdentity(L"CASCADIA_HOSTING_WINDOW_CLASS",L"WindowsTerminal.exe.bak"));
    CHECK(!terminalIdentity(L"other",L"unknown.exe"));
}
void dragReleaseOrder() {
    DropCapture input;
    DropSample down{{-300.5,-1010.5},125,MOD_SHIFT,false};
    input.record(down);
    CHECK(!input.finish(130));
    input.listen();
    CHECK(input.watching());
    input.record(down);
    CHECK(!input.watching());
    input.record({{0,0},140,0,false});
    auto released=input.finish(171);
    CHECK(released && released->point==down.point);
    CHECK(dropModifier(Modifier::Shift,released,false));
    CHECK(!dropModifier(Modifier::Alt,released,true));
    CHECK(!dropModifier(Modifier::Ctrl,released,true));
    CHECK(dropModifier(Modifier::None,released,false));
    CHECK(!input.finish(190));
    input.listen();input.record({{100,200},200,0,false});
    CHECK(!dropModifier(Modifier::Shift,input.finish(245),true));
    CHECK(dropModifier(Modifier::Shift,{},true));
    input.listen();input.record({{200,400},210,MOD_SHIFT,true});
    auto cancel=input.finish(240);CHECK(cancel && cancel->cancelled);
    CHECK(!dropModifier(Modifier::None,cancel,true));
    input.listen();input.record(down);
    CHECK(!input.finish(1000));
    input.listen();input.record({{2,-309},0xfffffffe,MOD_ALT|MOD_CONTROL,false});
    auto wrapped=input.finish(5);
    CHECK(wrapped && dropModifier(Modifier::Ctrl,wrapped,false));
    CHECK(dropModifier(Modifier::Alt,wrapped,false));
    input.listen();input.record(down);input.listen();CHECK(!input.finish(130));
    CHECK(!input.watching());
}
void terminalGrid() {
    Rect area{1200,-950,2400,-40},ideal{1206,-944,2392,-48};
    Surface screen{{-1280,-2200,2400,0},{-1280,-2200,2400,-40},{{0,-970,1200,0}}};
    auto actual=ideal;actual.r-=1;actual.b+=4;
    CHECK(acceptsGrid(actual,ideal,area,screen,96));
    CHECK(shrinkGridRequest(ideal,actual,area,96)==ideal);
    actual=ideal;actual.r-=10;actual.b-=17;
    CHECK(acceptsGrid(actual,ideal,area,screen,96));
    actual=ideal;actual.b+=10;
    CHECK(!acceptsGrid(actual,ideal,area,screen,96));
    auto retry=shrinkGridRequest(ideal,actual,area,96);
    CHECK(retry.b==ideal.b-11 && retry.t==ideal.t && retry.r==ideal.r);
    CHECK(acceptsGrid(retry,ideal,area,screen,96));
    actual=ideal;actual.r+=10;actual.b+=12;
    retry=shrinkGridRequest(ideal,actual,area,96);
    CHECK(retry.b==ideal.b-13 && retry.r==ideal.r-11);
    CHECK(!acceptsGrid(actual,ideal,area,screen,96));
    CHECK(!acceptsGrid(offset(ideal,{-8,0}),ideal,area,screen,96));
    actual=ideal;actual.r-=30;
    CHECK(!acceptsGrid(actual,ideal,area,screen,96));
    actual=ideal;actual.r-=16;actual.b-=26;
    CHECK(!acceptsGrid(actual,ideal,area,screen,96));
    CHECK(acceptsGrid(actual,ideal,area,screen,144));
    screen.holes.push_back({1500,-980,1590,-800});
    CHECK(!acceptsGrid(ideal,ideal,area,screen,96));
}
void dragDecisions() {
    DragGesture drag{};drag.eligible=true;
    CHECK(decideDrop(drag,true,false,true,false,true,true)==Drop::Snap);
    CHECK(decideDrop(drag,true,false,true,true,true,true)==Drop::Snap);
    CHECK(decideDrop(drag,true,false,false,false,true,true)==Drop::Ignore);
    CHECK(decideDrop(drag,true,false,false,true,true,true)==Drop::Restore);
    CHECK(decideDrop(drag,true,false,true,true,false,true)==Drop::Restore);
    CHECK(decideDrop(drag,true,true,true,true,true,true)==Drop::Ignore);
    CHECK(decideDrop(drag,false,false,true,true,true,true)==Drop::Ignore);
    CHECK(decideDrop(drag,true,false,true,true,true,false)==Drop::Ignore);
    drag.cancelled=true;
    CHECK(decideDrop(drag,true,false,true,true,true,true)==Drop::Ignore);
    drag.cancelled=false;drag.eligible=false;
    CHECK(decideDrop(drag,true,false,true,false,true,true)==Drop::Ignore);
    CHECK(isBorder(HTLEFT)&&isBorder(HTBOTTOMRIGHT)&&!isBorder(HTCAPTION)&&!isBorder(HTCLIENT));
    CHECK(modifierDown(Modifier::None));
}
void restoreGeometry() {
    auto d=testSpace();
    Rect previous{0,0,1600,1210};Rect current{120,-1350,750,-650};
    for(auto p:{Point{-1100,-1990},Point{410,-1340},Point{2320,-80},Point{1286,512}}) {
        auto restored=restoreNear(previous,p,d,current);
        CHECK(usable(restored));
        CHECK(d.get(p.y>=0).clear(restored));
        CHECK(restored.width()<=previous.width() && restored.height()<=previous.height());
    }
    CHECK(restoreNear(previous,{450,-1000},d,current)==current);
    CHECK(restoreNear(previous,{7000,500},d,current)==current);
}
LRESULT CALLBACK mock(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==WM_GETMINMAXINFO) {
        auto lim=reinterpret_cast<MINMAXINFO*>(lp);lim->ptMinTrackSize={320,240};return 0;
    }
    return DefWindowProcW(w,msg,wp,lp);
}
void nativePlacement() {
    WNDCLASSW wc{};wc.lpfnWndProc=mock;wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpszClassName=L"SIMBA.SMBDisplay.LocalTest";
    CHECK(RegisterClassW(&wc));
    auto w=CreateWindowExW(0,wc.lpszClassName,L"SMB Display | Bancada",WS_OVERLAPPEDWINDOW,
                           180,150,800,500,nullptr,nullptr,wc.hInstance,nullptr);
    CHECK(w && !IsWindowVisible(w));
    CHECK(!compatible(w));
    auto ref=compatible(w,true);
    CHECK(ref && ref->current());
    CHECK(!fits(w,{0,0,319,241}));
    CHECK(!fits(w,{0,0,400,239}));
    CHECK(fits(w,{0,0,330,260}));
    auto base=frameOf(w);CHECK(base);
    auto d=testSpace();Profile p;preset(p,d,false,Preset::Columns);
    for(auto& z:p.items) {
        auto a=resolve(z,p,d);CHECK(a.valid() && d.get(false).clear(a.frame));
        CHECK(fits(w,a.frame) && put(*ref,a.frame));
        auto actual=frameOf(w);
        CHECK(actual && actual->visible==a.frame && !IsWindowVisible(w));
    }
    CHECK(put(*ref,base->outer));
    CHECK(frameOf(w)->outer==base->outer);
    HintWindows hints;
    hints.show(d,p,1,false);CHECK(hints.count()==3);
    hints.show(d,p,2,false);CHECK(hints.count()==3);
    hints.show(d,p,2,false,true);CHECK(hints.count()==3);
    hints.show(d,p,2,false,false);CHECK(hints.count()==3);
    hints.clear();CHECK(hints.count()==0);
    d.displays[0].holes.push_back({-950,-1000,-500,-10});
    hints.show(d,p,0,false);CHECK(hints.count()==2);
    hints.clear();
    DestroyWindow(w);
    CHECK(!ref->current() && !put(*ref,base->outer));
    UnregisterClassW(wc.lpszClassName,wc.hInstance);
}
void workerPlacement() {
    // A second UI thread exercises the same asynchronous positioning path as
    // third party applications, without ever making a window visible.
    struct Worker {
        std::promise<HWND> handle;
        HWND w=nullptr;
        std::thread thread;
        Worker():thread([this] {
            WNDCLASSW wc{};wc.lpfnWndProc=mock;wc.hInstance=GetModuleHandleW(nullptr);
            wc.lpszClassName=L"SIMBA.SMBDisplay.AsyncFixture";
            HWND window=nullptr;
            if(RegisterClassW(&wc))
                window=CreateWindowExW(0,wc.lpszClassName,L"SMB Display | Fixture",WS_OVERLAPPEDWINDOW,
                    55,70,850,580,nullptr,nullptr,wc.hInstance,nullptr);
            handle.set_value(window);
            if(window) {
                MSG msg{};
                while(GetMessageW(&msg,nullptr,0,0)>0)DispatchMessageW(&msg);
                DestroyWindow(window);
            }
            UnregisterClassW(wc.lpszClassName,wc.hInstance);
        }) {w=handle.get_future().get();}
        ~Worker() {
            if(w)PostThreadMessageW(GetWindowThreadProcessId(w,nullptr),WM_QUIT,0,0);
            if(thread.joinable())thread.join();
        }
    } worker;
    CHECK(worker.w && !IsWindowVisible(worker.w));
    auto key=compatible(worker.w,true);
    CHECK(key && key->current() && key->thread!=GetCurrentThreadId());
    auto desk=testSpace();
    auto before=frameOf(worker.w);CHECK(before);
    CHECK(!fits(worker.w,{0,0,220,210}));
    Profile p;preset(p,desk,false,Preset::Header);preset(p,desk,true,Preset::Columns);
    auto apply=[&](Rect goal) {
        CHECK(fits(worker.w,goal) && put(*key,goal));
        auto until=GetTickCount64()+1500;
        while(GetTickCount64()<until) {
            auto result=frameOf(worker.w);
            if(result && result->outer==goal)return true;
            std::this_thread::yield();
        }
        return false;
    };
    for(auto& z:p.items) {
        auto zone=resolve(z,p,desk);
        CHECK(zone.valid() && apply(zone.frame));
    }
    CHECK(apply(before->outer));
    CHECK(!IsWindowVisible(worker.w));
}
}
void snapTests() {RUN(terminalPermissions);RUN(terminalFamilies);RUN(dragReleaseOrder);RUN(terminalGrid);RUN(dragDecisions);RUN(restoreGeometry);RUN(nativePlacement);RUN(workerPlacement);}
