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
constexpr UINT_PTR checkTimer=45, shellTimer=47, contextTimer=48;
constexpr UINT focusChanged=WM_APP+83;
enum MenuId:unsigned { Calibrate=101,Enable,Pause,Inspect,Exit,StartWindows,ActivateKnown,
                       SwitchZones,FirstProfile=300 };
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
        SetTimer(owner_,contextTimer,2500,nullptr);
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
void App::autorun() {
    if(!userStartup_ || !resident_.available() || trial_ || studio_ || changing_ || closing_ ||
       !trayAdded_ || measuring_ || safety_.active() || safety_.userHold()) return;
    if(source_==Source::Mismatch || source_==Source::Missing || source_==Source::Backup ||
       source_==Source::Invalid || screens_.size()<2) {
        if(source_==Source::Mismatch && ++retries_<=3) settle(2300,false);
        else if(source_!=Source::Mismatch) stop(Reason::Conflict);
        return;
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
    closing_=true;
    watchFocus(false);snap_.close();studio_.reset();eventOwner_=nullptr;
    safety_.stop(Reason::Idle,false);
    input_.end();safety_.close();
    if(trayAdded_) Shell_NotifyIconW(NIM_DELETE,&tray_);
    if(owner_) {
        if(sessionNotifications_) WTSUnRegisterSessionNotification(owner_);
        KillTimer(owner_,checkTimer);KillTimer(owner_,shellTimer);
        RemovePropW(owner_,L"SMBDisplay.Active");
        RemovePropW(owner_,L"SMBDisplay.Reason");
        RemovePropW(owner_,L"SMBDisplay.Hold");
        RemovePropW(owner_,L"SMBDisplay.Hotkeys");
        RemovePropW(owner_,L"SMBDisplay.DeskKey");
        RemovePropW(owner_,L"SMBDisplay.Editing");
        if(IsWindow(owner_)) DestroyWindow(owner_);
    }
    owner_=nullptr;
}
void App::fail() noexcept {
    resident_.paused=true;watchFocus(false);snap_.stop();studio_.reset();
    safety_.stop(Reason::Fault,false);
    input_.end();inspectState();trial_=false;resumeAfterEdit_=false;
    if(!closing_ && owner_) {
        wcscpy_s(tray_.szTip,L"SMB Display | Falha. Suspenso.");
        Shell_NotifyIconW(NIM_MODIFY,&tray_);
    }
}
void App::refresh() {
    updateZones();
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
        safety_.stop(Reason::Fault,false);input_.end();trayAdded_=false;inspectState();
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
        snap_.stop();input_.end();
        if(safety_.userHold() || safety_.reason()!=Reason::Editing)resumeAfterEdit_=false;
        if(studio_) {
            studio_->notice(safety_.verified(),liveKeys_,resumeAfterEdit_);
            if(trial_ && !changing_) studio_->show(true);
        }
        if(safety_.userHold() || safety_.reason()==Reason::Emergency) resident_.paused=true;
        bool waiting=safety_.reason()==Reason::Exclusive || safety_.reason()==Reason::Excluded;
        if(safety_.reason()==Reason::Fault || safety_.reason()==Reason::Conflict ||
           safety_.reason()==Reason::Position) resident_.paused=true;
        watchFocus(resident_.available() && waiting && !studio_ && !trial_);
        if(!studio_ && safety_.reason()==Reason::Emergency)
            balloon(safety_.verified()?L"Emergência confirmada. Motor suspenso.":L"Motor suspenso. Mantenha a tecla de emergência pressionada por um instante para confirmar.");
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
    if(fingerprint(displays)!=fingerprint(screens_)){settle();return;}
    resumeAfterEdit_=safety_.active() && !safety_.userHold() && input_.installed();
    stop(Reason::Editing);
    const bool available=zonesReady();
    auto initial=available?snap_.settings():zones::examples(zones::workspace(saved_,screens_));
    studio_=std::make_shared<zones::Studio>(owner_,saved_,screens_,std::move(initial),previousDesk_);
    studio_->notice(safety_.verified(),liveKeys_,resumeAfterEdit_);
    studio_->open();inspectState();
    if(!safety_.ready() || !safety_.editorKey())
        studio_->error(L"Atalho ocupado. Escolha outra combinação em Opções e aplique.");
    else if(source_!=Source::Primary && source_!=Source::Missing)
        studio_->error(settingsState(source_));
}
bool App::applyDesk(const zones::DeskState& next) {
    const auto& proposed=next.setup;
    if(changing_ || !matches(proposed,discover()) || issue(proposed,screens_)!=Issue::Ok) {
        studio_->error(L"Confira a posição e a conexão das telas antes de aplicar.");return false;
    }
    auto oldKeys=liveKeys_,keys=proposed.prefs.keys;
    bool rebind=oldKeys!=keys || !safety_.ready() || !safety_.editorKey();
    if(rebind) {
        if(!safety_.start(owner_,keys) || !safety_.editorKey()) {
            safety_.start(owner_,oldKeys);
            resumeAfterEdit_=false;resident_.paused=true;
            studio_->notice(safety_.verified(),liveKeys_,false);
            studio_->error(L"Atalho ocupado. Escolha outra combinação em Opções.");return false;
        }
        liveKeys_=keys;
    }
    auto error=[&](const wchar_t* text) {
        if(rebind){liveKeys_=oldKeys;safety_.start(owner_,oldKeys);}
        resumeAfterEdit_=false;resident_.paused=true;
        studio_->notice(safety_.verified(),liveKeys_,false);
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
    if(previous)previousDesk_=std::move(previous);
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
    if(a==zones::Action::Trial) {
        const auto proposal=current->calibration();
        if(!activate(proposal,true) && current==studio_)current->notice(safety_.verified(),liveKeys_,resumeAfterEdit_);
        return;
    }
    if(a==zones::Action::Apply && !applyDesk(current->draft()))return;
    if(current!=studio_)return;
    studio_.reset();current.reset();inspectState();
    const bool resume=resumeAfterEdit_ && !safety_.userHold() && !changing_ &&
                      safety_.reason()==Reason::Editing && safety_.ready() && safety_.editorKey();
    resumeAfterEdit_=false;
    if(resume && userStartup_ && resident_.available()) {
        autorun();
    } else if(resume && safety_.verified() && localDesktop() && !resident_.locked && !resident_.sleeping &&
              !resident_.disconnected && source_==Source::Primary && matches(saved_,discover())) {
        const auto permit=safety_.ticket();
        if(safety_.ping(permit) && input_.begin(saved_,screens_,permit,false))refresh();
        else stateChanged();
    } else if(safety_.reason()==Reason::Editing)stop(Reason::Idle);
    else stateChanged();
    if(a==zones::Action::Apply) {
        if(!safety_.active())balloon(L"Mesa salva. Motor suspenso. Use Ativar cursor na bandeja.");
        else if(!snap_.settings().profile().enabled)balloon(L"Mesa salva. Cursor ativo, encaixe desligado neste perfil.");
        else if(snap_.running()) {
            auto key=snap_.settings().profile().modifier;
            auto message=key==zones::Modifier::None?std::wstring(L"Arraste uma janela pela barra de título."):
                std::wstring(L"Segure ")+std::wstring(zones::modifierText(key))+L" e arraste uma janela.";
            balloon(L"Mesa salva. "+message);
        }
    }
}
bool App::activate(const Settings& s,bool trial) {
    if(measuring_ || changing_ || !trayAdded_ || (!trial && studio_)) return false;
    if(!safety_.ready() || !safety_.editorKey()) {
        alert(L"Os dois atalhos precisam estar livres. Abra Opções para alterá-los.");return false;
    }
    if(s.prefs.keys!=liveKeys_) {
        alert(L"Aplique os novos atalhos antes do teste.");return false;
    }
    if(!safety_.verified()) {
        alert(L"Primeiro confirme a emergência.\n\nFeche esta mensagem e pressione "+chordName(liveKeys_.stop)+
            L" por um instante. O motor continuará suspenso. Depois escolha novamente a ação.");
        return false;
    }
    if(!trial && source_!=Source::Primary) {alert(settingsState(source_));return false;}
    auto permit=safety_.ticket();
    if(!trial) {
        auto text=L"Ativar o cursor nesta mesa?\n\nPara suspender imediatamente, pressione "+chordName(liveKeys_.stop)+
                  L".\nPara um teste de 15 segundos, abra Editar mesa.";
        if(MessageBoxW(owner_,text.c_str(),L"SMB Display",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION|MB_TOPMOST)!=IDYES)
            return false;
    }
    if(changing_ || permit!=safety_.ticket() || !matches(s,discover())) return false;
    if(trial && studio_) studio_->show(false);
    trial_=trial;
    if(!input_.begin(s,screens_,permit,trial)) {
        if(trial_ && studio_) studio_->show(true);
        trial_=false;refresh();
        alert(L"Motor suspenso. Verifique telas, confinamento do cursor, aplicativos excluídos e tela cheia.");
        return false;
    }
    refresh();
    if(safety_.active() && !trial && !safety_.userHold()) {
        const auto link=userStartup().read();
        if(link.mode==StartupMode::Automatic && link.signature==s.signature) {
            userStartup_=true;resident_.expected=link.signature;resident_.paused=false;
        }
    }
    return safety_.active();
}
void App::topology() {
    screens_=discover();
    if(studio_ && !matches(studio_->calibration(),screens_)) studio_.reset();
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
    if(!zonesReady() || changing_ || !matches(saved_,discover()))throw std::runtime_error("Desk changed");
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
    stop(Reason::Idle);
    auto st=input_.stats();
    std::wostringstream o;
    o<<L"SMB Display 0.4.0   |   Antes do diagnóstico   "<<label(prior)<<L"\n"<<settingsState(source_)
     <<L"\n\n"<<describe(screens_)<<L"Suspensão   "<<chordName(liveKeys_.stop)
     <<(safety_.ready()?safety_.verified()?L"  (confirmada)":L"  (aguarda tecla)":L"  (indisponível)")
     <<L"\nEditar mesa   "<<chordName(liveKeys_.edit)<<(safety_.editorKey()?L"":L"  (indisponível)")
     <<L"\n\nÚltima sessão   "<<st.moves<<L" movimentos, "<<st.crossings<<L" passagens"
     <<L"\nApoio Raw Input   "<<st.rawFallbacks<<L"   |   Limites   "<<st.stops;
    if(st.moves) o<<std::fixed<<std::setprecision(2)<<L"\nProcessamento local   "<<st.meanUs()
                  <<L" µs em média   |   Pico   "<<st.peakUs()<<L" µs";
    if(zonesReady()) {
        auto& book=snap_.settings();
        o<<L"\n\nZonas   "<<book.profile().name<<L"   |   "<<book.profile().items.size()
         <<L" zonas   |   "<<snap_.tracked()<<L" janelas acompanhadas";
    }
    o<<L"\n\nO diagnóstico mantém o motor suspenso.";
    alert(o.str());
}
void App::menu() {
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
        auto sub=CreatePopupMenu();
        if(sub) {
            for(size_t i=0;i<b.layouts.size();++i) {
                auto name=b.layouts[i].name;
                for(size_t j=0;(j=name.find(L'&',j))!=std::wstring::npos;j+=2)name.insert(j,1,L'&');
                AppendMenuW(sub,MF_STRING|(i==b.active?MF_CHECKED:0),FirstProfile+i,name.c_str());
            }
            AppendMenuW(popup,MF_POPUP|(studio_?MF_GRAYED:0),reinterpret_cast<UINT_PTR>(sub),L"Perfil de zonas");
        }
        add(SwitchZones,L"Encaixar janelas",!studio_);
        if(b.profile().enabled)CheckMenuItem(popup,SwitchZones,MF_BYCOMMAND|MF_CHECKED);
    }
    add(Enable,L"Ativar cursor",!safety_.active() && !studio_ && !changing_);
    add(Pause,L"Suspender\t"+chordName(liveKeys_.stop));
    add(Inspect,L"Diagnóstico");
    AppendMenuW(popup,MF_SEPARATOR,0,nullptr);
    add(StartWindows,canEdit?L"Iniciar com o Windows":L"Início gerenciado por outra cópia",canEdit);
    add(ActivateKnown,L"Ativar o cursor na mesa reconhecida",linked &&
        (entry.mode==StartupMode::Automatic || source_==Source::Primary));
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
    switch(id) {
    case SwitchZones:
        if(zonesReady() && !studio_) {
            auto next=snap_.settings();next.profile().enabled=!next.profile().enabled;
            try{saveZones(next);}catch(...){balloon(zones::feedback(zones::Feedback::CannotSave));}
        }
        break;
    case Calibrate:edit();break;
    case Enable:activate(saved_,false);break;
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
        if(msg==zones::openStudio){edit();return 0;}
        if(msg==zones::wmFinishZones) {
            if(studio_ && reinterpret_cast<HWND>(lp)==studio_->panel())finishDesk(zones::Action(wp));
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
       (msg==WM_DEVICECHANGE && (wp==DBT_DEVNODES_CHANGED || wp==DBT_DEVICEARRIVAL ||
                                wp==DBT_DEVICEREMOVECOMPLETE)) ||
       (msg==WM_SETTINGCHANGE && (wp==SPI_SETWORKAREA || wp==SPI_SETLOGICALDPIOVERRIDE))) {
        settle();return TRUE;
    }
    switch(msg) {
    case WM_TIMER:
        if(wp==checkTimer) reconnect();
        if(wp==contextTimer) {
            if(!resident_.available() || safety_.reason()!=Reason::Exclusive || safety_.userHold() ||
               changing_ || studio_ || closing_) KillTimer(owner_,contextTimer);
            else if(Input::contextAvailable()) settle(350);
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
        if(resident_.available() && !safety_.active() && !studio_ && focusObserver_) settle(500);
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
int App::run(bool calibrate,bool measure,std::string entry) {
    measuring_=measure;
    userStartup_=!measure && !calibrate && !entry.empty();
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
