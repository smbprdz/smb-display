#include "check.hpp"
#include "input.hpp"
#include <thread>
using namespace smb;
namespace {
void suspensionPriority() {
    Latch gate;
    CHECK(!gate.active());
    auto ticket=gate.generation();
    gate.stop(Reason::Emergency);
    CHECK(!gate.arm(ticket));
    CHECK(gate.arm(gate.generation()));
    CHECK(gate.active());
    gate.stop(Reason::Topology);
    CHECK(!gate.active() && gate.reason()==Reason::Topology);
    for(int i=0;i<128;++i) {
        const unsigned request=gate.generation();
        std::thread t([&gate]{gate.stop(Reason::Emergency);});
        gate.arm(request); t.join();
        CHECK(!gate.active());
    }
}
void clippedIntent() {
    Rect front{-200,0,1500,900};
    EdgeIntent raw;
    CHECK(raw.observe(front,{-200,45},{-3,9},100,98,98)==Point{});
    CHECK(raw.observe(front,{-200,46},{-3,9},101,101,99)==Point{});
    CHECK(raw.observe(front,{-200,49},{-3,9},105,101,105)==Point{-3,0});
    CHECK(raw.observe(front,{-200,48},{3,-1},109,101,106)==Point{});
    CHECK(raw.observe(front,{1499,45},{2,2},110,101,106)==Point{});
    CHECK(raw.observe(front,{1499,45},{333,2},112,101,111)==Point{128,0});
    CHECK(raw.observe(front,{1499,45},{3,0},114,116,102)==Point{});
    raw.reset();
    CHECK(raw.observe(front,{50,0},{3,-4},0xfffffffe,105,0xfffffffd)==Point{});
    CHECK(raw.observe(front,{50,0},{3,-4},2,1,0xfffffffe)==Point{0,-4});
}
void focusAndEdges() {
    CHECK(desktopOverlay(L"#32768",L""));
    CHECK(desktopOverlay(L"Shell_SecondaryTrayWnd",L""));
    CHECK(desktopOverlay(L"Windows.UI.Core.CoreWindow",L"ShellExperienceHost.exe"));
    CHECK(desktopOverlay(L"Windows.UI.Core.CoreWindow",L"ScreenClippingHost.exe"));
    CHECK(desktopOverlay(L"WinUIDesktopWin32WindowClass",L"SNIPPINGTOOL.EXE"));
    CHECK(!desktopOverlay(L"Windows.UI.Core.CoreWindow",L"Game.exe"));
    CHECK(!desktopOverlay(L"CASCADIA_HOSTING_WINDOW_CLASS",L"other.exe"));
    CHECK(!desktopOverlay(L"",L"NotSnippingTool.exe"));
    CHECK(!Preferences{}.pauseFullScreen);
    RECT tv{-1350,-2160,2490,0};
    RECT extended{-1358,-2168,2498,8};
    CHECK(!coversDesktop(extended,tv,true,WS_OVERLAPPEDWINDOW));
    CHECK(!coversDesktop({-8,-8,1928,1040},{0,0,1920,1080},true,WS_OVERLAPPEDWINDOW));
    CHECK(coversDesktop(tv,tv,false,WS_POPUP));
    CHECK(coversDesktop(tv,tv,true,WS_POPUP));
    CHECK(coversDesktop(extended,tv,false,WS_POPUP));
    CHECK(!coversDesktop({0,0,800,400},tv,false,WS_OVERLAPPEDWINDOW));
    Rect front{0,0,1920,1080};
    EdgeIntent raw;
    CHECK(raw.observe(front,{0,472},{-1,0},200,40,150)==Point{-1,0});
    raw.reset();
    CHECK(raw.observe(front,{1919,410},{4,-18},300,260,300)==Point{4,0});
    raw.reset();
    CHECK(raw.observe(front,{350,0},{3,-1},210,210,200)==Point{0,-1});
    raw.reset();
    CHECK(raw.observe(front,{0,311},{-3,1},300,300,300)==Point{});
    CHECK(raw.observe(front,{0,311},{-3,1},301,300,301)==Point{-3,0});
    CHECK(raw.observe(front,{0,311},{-3,1},302,303,302)==Point{});
    raw.reset();
    CHECK(raw.observe(front,{0,0},{-3,-8},500,400,400)==Point{0,-8});
}
void emergencyLoop() {
    // The live tray might already own the product defaults. This test
    // registers a separate pair and verifies its own conflict and cleanup.
    Shortcuts keys{{7,VK_F7},{7,VK_F6}};
    Safety channel;
    CHECK(channel.start(nullptr,keys,true));
    CHECK(channel.ready() && channel.editorKey() && channel.responsive());
    CHECK(!channel.arm(channel.ticket(),false));
    CHECK(channel.ping(channel.ticket()) && !channel.active() && !channel.verified());
    auto stale=channel.ticket();
    CHECK(channel.proveDelivery() && !channel.active() && !channel.verified());
    CHECK(channel.userHold() && !channel.ping(stale));
    CHECK(!channel.arm(channel.ticket(),true));
    CHECK(channel.proveTimeout());
    CHECK(channel.reason()==Reason::Expired && !channel.active());
    {
        Safety conflict;
        CHECK(!conflict.start(nullptr,keys));
        CHECK(!conflict.verified() && !conflict.arm(conflict.ticket(),false));
    }
    CHECK(channel.proveDelivery());
    channel.close();
    CHECK(!channel.ready() && !channel.responsive());
    CHECK(channel.start(nullptr,keys));
    CHECK(channel.ping(channel.ticket()) && !channel.verified());
    CHECK(!channel.verified() && !channel.active() && channel.responsive());
    CHECK(!channel.arm(channel.ticket(),false));
    channel.close();
    CHECK(RegisterHotKey(nullptr,0x4132,keys.stop.mods,keys.stop.key));
    CHECK(UnregisterHotKey(nullptr,0x4132));
}
} // namespace
void safetyTests() {RUN(suspensionPriority);RUN(clippedIntent);RUN(focusAndEdges);RUN(emergencyLoop);}
