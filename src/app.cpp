#include "app.hpp"
#include <dbt.h>
#include <wtsapi32.h>
#include <algorithm>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace smb {
namespace {
constexpr wchar_t hostClass[]=L"SIMBA.SMBDisplay.Control.V1";
constexpr UINT wmTray=WM_APP+1;
constexpr UINT_PTR checkTimer=45, shellTimer=47, contextTimer=48, deviceTimer=49, handoffTimer=50;
constexpr UINT focusChanged=WM_APP+83;
enum MenuId:unsigned { Calibrate=101,Enable,Pause,Inspect,Exit,StartWindows,ActivateKnown,
                       SwitchZones,AdminOnce,AdminLogin,OpenPhotos,OpenDocks,OpenDesks,FirstProfile=300,FirstDesk=400 };
const wchar_t* settingsState(Source s) {
    switch(s) {
    case Source::Primary:return L"Calibração salva";
    case Source::Backup:return L"Cópia recuperada. Revise e aplique antes de ativar.";
    case Source::Invalid:return L"Arquivo inválido. Revise e aplique a calibração.";
    case Source::Mismatch:return L"Outra disposição de telas. Revise e aplique antes de ativar.";
    default:return L"Primeiro uso. Confira o mapa e aplique a calibração.";
    }
}
}
thread_local HWND App::eventOwner_=nullptr;
void CALLBACK App::foreground(HWINEVENTHOOK,DWORD,HWND,LONG,LONG,DWORD,DWORD) noexcept {
    if(eventOwner_) PostMessageW(eventOwner_,focusChanged,0,0);
}
void App::watchFocus(bool needed) noexcept {
    if(owner_)KillTimer(owner_,contextTimer);
    if(needed && owner_ && safety_.reason()==Reason::Exclusive) {
        // Releasing a temporary clip or leaving full screen need not change focus.
        // A low-rate check runs only for this specific temporary suspension.
        SetTimer(owner_,contextTimer,750,nullptr);
    }
    if(!needed && focusObserver_) {
        UnhookWinEvent(focusObserver_);
        focusObserver_=nullptr;
    } else if(needed && !focusObserver_) {
        focusObserver_=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,nullptr,
            foreground,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    }
}
void App::inspectState() noexcept {
    if(!owner_ || closing_) return;
    // State of this process only. Never expose a pointer or a desktop coordinate.
    auto bit=[&](const wchar_t* name,bool set) {
        if(set) SetPropW(owner_,name,reinterpret_cast<HANDLE>(UINT_PTR(1)));
        else RemovePropW(owner_,name);
    };
    SetPropW(owner_,L"SMBDisplay.Reason",reinterpret_cast<HANDLE>(UINT_PTR(safety_.reason())+1));
    bit(L"SMBDisplay.Admin",elevated_);
    bit(L"SMBDisplay.Hold",resident_.paused || safety_.userHold());
    bit(L"SMBDisplay.Active",safety_.active() && input_.installed());
    bit(L"SMBDisplay.DeskKey",safety_.editorKey());
    bit(L"SMBDisplay.Editing",studio_ && !trial_);
    bit(L"SMBDisplay.Hotkeys",safety_.ready() && safety_.editorKey());
}
void App::startupOption(bool toggleAuto) {
    auto link=userStartup();
    auto previous=link.read();
    if(previous.mode==StartupMode::Foreign) {
        alert(L"O atalho pertence a outra cópia. Nenhuma alteração foi feita.");return;
    }
    Registration next;
    if(!toggleAuto) {
        if(previous.mode==StartupMode::Off) next.mode=StartupMode::Tray;
    } else if(previous.mode==StartupMode::Automatic) next.mode=StartupMode::Tray;
    else if(previous.mode==StartupMode::Tray && source_==Source::Primary &&
            issue(saved_,discover())==Issue::Ok && safety_.ready() && safety_.editorKey()) {
        const auto prompt=L"Ao entrar no Windows, ativar o cursor somente nesta mesa?\n\n"
                          L"Para suspender, use "+chordName(liveKeys_.stop)+L".";
        if(MessageBoxW(owner_,prompt.c_str(),L"SMB Display",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)
            return;
        next={StartupMode::Automatic,saved_.signature};
    } else {alert(L"Salve a calibração da mesa e confira os atalhos antes de habilitar.");return;}
    if(!link.write(next)) {alert(L"O atalho não pôde ser atualizado. Verifique a pasta Inicializar.");return;}
    // The menu only changes future launches. It cannot arm this session.
    if(next.mode!=StartupMode::Automatic) {resident_.expected.clear();watchFocus(false);}
    balloon(next.mode==StartupMode::Off?L"Início com o Windows desativado.":
            next.mode==StartupMode::Tray?L"Abrirá na bandeja com o cursor suspenso.":
            L"Na próxima entrada, ativará o cursor somente nesta mesa.");
}
void App::settle(UINT delay,bool restart) {
    if(closing_ || measuring_) return;
    if(restart) retries_=0;
    if(safety_.active()){lastPause_=Reason::Topology;++topologyStops_;}
    KillTimer(owner_,deviceTimer);
    changing_=true;resumeAfterEdit_=false;
    snap_.stop();watchFocus(false);
    safety_.stop(Reason::Topology,false);
    input_.end();
    if(trial_) {trial_=false;resident_.paused=true;}
    if(!SetTimer(owner_,checkTimer,delay,nullptr)) {changing_=false;fail();return;}
    refresh();
}
void App::reconnect() {
    KillTimer(owner_,checkTimer);
    if(closing_ || measuring_) return;
    if(safety_.userHold()) resident_.paused=true;
    try {topology();}
    catch(...) {
        changing_=false;screens_.clear();stop(Reason::Topology);
        if(++retries_<=5) settle(1800,false);
        else studio_.reset();
    }
}
namespace {
bool localDesktop() {
    if(GetSystemMetrics(SM_REMOTESESSION)) return false;
    DWORD id=0;
    if(!ProcessIdToSessionId(GetCurrentProcessId(),&id) || id!=WTSGetActiveConsoleSessionId()) return false;
    auto desk=OpenInputDesktop(0,FALSE,DESKTOP_READOBJECTS);
    if(!desk) return false;
    wchar_t name[128]{},current[128]{};DWORD bytes{};
    bool ok=GetUserObjectInformationW(desk,UOI_NAME,name,sizeof(name),&bytes) &&
            GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()),UOI_NAME,current,sizeof(current),&bytes) &&
            !_wcsicmp(name,L"Default") && !_wcsicmp(current,name);
    CloseDesktop(desk);return ok;
}
}
// Hand over to a single copy of this executable via the normal UAC prompt.
// The elevated copy has no command channel from the ordinary instance.
namespace {
bool sameAccount(HANDLE proc) noexcept {
    HANDLE peer{};
    if(!OpenProcessToken(proc,TOKEN_QUERY,&peer))return false;
    alignas(TOKEN_USER) BYTE other[TOKEN_USER_MAX_SIZE]{},ours[TOKEN_USER_MAX_SIZE]{};
    DWORD n{};
    const bool ok=GetTokenInformation(peer,TokenUser,other,sizeof(other),&n) &&
        GetTokenInformation(GetCurrentProcessToken(),TokenUser,ours,sizeof(ours),&n) &&
        EqualSid(reinterpret_cast<TOKEN_USER*>(other)->User.Sid,reinterpret_cast<TOKEN_USER*>(ours)->User.Sid);
    CloseHandle(peer);return ok;
}
}
Handoff receiveHandoff(DWORD parent) {
    if(!administrator() || !parent || parent==GetCurrentProcessId())return Handoff::Refused;
    HWND owner=FindWindowW(hostClass,L"SMB Display");
    DWORD pid{},session{},ours{};
    if(!owner || !GetWindowThreadProcessId(owner,&pid) || pid!=parent ||
       !ProcessIdToSessionId(parent,&session) || !ProcessIdToSessionId(GetCurrentProcessId(),&ours) ||
       session!=ours)return Handoff::Refused;
    const auto binary=executablePath();
    HANDLE peer=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,parent);
    if(!peer)return Handoff::Refused;
    wchar_t path[2048]{};DWORD size=DWORD(std::size(path));
    Handoff result=Handoff::Refused;
    if(QueryFullProcessImageNameW(peer,0,path,&size) && !_wcsicmp(path,binary.c_str()) && sameAccount(peer)) {
        // The Shell may schedule us before returning the child handle to the parent.
        for(int i=0;i<100 && WaitForSingleObject(peer,20)==WAIT_TIMEOUT;++i) {
            if(reinterpret_cast<UINT_PTR>(GetPropW(owner,L"SMBDisplay.Candidate"))!=GetCurrentProcessId())continue;
            DWORD_PTR response{};
            if(SendMessageTimeoutW(owner,wmHandoff,GetCurrentProcessId(),0,
                 SMTO_BLOCK|SMTO_ABORTIFHUNG,2500,&response) &&
               (response==UINT_PTR(Handoff::ResumeKnown) || response==UINT_PTR(Handoff::Paused)) &&
               WaitForSingleObject(peer,7000)==WAIT_OBJECT_0)result=Handoff(response);
            break;
        }
    }
    CloseHandle(peer);
    return result;
}
void App::closeCandidate() noexcept {
    if(owner_){KillTimer(owner_,handoffTimer);RemovePropW(owner_,L"SMBDisplay.Candidate");}
    if(replacement_){CloseHandle(replacement_);replacement_=nullptr;}
}
bool App::requestAdmin() {
    if(elevated_ || replacement_ || measuring_ || changing_ || closing_ || trial_ || studio_ ||
       !localDesktop())return false;
    const auto file=executablePath(),dir=file.parent_path();
    const auto args=L"--substituir="+std::to_wstring(GetCurrentProcessId());
    SHELLEXECUTEINFOW cmd{};cmd.cbSize=sizeof(cmd);cmd.hwnd=owner_;cmd.lpVerb=L"runas";
    cmd.lpFile=file.c_str();cmd.lpDirectory=dir.c_str();cmd.lpParameters=args.c_str();
    cmd.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_NOASYNC|SEE_MASK_FLAG_NO_UI;
    cmd.nShow=SW_SHOWNORMAL;
    if(!ShellExecuteExW(&cmd) || !cmd.hProcess) {
        balloon(L"Acesso de administrador não concedido. O SMB Display continua no modo comum.");
        if(!safety_.active() && safety_.reason()==Reason::Desktop && resident_.available() &&
           !safety_.userHold())settle(250);
        return false;
    }
    replacement_=cmd.hProcess;
    auto pid=GetProcessId(replacement_);
    if(!pid || !SetPropW(owner_,L"SMBDisplay.Candidate",reinterpret_cast<HANDLE>(UINT_PTR(pid))) ||
       !SetTimer(owner_,handoffTimer,5000,nullptr)) {
        closeCandidate();balloon(L"Não foi possível reabrir. A sessão atual foi mantida.");return false;
    }
    return true;
}
void App::adminOption() {
    auto link=userStartup();auto entry=link.read();
    if(entry.mode!=StartupMode::Automatic)return;
    entry.promptForAdmin=!entry.promptForAdmin;
    if(!link.write(entry)) {alert(L"Não foi possível atualizar o atalho de início.");return;}
    balloon(entry.promptForAdmin?
        L"No próximo login o Windows pedirá permissão para usar terminais de administrador.":
        L"No próximo login o aplicativo abrirá no modo comum.");
}
void App::autorun() {
    if(!userStartup_ || !resident_.available() || trial_ || studio_ || changing_ || closing_ || replacement_ ||
       !trayAdded_ || measuring_ || safety_.active() || safety_.userHold()) return;
    if(source_==Source::Mismatch || source_==Source::Missing || source_==Source::Backup ||
       source_==Source::Invalid || screens_.size()<2) {
        if(source_==Source::Mismatch && ++retries_<=3) settle(2300,false);
        else if(source_!=Source::Mismatch) stop(Reason::Conflict);
        return;
    }
    if(!knownExtras(saved_,screens_)) {
        stop(Reason::Topology);
        balloon(L"Tela nova. Abra Editar mesa e escolha a passagem em Telas extras.");return;
    }
    Registration link=userStartup().read();
    if(!resident_.allowed(link,{saved_,source_},screens_)) {
        resident_.paused=true;stop(Reason::Conflict);return;
    }
    if(!sessionNotifications_)
        sessionNotifications_=WTSRegisterSessionNotification(owner_,NOTIFY_FOR_THIS_SESSION)!=FALSE;
    if(!sessionNotifications_ || !localDesktop()) {
        stop(Reason::Desktop);
        if(++retries_<=5) settle(2000,false);
        return;
    }
    if(!safety_.ready() || !safety_.editorKey()) {
        stop(Reason::Unavailable);
        if(++retries_<=3) settle(1800,false);
        return;
    }
    // Ask only once, after verifying this user's existing sign-in link and
    // physical desk. Defer mouse input until the consent dialog has closed.
    if(std::exchange(promptAtLogin_,false) && link.promptForAdmin && !elevated_) {
        if(requestAdmin()){loginPending_=true;return;}
        if(changing_ || safety_.userHold() || !resident_.available() || studio_ || !localDesktop())return;
    }
    const auto permit=safety_.ticket();
    if(!safety_.prepareResident(permit)) {
        if(!safety_.userHold()) stop(Reason::Unavailable);
        return;
    }
    if(!input_.begin(saved_,screens_,permit,false)) {
        if(safety_.reason()==Reason::Topology && !safety_.userHold() && ++retries_<=3)
            settle(1500,false);
        else stateChanged();
        return;
    }
    watchFocus(false);refresh();
}
App::App(std::filesystem::path file):file_(std::move(file)) {}
App::~App(){shut();}
void App::shut() noexcept {
    if(closing_) return;
    closing_=true;photoKeys_.release();picker_.close();
    closeCandidate();
    watchFocus(false);snap_.close();studio_.reset();eventOwner_=nullptr;
    safety_.stop(Reason::Idle,false);
    input_.end();safety_.close();
    if(trayAdded_) Shell_NotifyIconW(NIM_DELETE,&tray_);
    if(owner_) {
        if(sessionNotifications_) WTSUnRegisterSessionNotification(owner_);
        KillTimer(owner_,checkTimer);KillTimer(owner_,shellTimer);KillTimer(owner_,deviceTimer);
        RemovePropW(owner_,L"SMBDisplay.Active");
        RemovePropW(owner_,L"SMBDisplay.Reason");
        RemovePropW(owner_,L"SMBDisplay.Admin");
        RemovePropW(owner_,L"SMBDisplay.Hold");
        RemovePropW(owner_,L"SMBDisplay.Hotkeys");
        RemovePropW(owner_,L"SMBDisplay.DeskKey");
        RemovePropW(owner_,L"SMBDisplay.Editing");
        if(IsWindow(owner_)) DestroyWindow(owner_);
    }
    owner_=nullptr;
}
void App::fail() noexcept {
    photoKeys_.release();picker_.close();
    resident_.paused=true;watchFocus(false);snap_.stop();studio_.reset();
    safety_.stop(Reason::Fault,false);
    input_.end();inspectState();trial_=false;resumeAfterEdit_=false;
    if(!closing_ && owner_) {
        wcscpy_s(tray_.szTip,L"SMB Display | Falha. Suspenso.");
        Shell_NotifyIconW(NIM_MODIFY,&tray_);
    }
}
void App::syncPhotos() {
    if(!safety_.active() || !input_.installed() || measuring_ || changing_ || closing_ ||
       !trayAdded_ || studio_ || trial_ || !owner_) {
        photoKeys_.release();picker_.close();
        if(owner_)RemovePropW(owner_,L"SMBDisplay.Photos");
        return;
    }
    const auto& keys=saved_.prefs.capture;
    photoKeys_.bind(owner_,keys);
    auto missing=photoKeys_.missing();
    if(missing && missing!=photoMissing_) {
        std::wstring busy=L"Atalho em uso. ";
        for(unsigned i=0;i<photo::keyCount;++i)if(missing&(1u<<i))
            busy+=(i==0?L"Print Screen":i==1?L"Shift + Print Screen":photoLabel(keys.macro,i==3))+std::wstring(L"  ");
        balloon(busy+L"Confira Capturas.");
    }
    photoMissing_=missing;
    if(photoKeys_.active())SetPropW(owner_,L"SMBDisplay.Photos",reinterpret_cast<HANDLE>(UINT_PTR(photoKeys_.active())));
    else RemovePropW(owner_,L"SMBDisplay.Photos");
}
void App::capture(photo::Mode mode) {
    if(!safety_.active() || !input_.installed() || changing_ || closing_ || studio_ || trial_ ||
       measuring_ || !trayAdded_ || !localDesktop())return;
    if(picker_.visible()){picker_.close();return;}
    try {
        if(!sameWorkspace(screens_,discover())) {settle();return;}
        if(picker_.open(owner_,screens_,mode,safety_))return;
    }catch(...) {picker_.close();}
    balloon(L"Não foi possível abrir o recorte. A área de transferência foi preservada.");
}
void App::refresh() {
    updateZones();
    syncPhotos();
    inspectState();
    auto state=safety_.reason();
    auto iconId=safety_.active()?102:103;
    tray_.hIcon=static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(iconId),
        IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED));
    if(!tray_.hIcon) {fail();return;}
    std::wstring text=L"SMB Display   |   ";
    text+=trial_ && safety_.active()?L"Teste de 15 segundos":label(state);
    tray_.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP|NIF_SHOWTIP;
    wcsncpy_s(tray_.szTip,text.c_str(),_TRUNCATE);
    if(!trayAdded_) {
        trayAdded_=Shell_NotifyIconW(NIM_ADD,&tray_)!=0;
        if(!trayAdded_) {
            safety_.stop(Reason::Fault,false);input_.end();inspectState();
            if(userStartup_ && shellRetries_++<12) SetTimer(owner_,shellTimer,2000,nullptr);
            return;
        }
        shellRetries_=0;KillTimer(owner_,shellTimer);
        tray_.uVersion=NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION,&tray_);
    } else if(!Shell_NotifyIconW(NIM_MODIFY,&tray_)) {
        safety_.stop(Reason::Fault,false);input_.end();snap_.stop();syncPhotos();trayAdded_=false;inspectState();
        if(userStartup_ && shellRetries_++<12) SetTimer(owner_,shellTimer,2000,nullptr);
    }
}
void App::balloon(const std::wstring& message) {
    if(!trayAdded_ || measuring_) return;
    auto n=tray_;n.uFlags=NIF_INFO; n.dwInfoFlags=NIIF_INFO|NIIF_NOSOUND;
    wcscpy_s(n.szInfoTitle,L"SMB Display");wcsncpy_s(n.szInfo,message.c_str(),_TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY,&n);
}
void App::alert(const std::wstring& message) {
    if(!measuring_) MessageBoxW(studio_ && !trial_?studio_->panel():owner_,
        message.c_str(),L"SMB Display",MB_OK|MB_ICONINFORMATION|MB_SETFOREGROUND|MB_TOPMOST);
}
void App::stateChanged() {
    if(!safety_.active()) {
        photoKeys_.release();picker_.close();
        if(safety_.reason()!=Reason::Editing && safety_.reason()!=Reason::Topology)lastPause_=safety_.reason();
        snap_.stop();input_.end();
        if(safety_.userHold() || safety_.reason()!=Reason::Editing)resumeAfterEdit_=false;
        if(studio_) {
            editorTicket_=safety_.ticket();
            studio_->notice(safety_.responsive(),liveKeys_,resumeAfterEdit_);
            if(trial_ && !changing_) studio_->show(true);
        }
        if(safety_.userHold() || safety_.reason()==Reason::Emergency) resident_.paused=true;
        bool waiting=safety_.reason()==Reason::Exclusive || safety_.reason()==Reason::Excluded;
        if(safety_.reason()==Reason::Fault || safety_.reason()==Reason::Conflict ||
           safety_.reason()==Reason::Position) resident_.paused=true;
        watchFocus(resident_.available() && waiting && !studio_ && !trial_);
        if(!studio_ && safety_.reason()==Reason::Emergency)
            balloon(L"Cursor e encaixe pausados. Para retomar, escolha Ativar cursor e zonas na bandeja.");
        trial_=false;
    }
    refresh();
}
void App::stop(Reason r) {
    if(r==Reason::Idle || r==Reason::Emergency || r==Reason::Fault)
        resident_.paused=true;
    safety_.stop(r,false);stateChanged();
}
void App::edit() {
    if(measuring_ || closing_)return;
    if(studio_) {
        if(trial_)stop(Reason::Editing);
        studio_->focus();return;
    }
    if(changing_) {
        balloon(L"Os monitores estão mudando. Aguarde um instante e tente novamente.");return;
    }
    auto displays=discover();
    if(displays.size()<2) {stop(Reason::Topology);alert(L"Conecte duas telas no modo Estender para editar a mesa.");return;}
    if(!sameWorkspace(displays,screens_)){settle();return;}
    resumeAfterEdit_=safety_.active() && !safety_.userHold() && input_.installed();
    stop(Reason::Editing);
    const bool available=zonesReady();
    auto initial=available?snap_.settings():zones::examples(zones::workspace(saved_,screens_));
    auto draft=saved_;
    const bool added=suggestDocks(draft,screens_);
    // Keep the legacy file unchanged until the first dock is confirmed.
    if(added && saved_.docks.empty())draft.prefs.pauseFullScreen=false;
    studio_=std::make_shared<zones::Studio>(owner_,std::move(draft),screens_,std::move(initial),previousDesk_);
    editorTicket_=safety_.ticket();
    studio_->notice(safety_.responsive(),liveKeys_,resumeAfterEdit_);
    studio_->open();inspectState();
    studio_->startPage(added?zones::Action::TabDocks:zones::Action::TabZone,photoMissing_);
    if(!safety_.ready() || !safety_.editorKey())
        studio_->error(L"Atalho ocupado. Escolha outra combinação em Opções e aplique.");
    else if(source_!=Source::Primary && source_!=Source::Missing)
        studio_->error(settingsState(source_));
    else if(added)studio_->error(L"Tela nova. Confira a saída sugerida ou escolha outra borda.");
}
bool App::applyDesk(const zones::DeskState& next) {
    const auto& proposed=next.setup;
    if(changing_ || !sameWorkspace(screens_,discover()) || issue(proposed,screens_)!=Issue::Ok ||
       !knownExtras(proposed,screens_)) {
        studio_->error(L"Confira a posição e a conexão das telas antes de aplicar.");return false;
    }
    auto oldKeys=liveKeys_,keys=proposed.prefs.keys;
    bool rebind=oldKeys!=keys || !safety_.ready() || !safety_.editorKey();
    if(rebind) {
        if(!safety_.start(owner_,keys) || !safety_.editorKey()) {
            safety_.start(owner_,oldKeys);
            resumeAfterEdit_=false;resident_.paused=true;
            editorTicket_=safety_.ticket();
            studio_->notice(safety_.responsive(),liveKeys_,false);
            studio_->error(L"Atalho ocupado. Escolha outra combinação em Opções.");return false;
        }
        liveKeys_=keys;
    }
    auto error=[&](const wchar_t* text) {
        if(rebind){liveKeys_=oldKeys;safety_.start(owner_,oldKeys);}
        resumeAfterEdit_=false;resident_.paused=true;
        editorTicket_=safety_.ticket();
        studio_->notice(safety_.responsive(),liveKeys_,false);
        studio_->error(text);
    };
    const bool changed=zonesReady() && (saved_!=proposed || snap_.settings()!=next.book);
    std::optional<zones::DeskState> previous;
    if(changed)previous.emplace(saved_,snap_.settings());
    try {
        zones::saveDesk(file_,proposed,screens_,next.book);
    } catch(...) {
        error(L"Não foi possível salvar a mesa. O rascunho continua aberto.");return false;
    }
    // Preserve the last successful version across failed writes and no-op saves.
    if(previous) {
        suggestDocks(previous->setup,screens_);
        if(issue(previous->setup,screens_)==Issue::Ok && knownExtras(previous->setup,screens_))
            previousDesk_=std::move(previous);
        else previousDesk_.reset();
    }
    saved_=proposed;source_=Source::Primary;
    previousSignature_=saved_.signature;
    profileFile_=zones::bookFile(file_,saved_.signature);
    snap_.configure(owner_,saved_,screens_,next.book,profileFile_);
    reflowPending_=changed && next.book.profile().reflow;
    if(rebind){resumeAfterEdit_=false;resident_.paused=true;}
    return true;
}
void App::finishDesk(zones::Action a) {
    auto current=studio_;
    if(!current || trial_)return;
    const bool activateNow=a==zones::Action::ApplyAndStart;
    const bool saving=a==zones::Action::Apply || activateNow;
    const auto ticket=editorTicket_;
    if((activateNow || a==zones::Action::Trial) && ticket!=safety_.ticket()) {
        stateChanged();return;
    }
    if(a==zones::Action::Trial) {
        const auto proposal=current->calibration();
        if(!activate(proposal,true,ticket) && current==studio_)current->notice(safety_.responsive(),liveKeys_,resumeAfterEdit_);
        return;
    }
    if(saving && !applyDesk(current->draft()))return;
    if(current!=studio_)return;
    studio_.reset();current.reset();inspectState();
    const bool resume=resumeAfterEdit_ && !safety_.userHold() && !changing_ &&
                      safety_.reason()==Reason::Editing && safety_.ready() && safety_.editorKey();
    resumeAfterEdit_=false;
    if(activateNow && ticket==safety_.ticket()) {
        activate(saved_,false,ticket);
    } else if(resume && userStartup_ && resident_.available()) {
        autorun();
    } else if(resume && safety_.responsive() && localDesktop() && !resident_.locked && !resident_.sleeping &&
              !resident_.disconnected && source_==Source::Primary && matches(saved_,discover())) {
        const auto permit=safety_.ticket();
        if(safety_.prepareResident(permit) && input_.begin(saved_,screens_,permit,false))refresh();
        else stateChanged();
    } else if(safety_.reason()==Reason::Editing)stop(Reason::Idle);
    else stateChanged();
    if(saving) {
        if(!safety_.active())balloon(L"Mesa salva. Para voltar a usar, escolha Ativar cursor e zonas na bandeja.");
        else if(!snap_.settings().profile().enabled)balloon(L"Mesa salva. Cursor ativo, encaixe desligado neste perfil.");
        else if(snap_.running()) {
            auto key=snap_.settings().profile().modifier;
            auto message=key==zones::Modifier::None?std::wstring(L"Arraste uma janela pela barra de título."):
                std::wstring(L"Segure ")+std::wstring(zones::modifierText(key))+L" e arraste uma janela.";
            balloon(L"Mesa salva. "+message);
        }
    }
}
bool App::activate(const Settings& s,bool trial,unsigned permit) {
    if(measuring_ || changing_ || !trayAdded_ || (!trial && studio_)) return false;
    if(!safety_.ready() || !safety_.editorKey()) {
        alert(L"Os dois atalhos precisam estar livres. Abra Opções para alterá-los.");return false;
    }
    if(s.prefs.keys!=liveKeys_) {
        alert(L"Aplique os novos atalhos antes do teste.");return false;
    }
    if(!trial && source_!=Source::Primary) {alert(settingsState(source_));return false;}
    if(!knownExtras(s,screens_)) {
        balloon(L"Escolha em Telas extras por onde passar o mouse. Salve para ativar.");
        if(!trial)edit();
        return false;
    }
    if(permit!=safety_.ticket() || resident_.locked || resident_.disconnected || resident_.sleeping ||
       !localDesktop() || !matches(s,discover()))return false;
    if(!safety_.prepareUser(permit,trial)) {
        if(permit==safety_.ticket())alert(L"Não foi possível verificar a pausa de emergência. O cursor continua com o Windows.");
        return false;
    }
    if(trial && studio_) studio_->show(false);
    trial_=trial;
    if(!input_.begin(s,screens_,permit,trial)) {
        if(trial_ && studio_) studio_->show(true);
        trial_=false;stateChanged();
        if(!safety_.userHold())balloon(L"Cursor pausado. Verifique telas, jogos em tela cheia e aplicativos em pausa.");
        return false;
    }
    refresh();
    if(safety_.active() && !trial && !safety_.userHold()) {
        resident_.paused=false;
        const auto link=userStartup().read();
        if(link.mode==StartupMode::Automatic && link.signature==s.signature) {
            userStartup_=true;resident_.expected=link.signature;resident_.paused=false;
        }
    }
    return safety_.active();
}
void App::topology() {
    screens_=discover();
    if(studio_ && !sameWorkspace(studio_->screens(),screens_))studio_.reset();
    if(previousDesk_ && (!knownExtras(previousDesk_->setup,screens_) ||
                         issue(previousDesk_->setup,screens_)!=Issue::Ok))previousDesk_.reset();
    if(!zones::recoverDesk(file_))throw std::runtime_error("Pending desk recovery");
    auto loaded=load(file_,screens_);
    saved_=std::move(loaded.value);source_=loaded.source;
    auto newKeys=saved_.prefs.keys;
    if(newKeys!=liveKeys_ || !safety_.ready() || !safety_.editorKey()) {
        liveKeys_=newKeys;safety_.start(owner_,liveKeys_,measuring_);
    }
    changing_=false;
    prepareZones();
    stop(Reason::Topology);
    if(studio_) studio_->show(true);
    else autorun();
}
bool App::zonesReady() const noexcept {
    return !measuring_ && !profileFile_.empty() && !snap_.settings().layouts.empty() &&
           source_==Source::Primary && saved_.signature==previousSignature_;
}
void App::prepareZones(bool initial) {
    snap_.stop();
    if(measuring_ || source_!=Source::Primary || issue(saved_,screens_)!=Issue::Ok) {
        profileFile_.clear();return;
    }
    auto desk=zones::workspace(saved_,screens_);
    auto path=zones::bookFile(file_,saved_.signature);
    auto current=zones::readBook(path,desk);
    if(initial || previousSignature_!=saved_.signature) {
        previousDesk_.reset();
        if(!current.book.resume)current.book.active=0;
    } else if(!current.book.resume && !snap_.settings().layouts.empty() &&
              snap_.settings().active<current.book.layouts.size())current.book.active=snap_.settings().active;
    if(current.source==Source::Missing) {
        try {zones::saveBook(path,current.book);}
        catch(...) {PostMessageW(owner_,zones::noticeMsg,unsigned(zones::Feedback::CannotSave),0);}
    }
    if(current.source==Source::Invalid || current.source==Source::Backup) {
        current.book.profile().enabled=false;
        PostMessageW(owner_,zones::noticeMsg,unsigned(zones::Feedback::Invalid),0);
    }
    snap_.configure(owner_,saved_,screens_,current.book,path);
    profileFile_=std::move(path);previousSignature_=saved_.signature;
    if(zones::problems(current.book.profile(),desk))
        PostMessageW(owner_,zones::noticeMsg,unsigned(zones::Feedback::Conflicts),0);
}
void App::updateZones() {
    const bool permitted=zonesReady() && safety_.active() && input_.installed() &&
        !changing_ && !closing_ && !trial_ && !studio_ && trayAdded_;
    snap_.enable(permitted);
    if(reflowPending_ && snap_.running()){reflowPending_=false;snap_.reflow();}
}
void App::saveZones(const zones::Book& next) {
    if(!zonesReady() || changing_ || !sameWorkspace(screens_,discover()))throw std::runtime_error("Desk changed");
    auto previous=snap_.settings();
    zones::saveBook(profileFile_,next);
    if(next!=previous)previousDesk_=zones::DeskState{saved_,std::move(previous)};
    snap_.configure(owner_,saved_,screens_,next,profileFile_);
    reflowPending_=next.profile().reflow;
    updateZones();
}
void App::profile(unsigned index) {
    if(!zonesReady() || changing_ || studio_ || index>=snap_.settings().layouts.size())return;
    auto next=snap_.settings();next.active=index;
    try {saveZones(next);balloon(L"Perfil selecionado. "+next.profile().name);}
    catch(...){balloon(zones::feedback(zones::Feedback::CannotSave));}
}
void App::diagnostics() {
    const auto prior=safety_.reason();
    auto st=input_.stats();
    std::wostringstream o;
    o<<L"SMB Display 0.5.0   |   Estado atual   "<<label(prior)<<L"\n"<<settingsState(source_)
     <<L"\n\n"<<describe(screens_)<<L"Suspensão   "<<chordName(liveKeys_.stop)
     <<(safety_.ready()?safety_.responsive()?L"  (verificada automaticamente)":L"  (verificação pendente)":L"  (indisponível)")
     <<L"\nEditar mesa   "<<chordName(liveKeys_.edit)<<(safety_.editorKey()?L"":L"  (indisponível)")
     <<L"\n\nSessão   "<<st.moves<<L" movimentos, "<<st.crossings<<L" passagens"
     <<L"\nApoio Raw Input   "<<st.rawFallbacks<<L"   |   Limites   "<<st.stops;
    o<<L"\nCom o Terminal em foco   "<<st.terminalCrossings<<L" passagens   |   "<<snap_.terminalSnaps()<<L" encaixes de terminal";
    o<<L"\nAcesso   "<<(elevated_?L"Administrador":L"Comum");
    o<<L"\nTrocas de foco   "<<st.focusChanges<<L"   |   Amostras nas bordas   "<<st.edgeSamples
     <<L"\nMovimentos confinados no arrasto   "<<st.dragClips
     <<L"\nAvisos de dispositivo sem mudança de tela   "<<ignoredDevices_
     <<L"   |   Pausas de vídeo   "<<topologyStops_;
    if(lastPause_!=Reason::Idle)o<<L"\nÚltima pausa   "<<label(lastPause_);
    if(st.moves) o<<std::fixed<<std::setprecision(2)<<L"\nProcessamento local   "<<st.meanUs()
                  <<L" µs em média   |   Pico   "<<st.peakUs()<<L" µs";
    if(zonesReady()) {
        auto& book=snap_.settings();
        o<<L"\n\nMesa   "<<book.deskName<<L"   |   "<<book.others.size()+1<<L" versão(ões)";
        o<<L"\nZonas   "<<book.profile().name<<L"   |   "<<book.profile().items.size()
         <<L" zonas   |   "<<snap_.tracked()<<L" janelas acompanhadas";
    }
    o<<L"\nCapturas   ";
    if(!photoKeys_.active())o<<L"Sem atalhos ativos";
    else for(unsigned i=0;i<photo::keyCount;++i)if(photoKeys_.active()&(1u<<i))
        o<<(i==0?L"Print Screen":i==1?L"Shift + Print Screen":photoLabel(saved_.prefs.capture.macro,i==3))<<L"   ";
    o<<L"\n\nEsta consulta não altera a pausa.";
    alert(o.str());
}
void App::menu() {
    const auto menuTicket=safety_.ticket();
    const auto entry=userStartup().read();
    const bool linked=entry.mode==StartupMode::Automatic || entry.mode==StartupMode::Tray;
    const bool canEdit=entry.mode!=StartupMode::Foreign;
    HMENU popup=CreatePopupMenu();
    if(!popup) return;
    auto add=[&](unsigned id,std::wstring text,bool on=true) {
        AppendMenuW(popup,MF_STRING|(on?MF_ENABLED:MF_GRAYED),id,text.c_str());
    };
    add(0,std::wstring(L"SMB Display   ·   ")+label(safety_.reason()),false);
    AppendMenuW(popup,MF_SEPARATOR,0,nullptr);
    const bool ready=zonesReady() && !studio_ && !trial_ && !changing_;
    add(Calibrate,L"Editar mesa\t"+chordName(liveKeys_.edit),!changing_);
    if(ready) {
        auto& b=snap_.settings();
        if(auto desks=CreatePopupMenu()) {
            auto version=[&](std::wstring text,UINT_PTR id,bool active) {
                for(size_t j=0;(j=text.find(L'&',j))!=text.npos;j+=2)text.insert(j,1,L'&');
                AppendMenuW(desks,MF_STRING|(active?MF_CHECKED:0),id,text.c_str());
            };
            version(b.deskName,OpenDesks,true);
            for(size_t i=0;i<b.others.size();++i)version(b.others[i].name,FirstDesk+i,false);
            AppendMenuW(desks,MF_SEPARATOR,0,nullptr);
            AppendMenuW(desks,MF_STRING,OpenDesks,L"Gerenciar mesas...");
            AppendMenuW(popup,MF_POPUP,reinterpret_cast<UINT_PTR>(desks),L"Mesas");
        }
        auto sub=CreatePopupMenu();
        if(sub) {
            for(size_t i=0;i<b.layouts.size();++i) {
                auto name=b.layouts[i].name;
                for(size_t j=0;(j=name.find(L'&',j))!=std::wstring::npos;j+=2)name.insert(j,1,L'&');
                AppendMenuW(sub,MF_STRING|(i==b.active?MF_CHECKED:0),FirstProfile+i,name.c_str());
            }
            AppendMenuW(popup,MF_POPUP|(studio_?MF_GRAYED:0),reinterpret_cast<UINT_PTR>(sub),L"Perfil de zonas");
        }
        add(OpenDocks,L"Telas extras e passagens...");
        add(OpenPhotos,L"Capturas e mouse...");
        add(SwitchZones,L"Encaixar janelas",!studio_);
        if(b.profile().enabled)CheckMenuItem(popup,SwitchZones,MF_BYCOMMAND|MF_CHECKED);
    }
    if(safety_.active())add(Pause,L"Pausar\t"+chordName(liveKeys_.stop));
    else if(!studio_)add(Enable,L"Ativar cursor e zonas",!changing_ && source_==Source::Primary);
    else if(resumeAfterEdit_)add(Pause,L"Manter em pausa ao fechar");
    add(Inspect,L"Ver diagnóstico");
    if(elevated_)add(0,L"Terminais de administrador habilitados",false);
    else add(AdminOnce,L"Reabrir como administrador",!studio_ && !trial_ && !changing_ && !replacement_);
    AppendMenuW(popup,MF_SEPARATOR,0,nullptr);
    add(StartWindows,canEdit?L"Iniciar com o Windows":L"Início gerenciado por outra cópia",canEdit);
    add(ActivateKnown,L"Ativar o cursor na mesa reconhecida",linked &&
        (entry.mode==StartupMode::Automatic || source_==Source::Primary));
    if(entry.mode==StartupMode::Automatic) {
        add(AdminLogin,L"Pedir acesso de administrador no login");
        if(entry.promptForAdmin)CheckMenuItem(popup,AdminLogin,MF_BYCOMMAND|MF_CHECKED);
    }
    if(linked) CheckMenuItem(popup,StartWindows,MF_BYCOMMAND|MF_CHECKED);
    if(entry.mode==StartupMode::Automatic) CheckMenuItem(popup,ActivateKnown,MF_BYCOMMAND|MF_CHECKED);
    AppendMenuW(popup,MF_SEPARATOR,0,nullptr);add(Exit,L"Sair");
    POINT p{};GetCursorPos(&p);
    SetForegroundWindow(owner_);
    UINT id=TrackPopupMenu(popup,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,
                           p.x,p.y,0,owner_,nullptr);
    DestroyMenu(popup);
    PostMessageW(owner_,WM_NULL,0,0);
    if(id>=FirstProfile && id<FirstProfile+zones::maxProfiles) {profile(id-FirstProfile);return;}
    if(id>=FirstDesk && id<FirstDesk+zones::maxDesks) {
        if(!studio_ && !changing_){edit();if(studio_)studio_->switchVersion(id-FirstDesk);}
        return;
    }
    switch(id) {
    case OpenDesks:case OpenDocks:case OpenPhotos:
        edit();
        if(studio_)studio_->startPage(id==OpenDesks?zones::Action::TabDesks:
                                     id==OpenDocks?zones::Action::TabDocks:zones::Action::TabPhotos,photoMissing_);
        break;
    case SwitchZones:
        if(zonesReady() && !studio_) {
            auto next=snap_.settings();next.profile().enabled=!next.profile().enabled;
            try{saveZones(next);}catch(...){balloon(zones::feedback(zones::Feedback::CannotSave));}
        }
        break;
    case Calibrate:edit();break;
    case Enable:activate(saved_,false,menuTicket);break;
    case AdminOnce:requestAdmin();break;
    case AdminLogin:adminOption();break;
    case Pause:stop(Reason::Idle);break;
    case Inspect:diagnostics();break;
    case StartWindows:startupOption(false);break;
    case ActivateKnown:startupOption(true);break;
    case Exit:PostMessageW(owner_,WM_CLOSE,0,0);break;
    }
}

LRESULT CALLBACK App::dispatch(HWND w,UINT msg,WPARAM wp,LPARAM lp) noexcept {
    auto a=reinterpret_cast<App*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    if(msg==WM_NCCREATE) {
        a=static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        a->owner_=w;
        SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(a));
    }
    if(!a || a->closing_) return DefWindowProcW(w,msg,wp,lp);
    try {return a->handle(msg,wp,lp);}
    catch(...) {a->fail();return 0;}
}
LRESULT App::handle(UINT msg,WPARAM wp,LPARAM lp) {
    if(!measuring_) {
        if(msg==photo::done) {
            if(picker_.visible() && picker_.handle()==reinterpret_cast<HWND>(lp)) {
                picker_.close();
                if(wp==2)balloon(L"Não foi possível copiar a imagem. Tente o recorte novamente.");
            }
            return 0;
        }
        if(msg==WM_HOTKEY)if(auto mode=photoKeys_.action(wp,lp)){capture(*mode);return 0;}
        if(msg==zones::openStudio){edit();return 0;}
        if(msg==zones::wmFinishZones) {
            if(studio_ && reinterpret_cast<HWND>(lp)==studio_->panel() &&
               studio_->consume(zones::Action(wp)))finishDesk(zones::Action(wp));
            return 0;
        }
        if(msg==zones::wmZonesFailed) {studio_.reset();stop(Reason::Fault);return 0;}
        if(msg==zones::noticeMsg) {balloon(zones::feedback(zones::Feedback(wp)));return 0;}
        if(snap_.handle(msg,wp,lp))return 0;
    }
    if(taskbarRestart_ && msg==taskbarRestart_) {
        trayAdded_=false;settle(1500);return 0;
    }
    if(msg==WM_DISPLAYCHANGE || msg==WM_DPICHANGED ||
       (msg==WM_SETTINGCHANGE && (wp==SPI_SETWORKAREA || wp==SPI_SETLOGICALDPIOVERRIDE))) {
        settle();return TRUE;
    }
    if(msg==WM_DEVICECHANGE && (wp==DBT_DEVNODES_CHANGED || wp==DBT_DEVICEARRIVAL ||
                                wp==DBT_DEVICEREMOVECOMPLETE)) {
        // Hub, audio and HID notifications do not imply a display change.
        // A display notification still stops immediately. A second read
        // closes the gap when device enumeration precedes a mode change.
        if(!changing_ && !measuring_) {
            try {
                if(!sameWorkspace(screens_,discover()) || !SetTimer(owner_,deviceTimer,300,nullptr))settle();
            } catch(...) {settle();}
        }
        return TRUE;
    }
    switch(msg) {
    case wmCounters: {
        // Read-only, aggregate counters. No messages containing pointers,
        // titles, input coordinates, window handles or user strings.
        auto stats=input_.stats();
        switch(wp) {
        case 0:return LRESULT(stats.crossings);
        case 1:return LRESULT(stats.terminalCrossings);
        case 2:return LRESULT(snap_.terminalSnaps());
        case 3:return LRESULT(ignoredDevices_);
        case 4:return LRESULT(topologyStops_);
        default:return 0;
        }
    }
    case wmHandoff: {
        if(!replacement_ || !wp || wp!=GetProcessId(replacement_) ||
           WaitForSingleObject(replacement_,0)!=WAIT_TIMEOUT || studio_ || trial_ || changing_ ||
           measuring_ || closing_)return 0;
        const bool resume=userStartup_ && resident_.available() && (safety_.active() || loginPending_) &&
                          !safety_.userHold() && source_==Source::Primary;
        closeCandidate();
        safety_.stop(Reason::Idle,false);
        PostQuitMessage(0);
        return LRESULT(resume && !safety_.userHold()?Handoff::ResumeKnown:Handoff::Paused);
    }
    case WM_TIMER:
        if(wp==handoffTimer && replacement_) {
            closeCandidate();balloon(L"A sessão atual foi mantida. Confira a autorização do Windows.");
            if(std::exchange(loginPending_,false))autorun();
        }
        if(wp==checkTimer) reconnect();
        if(wp==deviceTimer) {
            KillTimer(owner_,deviceTimer);
            if(!changing_ && !measuring_) {
                try {
                    if(!sameWorkspace(screens_,discover()))settle();
                    else ++ignoredDevices_;
                }catch(...){settle();}
            }
        }
        if(wp==contextTimer) {
            if(!resident_.available() || safety_.reason()!=Reason::Exclusive || safety_.userHold() ||
               changing_ || studio_ || closing_) KillTimer(owner_,contextTimer);
            else if(Input::contextAvailable(saved_.prefs.pauseFullScreen)) settle(80);
        }
        if(wp==shellTimer) {
            KillTimer(owner_,shellTimer);
            if(!trayAdded_) {
                refresh();
                if(trayAdded_) settle();
                else if(shellRetries_>12) PostQuitMessage(3);
            }
        }
        if(wp==46 && measuring_) {KillTimer(owner_,46);PostQuitMessage(0);}
        return 0;
    case focusChanged:
        if(resident_.available() && !safety_.active() && !studio_ && focusObserver_) settle(80);
        return 0;
    case WM_WTSSESSION_CHANGE:
        if(wp==WTS_SESSION_LOCK || wp==WTS_SESSION_LOGOFF) {
            resident_.locked=true;stop(Reason::Desktop);
        } else if(wp==WTS_CONSOLE_DISCONNECT || wp==WTS_REMOTE_CONNECT) {
            resident_.disconnected=true;stop(Reason::Desktop);
        } else if(wp==WTS_CONSOLE_CONNECT || wp==WTS_SESSION_UNLOCK || wp==WTS_SESSION_LOGON) {
            if(wp!=WTS_CONSOLE_CONNECT) resident_.locked=false;
            if(wp==WTS_CONSOLE_CONNECT || !GetSystemMetrics(SM_REMOTESESSION)) resident_.disconnected=false;
            settle(1200);
        }
        return 0;
    case WM_POWERBROADCAST:
        if(wp==PBT_APMSUSPEND) {resident_.sleeping=true;stop(Reason::Desktop);}
        if(wp==PBT_APMRESUMEAUTOMATIC || wp==PBT_APMRESUMESUSPEND) {
            resident_.sleeping=false;settle(1500);
        }
        return TRUE;
    case wmTray:
        if(measuring_) return 0;
        if(LOWORD(lp)==WM_CONTEXTMENU) menu();
        else if(LOWORD(lp)==NIN_SELECT || LOWORD(lp)==NIN_KEYSELECT) edit();
        return 0;
    case wmState:stateChanged();return 0;
    case wmCalibrate:if(!measuring_) edit();return 0;
    case WM_QUERYENDSESSION:safety_.stop(Reason::Desktop,false);return TRUE;
    case WM_ENDSESSION:if(!wp) {stop(Reason::Desktop);return 0;}[[fallthrough]];
    case WM_CLOSE:
        safety_.stop(Reason::Idle,false);PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(owner_,msg,wp,lp);
}
int App::run(bool calibrate,bool measure,std::string entry,bool promptAtLogin) {
    measuring_=measure;
    userStartup_=!measure && !calibrate && !entry.empty();
    promptAtLogin_=userStartup_ && promptAtLogin && !elevated_;
    if(userStartup_) resident_.expected=std::move(entry);
    auto exe=GetModuleHandleW(nullptr);
    WNDCLASSW c{};c.hInstance=exe;c.lpfnWndProc=dispatch;c.lpszClassName=hostClass;
    if(!RegisterClassW(&c)) throw std::runtime_error("Host class");
    // A hidden top-level window receives broadcast display messages.
    if(!CreateWindowExW(WS_EX_TOOLWINDOW,hostClass,L"SMB Display",WS_POPUP,0,0,1,1,
                         nullptr,nullptr,exe,this)) throw std::runtime_error("Host");
    taskbarRestart_=RegisterWindowMessageW(L"TaskbarCreated");
    eventOwner_=owner_;
    sessionNotifications_=WTSRegisterSessionNotification(owner_,NOTIFY_FOR_THIS_SESSION)!=FALSE;
    try {screens_=discover();} catch(...) {screens_.clear();}
    if(!zones::recoverDesk(file_))throw std::runtime_error("Pending desk recovery");
    auto loaded=load(file_,screens_);
    saved_=std::move(loaded.value);source_=loaded.source;
    liveKeys_=saved_.prefs.keys;
    safety_.start(owner_,liveKeys_,measure);
    prepareZones(true);
    tray_.cbSize=sizeof(tray_);tray_.hWnd=owner_;tray_.uID=1;tray_.uCallbackMessage=wmTray;
    tray_.hIcon=static_cast<HICON>(LoadImageW(exe,MAKEINTRESOURCEW(101),IMAGE_ICON,
                    GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED));
    if(!tray_.hIcon) throw std::runtime_error("Tray icon");
    refresh();
    if(trayAdded_ && !measuring_ && !calibrate && !userStartup_)updateZones();
    if(!trayAdded_ && (!userStartup_ || !shellRetries_)) {alert(L"Bandeja do Windows indisponível. Encerrando em segurança.");return 3;}
    if(measure) {
        if(!safety_.ready() || !safety_.editorKey() || !SetTimer(owner_,46,35000,nullptr)) return 4;
    } else if(userStartup_) {
        if(trayAdded_) settle(1200);
    } else if(calibrate && screens_.size()>=2) edit();
    else if(screens_.size()<2) balloon(L"Conecte duas telas em modo estendido. Motor suspenso.");
    else if(!safety_.ready() || !safety_.editorKey()) balloon(L"Atalho indisponível. Abra Editar mesa e depois Opções.");
    MSG msg{};int status{};
    while((status=GetMessageW(&msg,nullptr,0,0))>0) {
        TranslateMessage(&msg);DispatchMessageW(&msg);
    }
    bool ok=status==0 && (!measure || (!input_.installed() && !safety_.active() && !safety_.verified()));
    shut();return ok?0:5;
}
} // namespace smb
