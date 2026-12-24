#pragma once
#include "input.hpp"
#include "photo.hpp"
#include "startup.hpp"
#include "ui.hpp"
#include "snap.hpp"
#include "zone_editor.hpp"
#include <shellapi.h>

namespace smb {
constexpr UINT wmHandoff=WM_APP+84,wmCounters=WM_APP+85;
enum class Handoff : unsigned { Refused=0, Paused=1, ResumeKnown=2 };
// Resume only after consent, and only on a desk already approved for sign-in.
Handoff receiveHandoff(DWORD parent);

class App {
    Safety safety_;
    Input input_{safety_};
    photo::Shortcuts photoKeys_;
    photo::Picker picker_;
    unsigned photoMissing_{};
    void syncPhotos();
    void capture(photo::Mode);
    zones::Snap snap_{safety_,input_.release};
    std::shared_ptr<zones::Studio> studio_;
    std::optional<zones::DeskState> previousDesk_;
    bool resumeAfterEdit_=false;
    unsigned editorTicket_{};
    std::filesystem::path profileFile_;
    std::string previousSignature_;
    bool reflowPending_=false;
    bool zonesReady()const noexcept;
    void prepareZones(bool initial=false);
    void finishDesk(zones::Action);
    void updateZones();
    void saveZones(const zones::Book&);
    void profile(unsigned index);
    Screens screens_;
    Settings saved_;
    std::filesystem::path file_;
    Source source_=Source::Missing;
    bool trial_{},measuring_{},changing_{},closing_{},trayAdded_{};
    Resident resident_;
    unsigned retries_=0, shellRetries_=0;
    unsigned ignoredDevices_=0,topologyStops_=0;
    Reason lastPause_=Reason::Idle;
    bool userStartup_=false,sessionNotifications_=false;
    const bool elevated_=administrator();
    bool promptAtLogin_=false,loginPending_=false;
    HANDLE replacement_{};
    bool requestAdmin();
    void closeCandidate() noexcept;
    void adminOption();
    HWINEVENTHOOK focusObserver_{};
    static thread_local HWND eventOwner_;
    static void CALLBACK foreground(HWINEVENTHOOK,DWORD,HWND,LONG,LONG,DWORD,DWORD) noexcept;
    void watchFocus(bool needed) noexcept;
    void settle(UINT delay=1000,bool restart=true);
    void reconnect();
    void autorun();
    void startupOption(bool toggleAuto);
    void inspectState() noexcept;
    HWND owner_{};
    NOTIFYICONDATAW tray_{};
    UINT taskbarRestart_{};
    Shortcuts liveKeys_{};
    static LRESULT CALLBACK dispatch(HWND,UINT,WPARAM,LPARAM) noexcept;
    LRESULT handle(UINT,WPARAM,LPARAM);
    void shut() noexcept;
    void fail() noexcept;
    void refresh();
    void menu();
    void edit();
    void stop(Reason r);
    void stateChanged();
    bool applyDesk(const zones::DeskState&);
    bool activate(const Settings&,bool trial,unsigned permit);
    void diagnostics();
    void topology();
    void balloon(const std::wstring&);
    void alert(const std::wstring&);
public:
    explicit App(std::filesystem::path);
    ~App();
    int run(bool calibrate,bool measure,std::string entry,bool promptAtLogin=false);
};
int report(const std::wstring& message,int result);
} // namespace smb
