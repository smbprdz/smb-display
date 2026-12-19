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
    CHECK(raw.observe(front,{50,0},{3,-4},0xfffffffe,105,0xfffffff0)==Point{});
    CHECK(raw.observe(front,{50,0},{3,-4},2,1,0xfffffffe)==Point{0,-4});
}
void emergencyLoop() {
    // The live tray might already own the product defaults. This test
    // registers a separate pair and verifies its own conflict and cleanup.
    Shortcuts keys{{7,VK_F7},{7,VK_F6}};
    Safety channel;
    CHECK(channel.start(nullptr,keys,true));
    CHECK(channel.ready() && channel.editorKey());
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
    CHECK(!channel.ready());
    CHECK(channel.start(nullptr,keys));
    CHECK(channel.ping(channel.ticket()) && !channel.verified());
    CHECK(!channel.verified() && !channel.active());
    CHECK(!channel.arm(channel.ticket(),false));
    channel.close();
    CHECK(RegisterHotKey(nullptr,0x4132,keys.stop.mods,keys.stop.key));
    CHECK(UnregisterHotKey(nullptr,0x4132));
}
} // namespace
void safetyTests() {RUN(suspensionPriority);RUN(clippedIntent);RUN(emergencyLoop);}
