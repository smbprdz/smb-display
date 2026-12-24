#include "ui.hpp"
#include <algorithm>
#include <cmath>

namespace smb {
std::wstring issueText(Issue issue) {
    switch (issue) {
    case Issue::Screen: return L"Revise as telas. A disposição do Windows mudou.";
    case Issue::Rectangle: return L"Aumente a área ou mantenha-a dentro do mapa.";
    case Issue::Containment: return L"Confira os limites do notebook.";
    case Issue::Portal: return L"Deixe espaço ao lado do notebook para as passagens ativas.";
    case Issue::Block: return L"Um bloqueio cobre uma saída. Mova-o ou feche a passagem.";
    case Issue::Docking: return L"Passagem ocupada ou bloqueada. Escolha outra borda ou faixa.";
    case Issue::Parameters: return L"Escolha dois atalhos diferentes e valores válidos.";
    default: return L"";
    }
}
Rect fitMap(Rect v,Rect r) {
    double k=std::min(v.width()/r.width(),v.height()/r.height());
    auto c=v.centre();auto w=r.width()*k/2,h=r.height()*k/2;
    return {c.x-w,c.y-h,c.x+w,c.y+h};
}
} // namespace smb
