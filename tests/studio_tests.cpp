#include "zone_editor.hpp"
#include "check.hpp"
#include <algorithm>

namespace {
using namespace smb;
using namespace smb::zones;
Screens studioScreens() {
    Screen f,r;
    f.id="1234567890abcdef";f.area={0,0,1920,1080};f.primary=true;f.work={0,0,1920,1032};
    r.id="1111222233334444";r.area={-1400,-2160,2440,0};r.work={-1400,-2160,2440,-48};
    return {f,r};
}
void gesturalEditor() {
    auto screens=studioScreens();auto settings=defaults(screens);
    auto d=workspace(settings,screens);auto book=starter(d);
    Draft ui(settings,screens,book);
    ui.cycleAll(1);
    CHECK(ui.selected()!=nullptr && ui.selected()->name==L"Esquerda");
    ui.action(Action::Clear);CHECK(ui.shown().empty() && ui.canUndo());
    ui.action(Action::DrawZone);ui.begin({-1350,-2070},{5,5},false);
    ui.track({-550,-920});ui.finish();
    CHECK(ui.shown().size()==1 && ui.selected() && !ui.drawing);
    auto id=ui.id();
    ui.rename(L"Chat",false);
    ui.action(Action::Lock);
    auto locked=ui.book;
    ui.nudge(25,5,false);CHECK(ui.book==locked && !ui.hint.empty());
    ui.action(Action::Lock);ui.action(Action::SplitX);
    CHECK(ui.shown().size()==2);
    ui.action(Action::SelectAll);ui.action(Action::EqualX);ui.action(Action::Join);
    CHECK(ui.shown().size()==1 && ui.id()==id);
    ui.action(Action::CopyZone);CHECK(ui.shown().size()==2 && ui.id()!=id);
    ui.undo();CHECK(ui.shown().size()==1);ui.redo();CHECK(ui.shown().size()==2);
    auto prior=ui.book;
    ui.action(Action::DrawZone);ui.begin({-650,-1850},{1,1},false);
    ui.track({1100,-480});ui.finish();
    CHECK(!ui.hint.empty() && ui.book==prior);
    ui.action(Action::DrawZone);ui.begin({-650,-1850},{1,1},false);
    ui.track({-400,-1300});ui.finish(false);
    CHECK(ui.book==prior);
    ui.action(Action::Front);CHECK(ui.front && ui.shown().size()==1);
    ui.action(Action::SplitY);CHECK(ui.shown().size()==2);
    ui.action(Action::SelectAll);ui.action(Action::Join);
    ui.action(Action::TabLayout);ui.action(Action::GapUp);ui.action(Action::PadUp,true);
    CHECK(ui.profile().gap==13 && ui.profile().margin==13);
    ui.action(Action::Active);CHECK(!ui.profile().enabled);
    ui.action(Action::Adapt);CHECK(!ui.profile().adapt);
    ui.action(Action::ModifierType);CHECK(ui.profile().modifier==Modifier::Ctrl);
    ui.action(Action::RememberApps);CHECK(ui.profile().remember);
    ui.action(Action::Maximize);CHECK(ui.profile().maximize);
    CHECK(serialize(ui.book).size()>100);
}
void studioGraphics() {
    auto screens=studioScreens();
    auto settings=defaults(screens);
    auto d=workspace(settings,screens);
    Draft ui(settings,screens,starter(d));
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token{};
    CHECK(Gdiplus::GdiplusStartup(&token,&input,nullptr)==Gdiplus::Ok);
    {
        const CLSID png{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
        for(int tab=0;tab<7;++tab) {
            if(tab==5)ui.cycleAll(1);
            if(tab==6)ui.action(Action::Simulate);
            ui.tab=tab%5;
            for(double scale:{.75,1.,1.25,1.5}) {
                Gdiplus::Bitmap bitmap(int(panelWidth*scale),int(panelHeight*scale),PixelFormat32bppPARGB);
                {Gdiplus::Graphics g(&bitmap);
                    paintStudio(g,ui,scale);CHECK(g.GetLastStatus()==Gdiplus::Ok);}
                CHECK(ui.button({1000,700})==Action::Apply && ui.button({842,705})==Action::Cancel);
                CHECK(ui.button({548,195})==Action::DrawZone);
                for(auto& ctl:ui.controls) {
                    CHECK(Rect{0,0,panelWidth,panelHeight}.includes(ctl.r));
                    CHECK(ui.button(ctl.r.centre())==ctl.action);
                }
                if(scale==1.)CHECK(bitmap.Save((L"studio-"+std::to_wstring(tab)+L".png").c_str(),&png,nullptr)==Gdiplus::Ok);
            }
        }
        ui.full=true;Gdiplus::Bitmap picture(1280,720,PixelFormat32bppPARGB);
        {Gdiplus::Graphics g(&picture);paintCanvas(g,ui,1280,720);CHECK(g.GetLastStatus()==Gdiplus::Ok);}
        CHECK(picture.Save(L"studio-overlay.png",&png,nullptr)==Gdiplus::Ok);
    }
    Gdiplus::GdiplusShutdown(token);
}
void studioNative() {
    auto screens=studioScreens();auto s=defaults(screens);
    auto start=starter(workspace(s,screens));
    HWND owner=CreateWindowExW(0,L"STATIC",L"Studio test",0,0,0,0,0,HWND_MESSAGE,nullptr,GetModuleHandleW(nullptr),nullptr);
    CHECK(owner);
    auto editor=std::make_shared<Studio>(owner,s,screens,start);
    editor->open(false);
    auto panel=editor->panel();
    CHECK(IsWindow(panel) && !IsWindowVisible(panel));
    InvalidateRect(panel,nullptr,FALSE);SendMessageW(panel,WM_PAINT,0,0);
    CHECK(!GetPropW(panel,L"SMBDisplay.Unsaved"));
    CHECK(!editor->consume(Action::ApplyAndStart));
    auto mouse=[&](int x,int y,int dx,int dy) {
        SendMessageW(panel,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));
        SendMessageW(panel,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(x+dx,y+dy));
        SendMessageW(panel,WM_LBUTTONUP,0,MAKELPARAM(x+dx,y+dy));
        SendMessageW(panel,WM_PAINT,0,0);
    };
    mouse(349,474,0,-6);
    CHECK(editor->calibration().physical.notebook.t<s.physical.notebook.t);
    CHECK(GetPropW(panel,L"SMBDisplay.Unsaved") && editor->value()==start);
    auto notebook=editor->calibration();
    mouse(224,623,0,0);
    CHECK(editor->calibration()==notebook);
    mouse(174,298,0,0);
    CHECK(editor->calibration()==notebook);
    mouse(591,34,0,0);
    CHECK(editor->calibration()==s);
    CHECK(!GetPropW(panel,L"SMBDisplay.Unsaved"));
    SendMessageW(panel,WM_KEYDOWN,'N',0);
    SendMessageW(panel,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(95,270));
    SendMessageW(panel,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(218,389));
    SendMessageW(panel,WM_LBUTTONUP,0,MAKELPARAM(218,389));
    CHECK(editor->value().profile().items.size()==start.profile().items.size()+1);
    SendMessageW(panel,WM_KEYDOWN,VK_RETURN,0);
    MSG msg{};CHECK(PeekMessageW(&msg,owner,wmFinishZones,wmFinishZones,PM_REMOVE));
    CHECK(msg.wParam==WPARAM(Action::Apply));
    CHECK(!editor->consume(Action::ApplyAndStart));
    CHECK(editor->consume(Action::Apply) && !editor->consume(Action::Apply));
    editor->notice(true,s.prefs.keys,false);
    SendMessageW(panel,WM_PAINT,0,0);
    mouse(990,700,0,0);
    CHECK(PeekMessageW(&msg,owner,wmFinishZones,wmFinishZones,PM_REMOVE));
    CHECK(msg.wParam==WPARAM(Action::ApplyAndStart) && editor->consume(Action::ApplyAndStart));
    editor->notice(true,s.prefs.keys,false);
    SendMessageW(panel,WM_PAINT,0,0);
    mouse(682,700,0,0);
    CHECK(PeekMessageW(&msg,owner,wmFinishZones,wmFinishZones,PM_REMOVE));
    CHECK(msg.wParam==WPARAM(Action::Apply) && editor->consume(Action::Apply));
    editor->notice(true,s.prefs.keys,true);
    SendMessageW(panel,WM_PAINT,0,0);
    mouse(990,700,0,0);
    CHECK(PeekMessageW(&msg,owner,wmFinishZones,wmFinishZones,PM_REMOVE));
    CHECK(msg.wParam==WPARAM(Action::Apply) && editor->consume(Action::Apply));
    editor.reset();CHECK(!IsWindow(panel));
    auto cancelled=std::make_shared<Studio>(owner,s,screens,start);
    cancelled->open(false);panel=cancelled->panel();
    InvalidateRect(panel,nullptr,FALSE);SendMessageW(panel,WM_PAINT,0,0);
    mouse(356,466,16,-10);
    CHECK(cancelled->calibration()!=s);
    SendMessageW(panel,WM_CLOSE,0,0);
    CHECK(PeekMessageW(&msg,owner,wmFinishZones,wmFinishZones,PM_REMOVE));
    CHECK(msg.wParam==WPARAM(Action::Close));
    cancelled.reset();CHECK(!IsWindow(panel) && !IsWindowVisible(owner));DestroyWindow(owner);
}
}
void studioTests(){
    RUN(gesturalEditor);RUN(studioGraphics);RUN(studioNative);
}
