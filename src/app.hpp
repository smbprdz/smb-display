#pragma once
#include "input.hpp"
#include "startup.hpp"
#include "ui.hpp"
#include "snap.hpp"
#include "zone_editor.hpp"
#include <shellapi.h>

namespace smb {
class App {
    Safety safety_;
    Input input_{safety_};
    zones::Snap snap_{safety_};
    std::shared_ptr<zones::Studio> studio_;
    std::optional<zones::DeskState> previousDesk_;
    bool resumeAfterEdit_=false;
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
    bool userStartup_=false,sessionNotifications_=false;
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
    bool activate(const Settings&,bool trial);
    void diagnostics();
    void topology();
    void balloon(const std::wstring&);
    void alert(const std::wstring&);
public:
    explicit App(std::filesystem::path);
    ~App();
    int run(bool calibrate,bool measure,std::string entry);
};
int report(const std::wstring& message,int result);
} // namespace smb
