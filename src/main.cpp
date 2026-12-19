#include "app.hpp"
#include "startup.hpp"
#include <winrt/base.h>
#include <cwchar>
#include <filesystem>
#include <stdexcept>

namespace smb {
namespace {
std::filesystem::path dataFile() {
    return executablePath().parent_path()/L"SMBDisplay.json";
}
struct Mutex {
    HANDLE h=CreateMutexW(nullptr,FALSE,L"Local\\SIMBAproduz.SMBDisplay.v1");
    ~Mutex() {if(h) CloseHandle(h);}
};
}
int report(const std::wstring& text,int result) {
    HANDLE out=GetStdHandle(STD_OUTPUT_HANDLE);
    if(out && out!=INVALID_HANDLE_VALUE) {
        DWORD n=0,mode=0;
        auto data=winrt::to_string(text+L"\n");
        if(GetConsoleMode(out,&mode)) {
            WriteConsoleW(out,text.c_str(),DWORD(text.size()),&n,nullptr);
            return result;
        }
        if(WriteFile(out,data.data(),DWORD(data.size()),&n,nullptr)) return result;
    }
    MessageBoxW(nullptr,text.c_str(),L"SMB Display",MB_OK|(result?MB_ICONWARNING:MB_ICONINFORMATION));
    return result;
}
int mainMode(std::wstring_view opt) {
    const auto file=dataFile();
    if(opt==L"--estado") {
        HWND owner=FindWindowW(L"SIMBA.SMBDisplay.Control.V1",L"SMB Display");
        if(!owner)return report(L"SMB Display não está em execução.",2);
        auto value=[&](const wchar_t* name){return reinterpret_cast<UINT_PTR>(GetPropW(owner,name));};
        auto state=value(L"SMBDisplay.Reason");
        std::wstring msg=L"SMB Display   |   ";
        msg+=(state && state<=UINT_PTR(Reason::Position)+1)?label(Reason(state-1)):L"Estado indisponível";
        auto flag=[&](const wchar_t* key){return value(key)?L"sim":L"não";};
        msg+=std::wstring(L"\nCursor ativo   ")+flag(L"SMBDisplay.Active");
        msg+=std::wstring(L"\nEmergência e editor registrados   ")+flag(L"SMBDisplay.Hotkeys");
        msg+=std::wstring(L"\nEncaixe ativo   ")+flag(L"SMBDisplay.Zones");
        msg+=std::wstring(L"\nAtalho da mesa registrado   ")+flag(L"SMBDisplay.DeskKey");
        msg+=std::wstring(L"\nEditor da mesa aberto   ")+flag(L"SMBDisplay.Editing");
        msg+=std::wstring(L"\nAtalhos numéricos registrados   ")+flag(L"SMBDisplay.ZoneKeys");
        return report(msg,0);
    }
    if(opt==L"--verificar-zonas") {
        auto screens=discover();
        auto config=load(file,screens);
        if(config.source!=Source::Primary)return report(L"Calibração não disponível nesta mesa.",2);
        auto desk=zones::workspace(config.value,screens);
        auto layouts=zones::readBook(zones::bookFile(file,config.value.signature),desk);
        auto& b=layouts.book;
        auto& p=b.layouts.at(b.resume?b.active:0);
        auto n=zones::problems(p,desk);
        bool valid=layouts.source==Source::Primary || layouts.source==Source::Missing;
        std::wstring result=valid?L"PASS":L"REVISAR";
        result+=L" | Verificação de zonas sem entrada ou movimento de janelas.\n";
        result+=std::to_wstring(b.layouts.size())+L" perfil(is), "+std::to_wstring(p.items.size())+
            L" zona(s), "+std::to_wstring(n)+L" conflito(s).\n";
        for(size_t i=0;i<p.items.size();++i) {
            auto area=zones::resolve(p.items[i],p,desk);
            result+=std::to_wstring(i+1)+L"   ";
            if(!area.valid())result+=zones::problemText(area.problem);
            else {
                auto r=area.frame;
                result+=std::to_wstring(int(r.width()))+L" x "+std::to_wstring(int(r.height()))+
                    L"   ("+std::to_wstring(int(r.l))+L", "+std::to_wstring(int(r.t))+L")";
            }
            result+=L"\n";
        }
        return report(result,valid && n==0?0:2);
    }
    if(opt==L"--diagnostico" || opt==L"--verificar") {
        auto screens=discover();
        auto saved=load(file,screens);
        if(opt==L"--diagnostico") {
            auto state=saved.source==Source::Primary?L"válida":saved.source==Source::Missing?L"ausente":
                       saved.source==Source::Backup?L"recuperada":saved.source==Source::Mismatch?L"outra topologia":L"inválida";
            auto msg=L"SMB Display 0.4.0   |   Diagnóstico sem hook\n\n"+describe(screens)+
                L"Configuração "+state+L"\nEmergência   "+chordName(saved.value.prefs.keys.stop)+
                L"\nEditor   "+chordName(saved.value.prefs.keys.edit);
            return report(msg,screens.size()>=2 && (saved.source==Source::Primary || saved.source==Source::Missing)?0:2);
        }
        Safety test;
        bool ok=test.start(nullptr,saved.value.prefs.keys,true) && test.ping(test.ticket()) && test.proveDelivery() && test.proveTimeout() &&
                !test.verified() && !test.active();
        test.close();
        return report(ok?L"PASS | Registro, resposta da fila, mensagem sintética, temporizador e liberação. Sem hook ou autorização gerada.":
            L"Falha no teste. Feche outra instância e confira os atalhos globais.",ok?0:3);
    }
    if(opt==L"--configurar-inicio" || opt==L"--verificar-inicio") {
        auto screens=discover();
        auto loaded=load(file,screens);
        if(loaded.source!=Source::Primary || issue(loaded.value,screens)!=Issue::Ok)
            return report(L"Revise a calibração salva antes de configurar a inicialização.",2);
        auto link=userStartup();
        Registration expected{StartupMode::Automatic,loaded.value.signature};
        if(opt==L"--configurar-inicio" && !link.write(expected))
            return report(L"Não foi possível configurar o atalho deste usuário. Confira se já existe outro destino.",3);
        if(link.read()!=expected)
            return report(L"Início automático não configurado para este executável e esta mesa.",4);
        return report(L"PASS | Atalho do usuário e calibração compatíveis. Nenhum hook instalado pelo verificador.",0);
    }
    auto entry=startSignature(opt);
    const bool editDesk=opt.empty() || opt==L"--mesa" || opt==L"--zonas" || opt==L"--calibrar";
    if(!editDesk && opt!=L"--suspenso" && opt!=L"--medir" && !entry)
        return report(L"Opções disponíveis\n--mesa    --suspenso    --diagnostico    --verificar    --medir\n--verificar-zonas    --verificar-inicio    --estado",1);
    Mutex instance;
    if(!instance.h || GetLastError()==ERROR_ALREADY_EXISTS) {
        if(entry) return 0;
        if(editDesk && instance.h) {
            auto owner=FindWindowW(L"SIMBA.SMBDisplay.Control.V1",L"SMB Display");
            if(owner && PostMessageW(owner,zones::openStudio,0,0))return 0;
        }
        if(opt==L"--medir") return 6;
        return report(L"Use o ícone do SMB Display na bandeja para controlar a instância aberta.",1);
    }
    App app(file);
    return app.run(editDesk,opt==L"--medir",entry.value_or(""));
}
} // namespace smb

int WINAPI wWinMain(_In_ HINSTANCE,_In_opt_ HINSTANCE,_In_ PWSTR args,_In_ int) {
    try {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        auto code=smb::mainMode(args);
        winrt::uninit_apartment();
        return code;
    } catch(...) {
        if(!wcscmp(args,L"--medir") || !wcsncmp(args,L"--iniciar=",10)) return 7;
        return smb::report(L"Não foi possível iniciar em segurança. Confira os monitores no modo Estender. O motor está desligado.",7);
    }
}
