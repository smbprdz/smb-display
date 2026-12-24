#pragma once
#include "config.hpp"
#include <windows.h>
#include <atomic>
#include <thread>

namespace smb {

constexpr UINT wmState=WM_APP+10;
constexpr UINT wmCalibrate=WM_APP+11;
enum class Reason { Idle, Active, Emergency, Unavailable, Topology, Exclusive, Excluded,
                    Desktop, Fault, Expired, Editing, Conflict, Position };
const wchar_t* label(Reason) noexcept;

// The hook only reads this latch. A stopped latch never needs the GUI thread.
class Latch {
    std::atomic<unsigned long long> state_{256};
public:
    unsigned generation() const noexcept { return unsigned(state_.load()>>8); }
    Reason reason() const noexcept {return static_cast<Reason>(state_.load()&255);}
    bool active() const noexcept { return reason()==Reason::Active; }
    bool arm(unsigned ticket) noexcept;
    void stop(Reason) noexcept;
};

class Safety {
    friend class App;
    // A ping proves the current emergency loop is responsive. Only App can
    // issue a one-generation permit after matching the user's startup link.
    bool prepareResident(unsigned ticket) noexcept;
    // One-shot permission only after an explicit command or an approved login.
    bool prepareUser(unsigned ticket,bool trial) noexcept;
    unsigned autoTicket_=0,userTicket_=0;
    bool userTrial_=false,checked_=false;
    std::atomic<bool> userHold_{};
    Latch gate_;
    HWND owner_{};
    std::thread thread_;
    HANDLE ready_{}, proof_{}, answered_{};
    std::atomic<DWORD> tid_{};
    std::atomic<bool> available_{}, verified_{}, editing_{}, closing_{};
    std::atomic<unsigned long long> until_{};
    Shortcuts keys_{};
    bool proofOnly_=false;
    void run() noexcept;
public:
    Safety()=default;
    Safety(const Safety&)=delete;
    Safety& operator=(const Safety&)=delete;
    ~Safety();
    bool start(HWND owner, Shortcuts keys, bool proofOnly=false);
    void close() noexcept;
    bool userHold() const noexcept {return userHold_.load();}
    bool ping(unsigned ticket) noexcept;
    bool ready() const noexcept {return available_.load();}
    bool responsive() const noexcept {return checked_ && ready() && editorKey();}
    bool verified() const noexcept {return verified_.load() && ready();}
    bool editorKey() const noexcept {return editing_.load();}
    bool active() const noexcept {return gate_.active();}
    Reason reason() const noexcept {return gate_.reason();}
    unsigned ticket() const noexcept {return gate_.generation();}
    bool arm(unsigned ticket,bool trial) noexcept;
    void stop(Reason reason,bool notify=true) noexcept;
    // Exercises the registered message path on a separate, non-authorizing instance.
    bool proveDelivery();
    bool proveTimeout();
};

} // namespace smb
