#pragma once
#include "safety.hpp"

namespace smb {
// Unaccelerated device counts are a last resort only when desktop coordinates
// have already stopped at a physical side. Tangential movement belongs to Win32.
class EdgeIntent {
    Edge previous_=Edge::None;
    DWORD last_{};
public:
    Point observe(Rect front,Point pixel,Point raw,DWORD time,DWORD lastX,DWORD lastY) noexcept;
    void reset() noexcept { previous_=Edge::None;last_=0; }
};
struct Stats {
    unsigned long long moves{},crossings{},rawFallbacks{},stops{},maxTicks{},totalTicks{};
    double meanUs() const noexcept;
    double peakUs() const noexcept;
};
class Input {
    Safety& safety_;
    Settings config_;
    Screens screens_;
    Layout geometry_;
    std::thread worker_;
    HANDLE ready_{};
    std::atomic<DWORD> tid_{};
    std::atomic<bool> closing_{},installed_{};
    std::atomic<unsigned long long> moves_{},crossings_{},fallbacks_{},stops_{},peak_{},total_{};
    HHOOK hook_{};
    HWND rawWindow_{};
    DWORD lastX_{},lastY_{};
    ULONGLONG checkTime_{};
    Motion motion_{};
    EdgeIntent intent_;
    Point precise_{};
    POINT expected_{};
    RECT desktop_{};
    HWND checked_{};
    bool have_{},warping_{},pending_{};
    unsigned mismatches_{};
    static thread_local Input* current_;
    static LRESULT CALLBACK hook(int,WPARAM,LPARAM) noexcept;
    static LRESULT CALLBACK sink(HWND,UINT,WPARAM,LPARAM) noexcept;
    void raw(HRAWINPUT id) noexcept;
    void run() noexcept;
    void serve();
    bool apply(POINT origin,Point delta,bool raw) noexcept;
    bool eligible(POINT& p) noexcept;
    void checkContext();
    void fail(Reason why) noexcept;
public:
    explicit Input(Safety& safety):safety_(safety) {}
    ~Input();
    Input(const Input&)=delete;
    Input& operator=(const Input&)=delete;
    bool begin(const Settings&,const Screens&,unsigned permit,bool trial);
    void end() noexcept;
    static bool contextAvailable() noexcept;
    bool installed() const noexcept {return installed_.load();}
    Stats stats() const noexcept;
};
} // namespace smb
