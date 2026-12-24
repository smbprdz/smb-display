#include "safety.hpp"

namespace smb {
namespace {
constexpr int emergencyId=0x4121,editId=0x4122;
constexpr UINT wmProbe=WM_APP+58,wmTimerArm=WM_APP+59;
bool chord(LPARAM data,Chord key) {
    return unsigned(HIWORD(data))==key.key && (unsigned(LOWORD(data))&~unsigned(MOD_NOREPEAT))==key.mods;
}
}
const wchar_t* label(Reason r) noexcept {
    switch(r) {
    case Reason::Active:return L"Ativo";
    case Reason::Emergency:return L"Suspenso pelo atalho de emergência";
    case Reason::Unavailable:return L"Emergência indisponível";
    case Reason::Topology:return L"Monitores alterados. Confira a calibração";
    case Reason::Exclusive:return L"Cursor restrito ou aplicativo em tela cheia";
    case Reason::Excluded:return L"Aplicativo na lista de pausa";
    case Reason::Desktop:return L"Sessão ou área de trabalho indisponível";
    case Reason::Position:return L"Posição do ponteiro divergente. Controle devolvido ao Windows";
    case Reason::Fault:return L"Falha de entrada. Controle devolvido ao Windows";
    case Reason::Expired:return L"Teste encerrado";
    case Reason::Editing:return L"Editando a mesa";
    case Reason::Conflict:return L"Confira o arquivo de calibração";
    default:return L"Suspenso";
    }
}
void Latch::stop(Reason why) noexcept {
    if(why==Reason::Active) why=Reason::Fault;
    auto old=state_.load();
    while(!state_.compare_exchange_weak(old,((old&~255ULL)+256)|unsigned(why))) {}
}
bool Latch::arm(unsigned ticket) noexcept {
    auto old=state_.load();
    return (old>>8)==ticket && (old&255)!=unsigned(Reason::Active) &&
           state_.compare_exchange_strong(old,(old&~255ULL)|unsigned(Reason::Active));
}
Safety::~Safety(){close();}
void Safety::close() noexcept {
    closing_=true;gate_.stop(Reason::Idle);
    if(thread_.joinable()) {
        if(auto tid=tid_.load()) PostThreadMessageW(tid,WM_QUIT,0,0);
        thread_.join();
    }
    if(ready_) CloseHandle(ready_);
    if(proof_) CloseHandle(proof_);
    if(answered_) CloseHandle(answered_);
    autoTicket_=userTicket_=0;checked_=false;
    ready_=proof_=answered_=nullptr;tid_=0;available_=false;verified_=false;editing_=false;
    until_=0;
}
bool Safety::start(HWND owner,Shortcuts keys,bool proofOnly) {
    close();
    owner_=owner;keys_=keys;proofOnly_=proofOnly;closing_=false;
    if(!validKey(keys.stop)||!validKey(keys.edit)||keys.stop==keys.edit) return false;
    ready_=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    proof_=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    answered_=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if(!ready_||!proof_||!answered_) {close();return false;}
    try {thread_=std::thread([this](){run();});} catch(...) {close();return false;}
    if(WaitForSingleObject(ready_,5000)!=WAIT_OBJECT_0) {close();return false;}
    checked_=ready() && editorKey() && ping(ticket());
    if(!checked_) {close();return false;}
    return true;
}
void Safety::stop(Reason r,bool notify) noexcept {
    gate_.stop(r);until_=0;
    if(notify && owner_) PostMessageW(owner_,wmState,0,0);
}
bool Safety::ping(unsigned ticket) noexcept {
    if(!ready() || !editorKey() || active() || closing_ || gate_.generation()!=ticket) return false;
    ResetEvent(answered_);
    return PostThreadMessageW(tid_,wmProbe,ticket,MAKELPARAM(keys_.stop.mods,keys_.stop.key)) &&
           WaitForSingleObject(answered_,1200)==WAIT_OBJECT_0 &&
           ready() && editorKey() && !active() && gate_.generation()==ticket;
}
bool Safety::prepareResident(unsigned ticket) noexcept {
    autoTicket_=userTicket_=0;
    if(proofOnly_ || !responsive() || userHold_ || !ping(ticket) || userHold_) return false;
    autoTicket_=ticket;
    return true;
}
bool Safety::prepareUser(unsigned ticket,bool trial) noexcept {
    autoTicket_=userTicket_=0;
    if(proofOnly_ || !responsive() || !ping(ticket))return false;
    userTicket_=ticket;userTrial_=trial;
    return true;
}
bool Safety::arm(unsigned ticket,bool trial) noexcept {
    const bool automatic=autoTicket_!=0 && autoTicket_==ticket;
    const bool manual=userTicket_!=0 && userTicket_==ticket && userTrial_==trial;
    autoTicket_=userTicket_=0;
    if(proofOnly_ || !responsive() || gate_.generation()!=ticket) return false;
    if(!manual && (!automatic || trial || userHold_.load()))return false;
    until_=trial?GetTickCount64()+15000:0;
    if(!gate_.arm(ticket)) {until_=0;return false;}
    if(manual && !trial) {
        userHold_=false;
        // An emergency racing the arm must survive the acknowledgement.
        if(gate_.generation()!=ticket) {userHold_=true;return false;}
    }
    if(!PostThreadMessageW(tid_,wmTimerArm,0,0)) {stop(Reason::Fault);return false;}
    return active();
}
bool Safety::proveDelivery() {
    if(!proofOnly_ || !ready() || !editorKey()) return false;
    // Test latch only. This instance is never provided to a mouse worker.
    if(!gate_.arm(ticket())) return false;
    bool ok=PostThreadMessageW(tid_,WM_HOTKEY,emergencyId,MAKELPARAM(keys_.stop.mods,keys_.stop.key)) &&
            WaitForSingleObject(proof_,2000)==WAIT_OBJECT_0 && !active() &&
            reason()==Reason::Emergency && !verified();
    if(!ok) stop(Reason::Fault,false);
    return ok;
}
bool Safety::proveTimeout() {
    if(!proofOnly_ || !ready() || !editorKey() || active()) return false;
    ResetEvent(proof_);
    until_=GetTickCount64()+100;
    if(!gate_.arm(ticket())) return false;
    bool ok=PostThreadMessageW(tid_,wmTimerArm,0,0) &&
            WaitForSingleObject(proof_,2000)==WAIT_OBJECT_0 &&
            reason()==Reason::Expired && !active() && !verified();
    if(!ok) stop(Reason::Fault,false);
    return ok;
}
void Safety::run() noexcept {
    MSG msg{};
    PeekMessageW(&msg,nullptr,0,0,PM_NOREMOVE);
    tid_=GetCurrentThreadId();
    auto a=keys_.stop,b=keys_.edit;
    bool stopOk=RegisterHotKey(nullptr,emergencyId,a.mods|MOD_NOREPEAT,a.key)!=0;
    bool editOk=RegisterHotKey(nullptr,editId,b.mods|MOD_NOREPEAT,b.key)!=0;
    available_=stopOk;editing_=editOk;
    if(!stopOk || !editOk) gate_.stop(Reason::Unavailable);
    SetEvent(ready_);
    UINT_PTR timer=0;
    while (!closing_ && GetMessageW(&msg,nullptr,0,0)>0) {
        if(msg.message==wmProbe) {
            // A second, disconnected latch verifies the stop path on this very
            // thread. A probe never changes the live user's pause or arms input.
            Latch check;
            if(stopOk && editOk && msg.wParam==ticket() && !active() &&
               chord(msg.lParam,a) && check.arm(check.generation())) {
                check.stop(Reason::Emergency);
                if(!check.active() && check.reason()==Reason::Emergency)SetEvent(answered_);
            }
        } else if(msg.message==WM_HOTKEY && msg.wParam==emergencyId && stopOk && chord(msg.lParam,a)) {
            // Always disarm first. A synthetic proof can never authorize a real session.
            stop(Reason::Emergency,false);
            userHold_=true;
            if(!proofOnly_ && (GetAsyncKeyState(int(a.key)) & 0x8000)) verified_=true;
            if(owner_) PostMessageW(owner_,wmState,0,0);
            SetEvent(proof_);
        } else if(msg.message==WM_HOTKEY && msg.wParam==editId && editOk && chord(msg.lParam,b)) {
            // The UI thread pauses the session before presenting any controls
            // and remembers whether it was running. Only emergency latches a hold.
            if(owner_) PostMessageW(owner_,wmCalibrate,0,0);
        } else if(msg.message==wmTimerArm || msg.message==WM_TIMER) {
            if(timer) {KillTimer(nullptr,timer);timer=0;}
            auto end=until_.load();
            auto now=GetTickCount64();
            if(!end || !active()) continue;
            if(now>=end) {
                stop(Reason::Expired);
                if(proofOnly_) SetEvent(proof_);
                continue;
            }
            timer=SetTimer(nullptr,0,static_cast<UINT>(end-now),nullptr);
            if(!timer) stop(Reason::Fault);
        }
    }
    available_=false;editing_=false;verified_=false;
    stop(Reason::Unavailable,false);
    if(timer) KillTimer(nullptr,timer);
    if(editOk) UnregisterHotKey(nullptr,editId);
    if(stopOk) UnregisterHotKey(nullptr,emergencyId);
    tid_=0;
}
} // namespace smb
