#include "zone_editor.hpp"
#include "recognition.hpp"
#include <windowsx.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <utility>

namespace smb::zones {
namespace {
using A=Action;
using W=std::wstring;
constexpr wchar_t panelClass[]=L"SIMBA.SMBDisplay.DeskStudio";
bool held(int key){return (GetKeyState(key)&0x8000)!=0;}
bool confirm(HWND w,const std::wstring& text) {
    return MessageBoxW(w,text.c_str(),L"SMB Display | Zonas",
        MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION|MB_TOPMOST)==IDYES;
}
struct Prompt {
    const wchar_t* title;
    W value;
    HFONT font{};
    HBRUSH paper=CreateSolidBrush(RGB(24,28,35));
    HBRUSH field=CreateSolidBrush(RGB(42,47,60));
    ~Prompt(){if(font)DeleteObject(font);DeleteObject(paper);DeleteObject(field);}
};
INT_PTR CALLBACK naming(HWND w,UINT msg,WPARAM wp,LPARAM lp) noexcept {
    auto obj=reinterpret_cast<Prompt*>(GetWindowLongPtrW(w,DWLP_USER));
    if(msg==WM_INITDIALOG) {
        obj=reinterpret_cast<Prompt*>(lp);SetWindowLongPtrW(w,DWLP_USER,lp);
        SetWindowTextW(w,obj->title);
        BOOL dark=TRUE;DwmSetWindowAttribute(w,DWMWA_USE_IMMERSIVE_DARK_MODE,&dark,sizeof(dark));
        UINT dpi=GetDpiForWindow(w);auto px=[&](int x){return MulDiv(x,int(dpi),96);};
        obj->font=CreateFontW(-px(16),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        RECT r{0,0,px(432),px(136)},parent{};
        AdjustWindowRectExForDpi(&r,DWORD(GetWindowLongPtrW(w,GWL_STYLE)),FALSE,
                                  DWORD(GetWindowLongPtrW(w,GWL_EXSTYLE)),dpi);
        int width=r.right-r.left,height=r.bottom-r.top;
        GetWindowRect(GetWindow(w,GW_OWNER),&parent);
        SetWindowPos(w,HWND_TOPMOST,(parent.left+parent.right-width)/2,(parent.top+parent.bottom-height)/2,
                     width,height,SWP_NOACTIVATE);
        auto control=[&](const wchar_t* cls,const wchar_t* text,DWORD style,int id,int x,int y,int size) {
            HWND child=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|WS_TABSTOP|style,
                px(x),px(y),px(size),px(34),w,reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
            SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(obj->font),TRUE);return child;
        };
        auto input=control(L"EDIT",obj->value.c_str(),ES_AUTOHSCROLL|WS_BORDER,101,20,22,392);
        SendMessageW(input,EM_SETLIMITTEXT,maxName,0);SendMessageW(input,EM_SETSEL,0,-1);
        control(L"BUTTON",L"Cancelar",BS_PUSHBUTTON,IDCANCEL,176,81,112);
        control(L"BUTTON",L"Confirmar",BS_DEFPUSHBUTTON,IDOK,300,81,112);
        SetFocus(input);return FALSE;
    }
    if(!obj)return FALSE;
    if(msg==WM_CTLCOLORDLG)return reinterpret_cast<INT_PTR>(obj->paper);
    if(msg==WM_CTLCOLOREDIT) {
        auto dc=reinterpret_cast<HDC>(wp);SetBkColor(dc,RGB(42,47,60));SetTextColor(dc,RGB(240,243,248));
        return reinterpret_cast<INT_PTR>(obj->field);
    }
    if(msg==WM_COMMAND && LOWORD(wp)==IDOK) {
        wchar_t buffer[maxName+1]{};
        GetDlgItemTextW(w,101,buffer,int(std::size(buffer)));
        if(!validName(buffer)) {MessageBeep(MB_ICONWARNING);return TRUE;}
        try{obj->value=buffer;EndDialog(w,IDOK);}catch(...){EndDialog(w,IDCANCEL);}
        return TRUE;
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(wp)==IDCANCEL)) {EndDialog(w,IDCANCEL);return TRUE;}
    return FALSE;
}
std::optional<W> prompt(HWND parent,const wchar_t* title,W current) {
    struct alignas(4) Template {DLGTEMPLATE header;WORD menu,cls,caption;};
    Template dlg{};
    dlg.header.style=WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME;
    dlg.header.dwExtendedStyle=WS_EX_TOPMOST;
    dlg.header.cx=215;dlg.header.cy=70;
    Prompt data{title,std::move(current)};
    auto result=DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&dlg.header,parent,naming,
                                       reinterpret_cast<LPARAM>(&data));
    if(result==IDOK)return data.value;
    return {};
}
int menu(HWND owner,const std::vector<W>& entries,int checked=-1) {
    HMENU m=CreatePopupMenu();
    if(!m)return -1;
    for(size_t i=0;i<entries.size();++i) {
        auto text=entries[i];
        for(size_t j=0;(j=text.find(L'&',j))!=W::npos;j+=2)text.insert(j,1,L'&');
        AppendMenuW(m,MF_STRING|(checked==int(i)?MF_CHECKED:0),i+1,text.c_str());
    }
    POINT pos{};GetCursorPos(&pos);
    int result=int(TrackPopupMenu(m,TPM_NONOTIFY|TPM_RETURNCMD|TPM_RIGHTBUTTON,pos.x,pos.y,0,owner,nullptr));
    DestroyMenu(m);return result-1;
}
LPCWSTR hand(int h) {
    switch(h) {
    case Draw:return IDC_CROSS;
    case Pan:return IDC_SIZEALL;
    case West:case East:return IDC_SIZEWE;
    case North:case South:return IDC_SIZENS;
    case West|North:case East|South:return IDC_SIZENWSE;
    case East|North:case West|South:return IDC_SIZENESW;
    default:return IDC_ARROW;
    }
}
Point tolerance(const Draft& ui,bool panel) {
    if(!panel)return {12,12};
    auto r=ui.surface().display;
    return {7*r.width()/std::max(1.,ui.map.width()),7*r.height()/std::max(1.,ui.map.height())};
}
}
Studio::Studio(HWND owner,Settings calibration,Screens screens,Book book,std::optional<DeskState> previous):
    owner_(owner),ui_(std::move(calibration),std::move(screens),std::move(book)),baseline_(ui_),undoApplied_(std::move(previous)) {
    ui_.hasUndoApplied=undoApplied_.has_value();
}
Studio::~Studio() {
    ending_=true;
    if(capture_ && GetCapture()==capture_)ReleaseCapture();
    if(overlay_)DestroyWindow(overlay_);
    if(panel_)DestroyWindow(panel_);
    if(token_)Gdiplus::GdiplusShutdown(token_);
}
void Studio::open(bool present) {
    Gdiplus::GdiplusStartupInput options;
    if(Gdiplus::GdiplusStartup(&token_,&options,nullptr)!=Gdiplus::Ok)throw std::runtime_error("GDI+ zones");
    WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=proc;wc.lpszClassName=panelClass;
    wc.hIcon=LoadIconW(wc.hInstance,MAKEINTRESOURCEW(101));
    if(!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw std::runtime_error("Zones class");
    auto create=[&](DWORD style,const wchar_t* title) {
        auto w=CreateWindowExW(style|WS_EX_TOPMOST|WS_EX_LAYERED,panelClass,title,WS_POPUP,
            0,0,1,1,nullptr,nullptr,wc.hInstance,this);
        if(!w)throw std::runtime_error("Zones panel");
        return w;
    };
    overlay_=create(WS_EX_TOOLWINDOW,L"SMB Display | Guias da mesa");
    panel_=create(WS_EX_APPWINDOW,L"SMB Display | Editar mesa");
    if(!SetLayeredWindowAttributes(panel_,0,252,LWA_ALPHA) ||
       !SetLayeredWindowAttributes(overlay_,0,175,LWA_ALPHA))throw std::runtime_error("Zones overlay");
    arrange(present);
}
void Studio::focus() {
    auto w=ui_.full?overlay_:panel_;
    if(IsWindowVisible(w)) {SetForegroundWindow(w);SetFocus(w);}
}
void Studio::arrange(bool present) {
    auto w=findScreen(ui_.monitors(),ui_.setup.front);
    if(!w)throw std::runtime_error("Missing display");
    auto a=w->work,r=ui_.surface().display;
    scale_=std::min({w->dpi/96.,(a.width()-20)/panelWidth,(a.height()-20)/panelHeight});
    if(scale_<=.35)throw std::runtime_error("Insufficient editor space");
    int width=int(std::ceil(scale_*panelWidth)),height=int(std::ceil(scale_*panelHeight));
    if(!SetWindowPos(overlay_,HWND_TOPMOST,int(r.l),int(r.t),int(r.width()),int(r.height()),SWP_NOACTIVATE))
        throw std::runtime_error("Cannot place canvas");
    if(!SetWindowPos(panel_,HWND_TOPMOST,int(a.centre().x-width/2.),int(a.centre().y-height/2.),
                      width,height,SWP_NOACTIVATE))throw std::runtime_error("Cannot place editor");
    if(present) {
        ShowWindow(overlay_,SW_SHOWNOACTIVATE);
        ShowWindow(panel_,ui_.full?SW_HIDE:SW_SHOW);
        focus();
    }
    refresh();
}
void Studio::refresh(bool all) {
    if(panel_) {
        if(ui_.isDrawing() || ui_.isDragging() || baseline_!=static_cast<const DeskState&>(ui_))
            SetPropW(panel_,L"SMBDisplay.Unsaved",reinterpret_cast<HANDLE>(UINT_PTR(1)));
        else RemovePropW(panel_,L"SMBDisplay.Unsaved");
        InvalidateRect(panel_,nullptr,FALSE);
    }
    if(all && overlay_)InvalidateRect(overlay_,nullptr,FALSE);
}
void Studio::error(W msg) {
    ui_.hint=std::move(msg);ending_=false;refresh();
}
Point Studio::desktop(bool panel,Point p) const {
    auto r=ui_.surface().display;
    if(!panel)return p+Point{r.l,r.t};
    return {r.l+(p.x-ui_.map.l)*r.width()/std::max(1.,ui_.map.width()),
            r.t+(p.y-ui_.map.t)*r.height()/std::max(1.,ui_.map.height())};
}
void Studio::profileFile(bool importing) {
    wchar_t path[4096]{};
    if(!importing)wcscpy_s(path,L"Perfil SMB Display.json");
    OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=panel_;
    dialog.lpstrFile=path;dialog.nMaxFile=DWORD(std::size(path));dialog.lpstrDefExt=L"json";
    dialog.lpstrFilter=L"Perfis SMB Display (*.json)\0*.json\0\0";
    dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_DONTADDTORECENT|OFN_PATHMUSTEXIST|
                  (importing?OFN_FILEMUSTEXIST:OFN_OVERWRITEPROMPT);
    if(!(importing?GetOpenFileNameW(&dialog):GetSaveFileNameW(&dialog)))return;
    try {
        if(importing) {
            auto b=ui_.book;
            if(b.layouts.size()>=maxProfiles)return;
            auto imported=importProfile(path);imported.name=freshName(b,imported.name);
            b.layouts.push_back(std::move(imported));b.active=unsigned(b.layouts.size()-1);
            ui_.change(std::move(b));ui_.hint=L"Importado para revisão. Aplique para salvar.";
        } else {
            auto filename=std::filesystem::path(path).filename().wstring();
            if(!_wcsicmp(filename.c_str(),L"SMBDisplay.json") ||
               !_wcsnicmp(filename.c_str(),L"SMBDisplay.zonas.",17) ||
               _wcsicmp(std::filesystem::path(path).extension().c_str(),L".json")) {
                ui_.hint=L"Escolha outro nome de perfil com extensão .json.";return;
            }
            bool extras=std::any_of(ui_.profile().items.begin(),ui_.profile().items.end(),[](const auto& z){return !z.extra.empty();});
            if(extras && !confirm(panel_,L"Exportar apenas as zonas do par principal? As telas extras usam identificadores locais."))return;
            exportProfile(path,ui_.profile());ui_.hint=L"Perfil exportado sem dados dos aplicativos.";
        }
    } catch(...) {ui_.hint=L"Não foi possível ler ou gravar este perfil. Confira o arquivo.";}
}

void Studio::chooseAction(Action a) {
    auto& b=ui_.book;
    auto* z=ui_.selected();
    auto owner=ui_.full?overlay_:panel_;
    if(a==A::DeskMenu) {
        std::vector<W> names{b.deskName};
        for(auto& saved:b.others)names.push_back(saved.name);
        names.push_back(L"Gerenciar mesas...");
        auto k=menu(owner,names,0);
        if(k==0 || k==int(names.size())-1)ui_.action(A::TabDesks);
        else if(k>0)ui_.editVersion(a,{},size_t(k-1));
        return;
    }
    if(a==A::PickExtra) {
        std::vector<W> names;std::vector<std::string> ids;
        int index=-1;
        for(auto& screen:ui_.monitors()) {
            if(screen.id==ui_.setup.front || screen.id==ui_.setup.rear)continue;
            if(&screen==ui_.extraScreen())index=int(ids.size());
            ids.push_back(screen.id);
            names.push_back(screen.name+L"     "+std::to_wstring(int(screen.area.width()))+
                            L" × "+std::to_wstring(int(screen.area.height()))+L"     "+screen.device);
        }
        if(ids.empty())return;
        int k=menu(owner,names,index);
        if(k>=0) {
            ui_.extraId=ids.at(size_t(k));
            auto link=ui_.currentDock();
            ui_.action(link.front?A::Front:A::Rear);
            ui_.tab=6;
        }
        return;
    }
    if(a==A::PickHost || a==A::PickBand) {
        auto dock=ui_.currentDock();
        if(dock.id.empty())return;
        if(a==A::PickHost) {
            auto screen=findScreen(ui_.monitors(),ui_.setup.rear);
            int k=menu(owner,{screen?screen->name:L"Tela de trás",L"Notebook"},int(dock.front));
            if(k<0)return;
            dock.front=k!=0;
        } else {
            bool vertical=side(dock.edge);
            int k=menu(owner,{L"Borda inteira",vertical?L"Metade de cima":L"Metade esquerda",
                              L"Faixa central",vertical?L"Metade de baixo":L"Metade direita"},int(dock.band));
            if(k<0)return;
            dock.band=Band(k);
        }
        ui_.setDock(dock);return;
    }
    if(a==A::PhotoMacro) {
        std::vector<W> labels;
        for(unsigned k=0;k<=unsigned(MacroKey::Numpad0);++k)labels.push_back(photoLabel(MacroKey(k)));
        auto next=ui_.setup;
        int k=menu(owner,labels,int(next.prefs.capture.macro));
        if(k>=0) {
            next.prefs.capture.macro=MacroKey(k);
            const auto chord=photoKey(MacroKey(k));
            for(auto existing:{next.prefs.keys.edit,next.prefs.keys.stop}) {
                if(existing==chord || existing==Chord{chord.mods|MOD_SHIFT,chord.key}) {
                    ui_.hint=L"Essa tecla já é do editor ou da emergência. Escolha outra.";return;
                }
            }
            ui_.setSetup(std::move(next));
        }
        return;
    }
    if(a==A::Presets) {
        std::vector<W> items{ui_.front?L"Tela inteira":L"Colunas laterais e centro",
            ui_.front?L"Uma área":L"Faixa superior e laterais",L"Dividir em duas partes",L"Dividir em três partes",L"Limpar zonas livres"};
        if(ui_.front)items.erase(items.begin()+1);
        int k=menu(owner,items);
        if(k>=0){if(ui_.front && k>0)++k;ui_.choose(Preset(k));}
        return;
    }
    if(a==A::AnchorType && z && !z->locked) {
        std::vector<W> types;
        for(unsigned i=0;i<unsigned(Anchor::Count);++i) {
            if(i==unsigned(Anchor::LeftOf) && ui_.front)break;
            types.emplace_back(anchorText(Anchor(i)));
        }
        int k=menu(owner,types,int(z->anchor));
        if(k>=0)ui_.anchor(Anchor(k));
        return;
    }
    if(a==A::Profile) {
        std::vector<W> names;
        for(auto& item:b.layouts)names.push_back(item.name);
        int k=menu(owner,names,int(b.active));if(k>=0)ui_.jump(unsigned(k));
        return;
    }

    if(a==A::Pick) {
        std::vector<W> names;
        auto ids=ui_.shown();
        int current=-1,offset=0;
        if(!ui_.front) {
            names.push_back(L"Notebook");
            for(size_t i=0;i<ui_.setup.physical.extra.size();++i)
                names.push_back(L"Bloqueio "+std::to_wstring(i+1));
            offset=int(names.size());
            if(ui_.isPhysical())current=ui_.layer;
        }
        for(auto key:ids) {
            auto& items=ui_.profile().items;
            auto it=std::find_if(items.begin(),items.end(),[&](auto& item){return item.id==key;});
            if(it==items.end())continue;
            if(key==ui_.id())current=int(names.size());
            names.push_back(std::to_wstring(int(it-items.begin())+1)+L"   "+it->name);
        }
        if(names.empty())return;
        int k=menu(owner,names,current);
        if(k>=0) {
            if(k<offset)ui_.selectPhysical(k);
            else ui_.pick(ids.at(size_t(k-offset)));
        }
        return;
    }
    if(a==A::PickRear || a==A::PickFront) {
        std::vector<W> names;
        int idx=-1;
        for(auto& screen:ui_.monitors()) {
            if(screen.id==(a==A::PickRear?ui_.setup.rear:ui_.setup.front))idx=int(names.size());
            names.push_back(screen.name+L"   "+std::to_wstring(int(screen.area.width()))+
                            L" × "+std::to_wstring(int(screen.area.height()))+L"   "+screen.device);
        }
        int k=menu(owner,names,idx);
        if(k>=0)ui_.chooseMonitor(a==A::PickRear,size_t(k));
        return;
    }
    if(a==A::EditorHotkey || a==A::StopHotkey) {
        bool editor=a==A::EditorHotkey;
        auto current=ui_.setup.prefs.keys;
        auto value=editor?current.edit:current.stop;
        auto skip=editor?current.stop:current.edit;
        std::vector<W> groups;
        std::vector<unsigned> modifiers{3,7,6,5,2,1};
        for(auto mods:modifiers){
            auto text=numberChord(mods);
            if(text.size()>=3)text.resize(text.size()-3);
            groups.push_back(std::move(text));
        }
        auto it=std::find(modifiers.begin(),modifiers.end(),value.mods);
        int k=menu(owner,groups,it==modifiers.end()?-1:int(it-modifiers.begin()));
        if(k<0)return;
        std::vector<Chord> keys;
        std::vector<W> names;
        for(unsigned key=VK_F1;key<=VK_F11;++key) {
            Chord next{modifiers[size_t(k)],key};
            if(next==skip)continue;
            keys.push_back(next);names.push_back(chordName(next));
        }
        auto existing=std::find(keys.begin(),keys.end(),value);
        int choice=menu(owner,names,existing==keys.end()?-1:int(existing-keys.begin()));
        if(choice>=0) {
            auto next=ui_.setup;
            auto& dest=editor?next.prefs.keys.edit:next.prefs.keys.stop;
            dest=keys[size_t(choice)];ui_.setSetup(std::move(next));
        }
        return;
    }
    if(a==A::Color && z && !z->locked) {
        CHOOSECOLORW picker{};static COLORREF palette[16]{};
        picker.lStructSize=sizeof(picker);picker.hwndOwner=owner;picker.lpCustColors=palette;
        picker.Flags=CC_FULLOPEN|CC_RGBINIT;
        auto swapColor=[](unsigned value){return (value>>16)|(value&0xff00)|((value&255)<<16);};
        picker.rgbResult=swapColor(z->color);
        if(ChooseColorW(&picker))ui_.recolor(swapColor(picker.rgbResult));
    }
}
void Studio::command(Action a) {
    if(ending_)return;
    if(a==A::Apply || a==A::ApplyAndStart || a==A::Trial) {
        if(a==A::ApplyAndStart && ui_.primary()!=a)return;
        if(ui_.isDragging() || ui_.isDrawing()) {ui_.cancelGesture();refresh();return;}
        auto valid=ui_.validity();
        if(valid!=Issue::Ok) {error(issueText(valid));return;}
        if(a==A::Trial && (!ui_.confirmed || ui_.preview || ui_.liveKeys!=ui_.setup.prefs.keys))return;
        auto conflicts=ui_.conflicts();
        if(a!=A::Trial && conflicts && static_cast<const DeskState&>(ui_)!=baseline_) {
            auto text=std::to_wstring(conflicts)+
                L" zona(s) em conflito na mesa, incluindo outros perfis. Os desenhos serão mantidos e as zonas em conflito não receberão janelas.\n\nAplicar os ajustes?";
            if(!confirm(ui_.full?overlay_:panel_,text))return;
        }
    }
    ending_=true;posted_=a;
    if(!PostMessageW(owner_,wmFinishZones,WPARAM(a),reinterpret_cast<LPARAM>(panel_)))ending_=false;
}
void Studio::notice(bool verified,Shortcuts live,bool resume) {
    ui_.confirmed=verified;ui_.liveKeys=live;ui_.wasActive=resume;
    ending_=false;refresh();
}
void Studio::show(bool visible) {
    if(!visible) {ShowWindow(overlay_,SW_HIDE);ShowWindow(panel_,SW_HIDE);return;}
    ending_=false;arrange(true);
}
void Studio::chooseApp() {
    OPENFILENAMEW dialog{};wchar_t path[4096]{};
    dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=panel_;
    dialog.lpstrFilter=L"Aplicativos (*.exe)\0*.exe\0\0";
    dialog.lpstrTitle=L"Pausar enquanto este aplicativo estiver em primeiro plano";
    dialog.nMaxFile=DWORD(std::size(path));dialog.lpstrFile=path;
    dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_DONTADDTORECENT|OFN_EXPLORER;
    if(GetOpenFileNameW(&dialog))ui_.chooseApp(std::filesystem::path(path).filename().wstring());
}
void Studio::invoke(Action a) {
    if(ending_ || a==A::Nil)return;
    auto owner=ui_.full?overlay_:panel_;
    const bool old=ui_.front,full=ui_.full;
    bool pending=ui_.isDrawing();
    auto first=ui_.setup.front,back=ui_.setup.rear,surface=ui_.surfaceId;
    if(a!=A::Simulate && a!=A::Focus)ui_.cancelPreview();
    ui_.hint.clear();ui_.hovered=A::Nil;
    auto z=ui_.selected();
    switch(a) {
    case A::Trial:case A::Apply:case A::ApplyAndStart:case A::Close:case A::Cancel:command(a);return;
    case A::DrawZone:if(pending)ui_.cancelGesture();else ui_.action(a);break;
    case A::Recognize:
        ui_.cancelGesture();
        try {
            if(!sameWorkspace(ui_.monitors(),discover())){ui_.hint=L"As telas mudaram. Reabra a mesa.";break;}
            ui_.detect(openFrames());
        } catch(...) {ui_.hint=L"Não consegui ler as janelas. O desenho anterior continua disponível.";}
        break;
    case A::DeskRename:case A::DeskCopy: {
        auto& book=ui_.book;
        const auto copy=a==A::DeskCopy;
        const auto title=copy?L"Salvar como nova mesa":L"Renomear mesa";
        if(auto label=prompt(owner,title,copy?freshDesk(book,book.deskName):book.deskName))
            ui_.editVersion(a,*label);
        break;
    }
    case A::DeskDelete:
        if(!ui_.book.others.empty() && confirm(owner,L"Excluir a mesa "+ui_.book.deskName+
              L" e todos os seus perfis? Você pode desfazer antes de salvar."))ui_.editVersion(a);
        break;
    case A::DeskMenu:case A::PickExtra:case A::PickHost:case A::PickBand:case A::PhotoMacro:
    case A::Pick:case A::PickRear:case A::PickFront:case A::StopHotkey:
    case A::Color:case A::EditorHotkey:case A::AnchorType:case A::Profile:case A::Presets:
        ui_.cancelGesture();chooseAction(a);break;
    case A::Name:
        if(z && !z->locked)if(auto text=prompt(owner,L"Nome da zona",z->name))ui_.rename(*text,false);
        break;
    case A::Rename:
        if(auto text=prompt(owner,L"Renomear perfil",ui_.profile().name))ui_.rename(*text,true);
        break;
    case A::New:case A::Copy:{
        auto b=ui_.book;
        auto suggested=freshName(b,a==A::New?L"Novo perfil":ui_.profile().name);
        if(auto text=prompt(owner,a==A::New?L"Criar perfil vazio":L"Duplicar perfil",suggested)) {
            if(newProfile(b,*text,a==A::Copy))ui_.change(std::move(b));
            else ui_.hint=L"Use um nome exclusivo. Limite de 16 perfis.";
        }
        break;
    }
    case A::Delete:
        if(confirm(owner,L"Excluir o perfil "+ui_.profile().name+L" e suas zonas?")) {
            auto b=ui_.book;if(deleteProfile(b))ui_.change(std::move(b));
        }
        break;
    case A::UndoApplied:if(undoApplied_)ui_.changeDesk(*undoApplied_);break;
    case A::PauseApp:chooseApp();break;
    case A::ResetPhysical:
        if(confirm(owner,L"Restaurar a posição e os ajustes do cursor? Os perfis serão preservados."))ui_.action(a);
        break;
    case A::Export:case A::Import:profileFile(a==A::Import);break;
    case A::Clear:
        if(confirm(owner,L"Limpar as zonas desbloqueadas da tela selecionada?"))ui_.action(a);
        break;
    case A::ClearRules:
        if(confirm(owner,L"Remover as associações de aplicativos deste perfil?"))ui_.action(a);
        break;
    default:ui_.action(a,held(a>=A::QuickZone?VK_CONTROL:VK_SHIFT));break;
    }
    if(surface!=ui_.surfaceId || old!=ui_.front || full!=ui_.full || first!=ui_.setup.front || back!=ui_.setup.rear)arrange(IsWindowVisible(owner)!=FALSE);
    refresh();
}
void Studio::gesture(HWND w,Point p) {
    if(capture_ || ending_)return;
    bool panel=w==panel_;
    if(!panel && !ui_.full) {
        // Keep the controls above their canvas when both share the notebook.
        if(ui_.front) SetWindowPos(panel_,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        focus();
    }
    auto c=panel?ui_.button(p):A::Nil;
    if(c!=A::Nil)pressed_=c;
    else if(panel && p.y<64) {moving_=true;offset_=p*scale_;}
    else {
        auto r=ui_.map;
        if(panel && !(Rect{r.l-7,r.t-7,r.r+7,r.b+7}.has(p)))return;
        auto pt=desktop(panel,p);
        if(ui_.preview) {
            if(panel && !r.has(p))return;
            ui_.previewStart(pt);simDrag_=true;
        } else ui_.begin(pt,tolerance(ui_,panel),held(VK_CONTROL));
        refresh();if(!simDrag_ && !ui_.isDragging())return;
    }
    capture_=w;if(IsWindowVisible(w))SetCapture(w);
}
void Studio::key(WPARAM k) {
    if(ending_)return;
    if(k==VK_ESCAPE) {
        if(capture_ || ui_.isDrawing() || ui_.preview) {
            simDrag_=false;ui_.cancelPreview();
            ui_.cancelGesture();moving_=false;pressed_=A::Nil;
            if(capture_) {if(GetCapture()==capture_)ReleaseCapture();capture_=nullptr;}
            refresh();
        } else if(ui_.full)invoke(A::Focus);
        else command(A::Cancel);
        return;
    }
    if(capture_)return;
    if(k==VK_RETURN) {command(A::Apply);return;}
    if(k=='P'){invoke(A::Simulate);return;}
    if(k=='M'){invoke(A::TabDesks);return;}
    if(k=='T'){invoke(A::TabDocks);return;}
    if(ui_.preview && (k==VK_LEFT || k==VK_RIGHT || k==VK_UP || k==VK_DOWN)) {
        double by=held(VK_SHIFT)?80.:12.;
        ui_.preview->step({k==VK_LEFT?-by:k==VK_RIGHT?by:0.,k==VK_UP?-by:k==VK_DOWN?by:0.});
        refresh();return;
    }
    if(k=='N') {invoke(A::DrawZone);return;}
    if(k=='R'){invoke(A::Redraw);return;}
    if(k=='B'){invoke(A::AddBlock);return;}
    if(k=='H'){invoke(A::SelectNotebook);return;}
    if(k=='F') {invoke(A::Focus);return;}
    if(k=='1' || k=='2') {invoke(k=='1'?A::Rear:A::Front);return;}
    if(k==VK_F2){invoke(A::Name);return;}
    if(k==VK_TAB){ui_.cancelGesture();ui_.cancelPreview();ui_.cycleAll(held(VK_SHIFT)?-1:1);refresh();return;}
    if(k==VK_DELETE){invoke(A::Erase);return;}
    if(held(VK_CONTROL)) {
        if(k=='A'){invoke(A::SelectAll);return;}
        if(k=='D'){invoke(A::CopyZone);return;}
        if(k=='Z'){invoke(held(VK_SHIFT)?A::Redo:A::Undo);return;}
        if(k=='Y'){invoke(A::Redo);return;}
    }
    int step=held(VK_SHIFT)?10:1;
    if(k==VK_LEFT || k==VK_RIGHT || k==VK_UP || k==VK_DOWN) {
        ui_.nudge(k==VK_LEFT?-step:k==VK_RIGHT?step:0,k==VK_UP?-step:k==VK_DOWN?step:0,held(VK_CONTROL));
        refresh();
    }
}
void Studio::draw(HWND w) {
    PAINTSTRUCT ps{};HDC dc=BeginPaint(w,&ps);
    if(!dc)return;
    RECT r{};GetClientRect(w,&r);
    HDC buffer=CreateCompatibleDC(dc);
    auto image=CreateCompatibleBitmap(dc,r.right,r.bottom);
    auto old=image && buffer?SelectObject(buffer,image):nullptr;
    bool ok=false;
    if(old) {
        try {
            Gdiplus::Graphics g(buffer);
            if(w==panel_)paintStudio(g,ui_,scale_);else paintCanvas(g,ui_,r.right,r.bottom);
            g.Flush(Gdiplus::FlushIntentionSync);
            ok=g.GetLastStatus()==Gdiplus::Ok;
        }catch(...) {ok=false;}
        if(ok)BitBlt(dc,0,0,r.right,r.bottom,buffer,0,0,SRCCOPY);
        SelectObject(buffer,old);
    }
    if(image)DeleteObject(image);
    if(buffer)DeleteDC(buffer);
    EndPaint(w,&ps);
    if(!ok)PostMessageW(owner_,wmZonesFailed,0,0);
}
LRESULT CALLBACK Studio::proc(HWND w,UINT msg,WPARAM wp,LPARAM lp) noexcept {
    auto object=reinterpret_cast<Studio*>(GetWindowLongPtrW(w,GWLP_USERDATA));
    if(msg==WM_NCCREATE) {
        object=static_cast<Studio*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(object));
    }
    if(!object)return DefWindowProcW(w,msg,wp,lp);
    auto life=object->weak_from_this().lock();
    try {return object->message(w,msg,wp,lp);}
    catch(...) {PostMessageW(object->owner_,wmZonesFailed,0,0);return 0;}
}
LRESULT Studio::message(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    const bool panel=w==panel_;auto scale=panel?scale_:1.;
    Point p{GET_X_LPARAM(lp)/scale,GET_Y_LPARAM(lp)/scale};
    switch(msg) {
    case WM_PAINT:draw(w);return 0;
    case WM_ERASEBKGND:return 1;
    case WM_DESTROY:RemovePropW(w,L"SMBDisplay.Unsaved");return 0;
    case WM_MOUSEACTIVATE:if(!panel && !ui_.full)return MA_NOACTIVATE;break;
    case WM_CLOSE:if(!ending_)command(A::Close);return 0;
    case WM_KEYDOWN:key(wp);return 0;
    case WM_LBUTTONDOWN:gesture(w,p);return 0;
    case WM_RBUTTONDOWN:if(ui_.isDrawing() || capture_ || ui_.preview)key(VK_ESCAPE);else invoke(A::Pick);return 0;
    case WM_LBUTTONUP: {
        if(capture_!=w)break;
        auto cmd=pressed_;pressed_=A::Nil;moving_=false;capture_=nullptr;
        simDrag_=false;
        if(ui_.isDragging()) {
            ui_.track(desktop(panel,p),held(VK_MENU));
            ui_.finish();
        }
        if(GetCapture()==w)ReleaseCapture();
        if(cmd!=A::Nil && panel && ui_.button(p)==cmd)invoke(cmd);
        refresh();return 0;
    }
    case WM_CAPTURECHANGED:case WM_CANCELMODE:
        if(capture_==w) {
            capture_=nullptr;pressed_=A::Nil;moving_=false;simDrag_=false;ui_.finish(false);refresh();
        }
        break;
    case WM_MOUSEMOVE:
        if(capture_==w && moving_) {
            POINT pt{};GetCursorPos(&pt);
            auto r=ui_.desk.get(true).work;
            auto x=std::clamp(int(pt.x-offset_.x),int(r.l),int(r.r)-int(std::ceil(scale_*panelWidth)));
            auto y=std::clamp(int(pt.y-offset_.y),int(r.t),int(r.b)-int(std::ceil(scale_*panelHeight)));
            SetWindowPos(w,nullptr,x,y,0,0,SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOSIZE);
        } else if(capture_==w && simDrag_) {
            ui_.previewDrag(desktop(panel,p));refresh();
        } else if(capture_==w && ui_.isDragging()) {
            ui_.track(desktop(panel,p),held(VK_MENU));refresh();
        } else if(panel) {
            auto a=ui_.button(p);
            if(a!=ui_.hovered) {
                ui_.hovered=a;refresh(false);
                TRACKMOUSEEVENT item{sizeof(item),TME_LEAVE,w,0};TrackMouseEvent(&item);
            }
        }
        return 0;
    case WM_MOUSELEAVE:ui_.hovered=A::Nil;refresh(false);return 0;
    case WM_SETCURSOR:
        if(LOWORD(lp)==HTCLIENT) {
            POINT pt{};GetCursorPos(&pt);ScreenToClient(w,&pt);
            Point q{pt.x/scale,pt.y/scale};
            auto id=panel && ui_.button(q)!=A::Nil?IDC_HAND:panel && !ui_.map.has(q)?IDC_ARROW:hand(ui_.handleAt(desktop(panel,q),tolerance(ui_,panel)));
            SetCursor(LoadCursorW(nullptr,id));return TRUE;
        }
        break;
    default:break;
    }
    return DefWindowProcW(w,msg,wp,lp);
}
} // namespace smb::zones
