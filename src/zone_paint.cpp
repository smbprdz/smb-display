#include "zone_editor.hpp"
#include "drawing.hpp"
#include <algorithm>
#include <cmath>

namespace smb::zones {
namespace {
using namespace smb::drawing;
using A=Action;
struct Bar {
    Paint& p;Draft& d;
    void button(Rect r,Text label,A a,bool enabled=true,bool active=false,bool primary=false,double size=14) {
        if(enabled) d.controls.push_back({r,a});
        bool focus=d.hovered==a;
        auto fill=!enabled?panel:primary?(focus?0xd53f89:action):active?soft:focus?hover:card;
        p.round(r,7,fill,active?0x9b507b:primary&&enabled?fill:line);
        p.text(label,inset(r,3),size,!enabled?dim:primary?0xffffff:active?pink:white,true,centre);
    }
    void choice(int y,Text label,Text value,A act) {
        auto r=box(742,y,338,35);d.controls.push_back({r,act});
        if(d.hovered==act) p.round(r,6,hover);
        p.text(label,box(749,y,143,35),14,mid);
        p.text(value,box(890,y,181,35),14,pink,true,farEnd);
    }
    void toggle(int y,Text label,A act,bool on) {
        Rect r=box(742,y,338,36);d.controls.push_back({r,act});
        if(d.hovered==act)p.round(r,6,hover);
        p.text(label,box(749,y,276,36),14,white,true);
        p.round(box(1036,y+8,34,20),10,on?action:0x414855);
        p.dot({on?1060.:1046.,double(y+18)},7,white);
    }
    void value(int y,Text label,Text number,A less,A more) {
        p.text(label,box(749,y,151,32),14,mid);
        p.text(number,box(905,y,83,32),14,white,true,farEnd);
        button(box(1001,y,32,32),L"−",less,true,false,false,17);
        button(box(1040,y,32,32),L"+",more,true,false,false,17);
    }
};
void handles(Paint& paint,Rect r,Ink ink,bool overlay) {
    auto edge=inset(r,overlay?4:2);
    double sideLen=overlay?15.:8.;
    auto c=r.centre();
    for(Point pt:{Point{edge.l,edge.t},Point{c.x,edge.t},Point{edge.r,edge.t},
                  Point{edge.r,c.y},Point{edge.r,edge.b},Point{c.x,edge.b},
                  Point{edge.l,edge.b},Point{edge.l,c.y}}) {
        paint.round(box(pt.x-sideLen*.5,pt.y-sideLen*.5,sideLen,sideLen),2,white,ink,1.4f);
    }
}
void canvas(Paint& paint,Draft& ui,Rect map,bool overlay) {
    auto& surface=ui.surface();auto& profile=ui.profile();
    auto child=[&](Rect r){return project(map,normalize(surface.display,r));};
    auto clip=paint.g.Save();paint.g.SetClip(rect(inset(map,-3)),gd::CombineModeIntersect);
    auto work=child(surface.work);
    paint.round(work,2,0x121925,0x536a84,1.2f);
    if(!overlay)for(double x=work.l+16;x<work.r;x+=16)
        for(double y=work.t+16;y<work.b;y+=16)paint.fill(box(x,y,1.3,1.3),0x2c394c);
    const bool labels=ui.setup.prefs.labels;
    const auto tint=BYTE(std::clamp(profile.opacity,15,90)*2);
    // A nested zone stays reachable. Selecting a stacked zone raises its outline.
    for(int pass=0;pass<2;++pass) {
        for(size_t i=0;i<profile.items.size();++i) {
            auto& z=profile.items[i];
            bool picked=ui.contains(z.id) && !ui.preview && !ui.isDrawing();
            if(z.front!=ui.front || z.extra!=ui.surfaceId || picked!=(pass==1))continue;
            auto t=resolve(z,profile,ui.desk);
            if(ui.drag && ui.drag->moved && ui.drag->zone==z.id) {
                t.area=ui.drag->candidate;t.frame=t.area;t.problem=ui.drag->problem;
            }
            auto r=intersect(map,child(t.area));
            if(r.width()<2 || r.height()<2)continue;
            auto ink=t.valid()?z.color:0xff8477;
            auto inner=inset(t.valid()?child(t.frame):r,overlay?1:1.5);
            double edge=picked?2.3:1.2;
            paint.round(inner,overlay?9:6,ink,ink,float(edge),picked?BYTE(tint+18):BYTE(tint/2));
            if(!t.valid())paint.hatching(r,ink,overlay?22:10);
            auto c=r.centre();
            // When another zone occupies the centre, show the underlay's
            // label only on selection instead of printing two labels together.
            auto top=at(profile,ui.desk,t.area.centre(),false);
            bool masked=top && top->id!=z.id;
            if(!picked && ui.selected() && ui.selected()->front==z.front &&
               resolve(*ui.selected(),profile,ui.desk).area.has(t.area.centre()))masked=true;
            if(!picked && masked)continue;
            if(picked && masked && r.width()>65 && r.height()>=52) {
                auto backdrop=box(r.l+6,c.y-23,r.width()-12,49);
                paint.round(backdrop,6,0x191e28,0,1.f,236);
            }
            if(r.height()>=36 && r.width()>=40) {
                W desc=(z.locked?L"• ":L"")+z.name;
                bool detail=(!t.valid() || labels) && (overlay || (r.width()>86 && r.height()>=77));
                double y=detail?c.y-(overlay?38:19):c.y-(overlay?23:11);
                double fsize=overlay?22.:(r.width()<108?12:14);
                if(!overlay && r.width()<116 && r.height()>60)y+=6;
                auto labelBox=box(r.l+4,y,r.width()-8,overlay?42:22);
                if(overlay || r.width()>=70)paint.text(desc,labelBox,fsize,white,true,centre);
                if(detail) {
                    W info=t.valid()?dimensions(t.frame):L"Conflito";
                    paint.text(info,box(r.l+4,y+(overlay?40:22),r.width()-8,overlay?35:18),
                               overlay?17.:11.5,t.valid()?white:warning,false,centre);
                }
            }
            if(r.width()>36 && r.height()>32) {
                double rad=overlay?20:10;
                Point corner{r.l+rad+(overlay?14:9),r.t+rad+(overlay?14:9)};
                if(!overlay && r.width()<70)corner={c.x,c.y};
                paint.dot(corner,rad,bg);
                paint.text(std::to_wstring(i+1),box(corner.x-rad,corner.y-rad,rad*2,rad*2),overlay?18.:11.,ink,true,centre);
            }
            if(picked && z.id==ui.id() && !z.locked)handles(paint,r,ink,overlay);
        }
    }
    // Physical objects are drawn over the projection. They win hit-testing
    // over invalid or overlapping destination rectangles.
    for(size_t i=0;i<surface.holes.size();++i) {
        auto r=intersect(child(surface.holes[i]),map);
        if(r.width()<=1 || r.height()<=1)continue;
        bool picked=int(i)==ui.layer && !ui.preview && !ui.isDrawing();
        Ink ink=i?warning:pink;
        auto c=r.centre();
        paint.fill(r,i?0x362a2a:0x301c2d);
        paint.hatching(r,ink,overlay?26:12);
        paint.round(inset(r,1),3,0,picked?ink:0xb2628d,picked?2.6f:1.4f,0);
        if(r.width()>68 && r.height()>30) {
            W label=i?L"Bloqueio "+std::to_wstring(i):L"Notebook";
            auto width=std::min(r.width()-6.,overlay?224.:138.);
            auto height=overlay?58.:32.;
            auto labelBox=box(c.x-width*.5,c.y-height*.5,width,height);
            paint.round(labelBox,7,0x271a28);
            if(!i && width>100) {
                auto x=labelBox.l+(overlay?30.:15.);
                paint.monitor(box(x,c.y-(overlay?11.:7.),overlay?28.:17.,overlay?23.:15.),ink,1.6f);
                labelBox.l+=overlay?36.:22.;
            }
            paint.text(label,labelBox,overlay?23.:14.,ink,true,centre);
        }
        if(!i && r.width()>50 && r.height()>44) {
            double rad=overlay?18:9;
            auto mark=[&](Point pos,bool horiz,unsigned gate) {
                bool enabled=ui.setup.tuning.portals[gate];
                paint.dot(pos,rad,enabled?0x143930:0x55252b);
                if(enabled)paint.arrow(pos,horiz,green,rad*.64);
                else paint.cross(pos,warning,rad*.42);
            };
            mark({r.l+rad+5,c.y},true,0);mark({r.r-rad-5,c.y},true,1);mark({c.x,r.t+rad+5},false,2);
        }
        if(picked)handles(paint,r,ink,overlay);
    }
    if(ui.drag && ui.drag->handle==Draw) {
        auto r=child(ui.drag->candidate);auto ink=ui.drag->problem==Problem::Ok?green:warning;
        if(r.width()>1 && r.height()>1) {
            paint.round(r,4,ink,white,2.f,135);
            paint.text(dimensions(ui.drag->candidate),inset(r,6),overlay?22:14,white,true,centre);
        }
    }
    if(!ui.setup.docks.empty() && ui.validity()==Issue::Ok) {
        const auto geometry=compile(ui.setup,ui.monitors());
        for(const auto& seam:geometry.seams) {
            if(seam.host!=surface.display)continue;
            auto edge=seam.edge;
            auto position=[&](double v) {
                auto host=seam.host;
                if(side(edge))return Point{edge==Edge::Left?map.l+4:map.r-4,
                                            map.t+(v-host.t)*map.height()/host.height()};
                return Point{map.l+(v-host.l)*map.width()/host.width(),
                             edge==Edge::Top?map.t+4:map.b-4};
            };
            auto a=position(seam.first),b=position(seam.last),middle=(a+b)*.5;
            paint.stroke(a,b,green,overlay?5.f:3.f,215);
            auto shift=(edge==Edge::Left || edge==Edge::Top)?1.:-1.;
            auto button=middle+(side(edge)?Point{shift*13,0}:Point{0,shift*13});
            for(double fraction:{.5,.4,.7,.33,.81}) {
                auto pos=a+(b-a)*fraction+(side(edge)?Point{shift*13,0}:Point{0,shift*13});
                bool clash=false;
                for(auto& item:profile.items)if(item.front==ui.front && item.extra==ui.surfaceId) {
                    auto t=resolve(item,profile,ui.desk);if(!t.valid())continue;
                    auto r=child(t.frame);
                    if(box(r.l-4,r.t-4,overlay?75:42,overlay?75:42).has(pos)){clash=true;break;}
                }
                if(!clash){button=pos;break;}
            }
            paint.dot(button,overlay?16:10,0x143930);
            paint.arrow(button,side(edge),green,overlay?10:6);
        }
    }
    if(ui.preview) {
        auto unit=ui.preview->unit();
        Point spot{map.l+unit.x*map.width(),map.t+unit.y*map.height()};
        paint.dot(spot,overlay?18.:10.,bg);
        paint.dot(spot,overlay?14.:7.,ui.preview->blocked?warning:green);
        paint.dot(spot,overlay?6.:3.,white);
    }
    paint.g.Restore(clip);
}
void objectTab(Bar& b) {
    auto& p=b.p;auto& d=b.d;
    auto r=d.surface().holes.at(size_t(d.layer));
    bool laptop=d.layer==Notebook;
    p.text(laptop?L"Notebook":L"Bloqueio "+std::to_wstring(d.layer),box(747,152,205,32),19,white,true);
    b.button(box(955,152,118,31),L"Selecionar  ▾",A::Pick,true,false,false,13);
    p.text(laptop?L"Arraste o notebook ou uma zona no mapa.":L"Este espaço fica fora das zonas e do cursor.",
           box(748,191,334,23),14,mid);
    p.text(laptop?L"As alças ajustam cada borda.":L"Arraste para mover ou use as alças.",box(748,214,334,23),14,mid);
    b.button(box(747,248,156,34),laptop?L"Redesenhar":L"Excluir bloqueio",laptop?A::Redraw:A::RemoveBlock);
    b.button(box(912,248,161,34),L"+ Bloqueio",A::AddBlock,d.setup.physical.extra.size()<maxBlocks);
    p.stroke({748,299},{1072,299},line);
    p.text(L"Ajuste fino",box(748,309,155,28),16,white,true);
    p.text(dimensions(r)+L" px",box(893,309,179,28),13,pink,true,farEnd);
    auto boxHost=d.surface().display;
    int values[]={int(r.l-boxHost.l),int(r.t-boxHost.t),int(r.r-boxHost.l),int(r.b-boxHost.t)};
    Text labels[]={L"Esquerda",L"Topo",L"Direita",L"Inferior"};
    for(int j=0;j<4;++j) {
        auto key=int(A::LeftLess)+j*2;
        b.value(349+39*j,labels[j],std::to_wstring(values[j])+L" px",A(key),A(key+1));
    }
    p.stroke({748,513},{1072,513},line);
    b.toggle(523,L"Adaptar zonas ao notebook",A::Adapt,d.profile().adapt);
    p.text(L"A posição do notebook vale para todos",box(748,568,327,23),13,mid);
    p.text(L"os perfis. Cada um mantém suas zonas.",box(748,589,327,23),13,mid);
    p.text(L"Shift com − ou + ajusta 10 px por vez.",box(748,610,327,23),13,mid);
}
void cursorTab(Bar& b) {
    auto& p=b.p;auto& d=b.d;auto& v=d.setup.tuning;
    p.text(L"Passagens do notebook",box(748,151,322,30),17,white,true);
    b.toggle(192,L"Esquerda",A::PassLeft,v.portals[0]);
    b.toggle(231,L"Direita",A::PassRight,v.portals[1]);
    b.toggle(270,L"Topo",A::PassTop,v.portals[2]);
    p.stroke({748,320},{1072,320},line);
    p.text(L"Movimento",box(748,331,325,30),17,white,true);
    b.value(372,L"Velocidade atrás",num(v.speed,2)+L"×",A::GainLess,A::GainMore);
    b.value(414,L"Pressão na borda",num(v.threshold,1)+L" px",A::ForceLess,A::ForceMore);
    b.value(456,L"Anti-retorno",num(v.hysteresis,1)+L" px",A::LockLess,A::LockMore);
    b.toggle(505,L"Raw Input nas bordas",A::Raw,d.setup.prefs.rawEdges);
    p.stroke({748,554},{1072,554},line);
    b.button(box(748,571,325,35),L"Experimentar o cursor por 15 s",A::Trial,
             d.canStart() && d.validity()==Issue::Ok && !d.preview && !d.isDrawing());
    p.text(L"O editor volta sozinho no fim do teste.",box(748,610,325,22),13,mid);
}
void optionsTab(Bar& b) {
    auto& p=b.p;auto& d=b.d;auto& opt=d.setup.prefs;
    auto* rear=findScreen(d.monitors(),d.setup.rear);
    auto* front=findScreen(d.monitors(),d.setup.front);
    p.text(L"Telas desta mesa",box(748,153,313,30),17,white,true);
    b.choice(191,L"Atrás",rear?rear->name:L"Escolher",A::PickRear);
    b.choice(227,L"À frente",front?front->name:L"Escolher",A::PickFront);
    p.stroke({748,270},{1072,270},line);
    b.choice(280,L"Editar mesa",chordName(opt.keys.edit),A::EditorHotkey);
    b.choice(317,L"Emergência",chordName(opt.keys.stop),A::StopHotkey);
    b.toggle(365,L"Exibir medidas no mapa",A::Labels,opt.labels);
    b.toggle(402,L"Pausar em tela cheia",A::PauseFull,opt.pauseFullScreen);
    p.text(L"Aplicativos em pausa",box(749,449,322,25),14,mid,true);
    auto& list=opt.pauseApps;
    if(d.appIndex>=list.size())d.appIndex=0;
    b.button(box(749,481,275,32),list.empty()?L"Nenhum aplicativo":list[d.appIndex],A::NextApp,!list.empty());
    b.button(box(1030,481,42,32),L"×",A::RemoveApp,!list.empty(),false,false,18);
    b.button(box(749,520,323,32),L"+ Escolher aplicativo",A::PauseApp,list.size()<64);
    p.stroke({748,568},{1072,568},line);
    b.button(box(749,585,323,35),L"Restaurar calibração padrão",A::ResetPhysical);
}
void zoneTab(Bar& bar) {
    auto& p=bar.p;auto& ui=bar.d;
    auto z=ui.selected();bool unlocked=z&&!z->locked;
    auto n=ui.selection.size();bool many=n>1;
    auto range=ui.shown();
    auto it=std::find(range.begin(),range.end(),ui.id());
    auto nth=it==range.end()?0:int(it-range.begin())+1;
    W name=many?std::to_wstring(n)+L" selecionadas":z?z->name:L"Nenhuma zona";
    bar.button(box(747,151,196,33),name+L"   ▾",A::Pick,true,false,false,15);
    bar.button(box(1000,152,33,31),L"‹",A::Previous,range.size()>1,false,false,20);
    bar.button(box(1039,152,33,31),L"›",A::Next,range.size()>1,false,false,20);
    p.text(std::to_wstring(nth)+L"/"+std::to_wstring(range.size()),box(950,151,44,33),13,mid,false,farEnd);
    bar.button(box(747,193,154,33),L"Renomear",A::Name,unlocked&&!many);
    bar.button(box(909,193,164,33),z&&z->locked?L"Desbloquear":L"Bloquear",A::Lock,z!=nullptr,z&&z->locked);
    for(size_t i=0;i<std::size(swatches);++i) {
        auto a=A(int(A::FirstSwatch)+int(i));double x=762+35*double(i);
        if(unlocked)ui.controls.push_back({box(x-14,235,28,32),a});
        if(z && z->color==swatches[i]){p.dot({x,251},13,white);p.dot({x,251},11,panel);}
        p.dot({x,251},ui.hovered==a?11.:9.,unlocked?swatches[i]:dim);
    }
    bar.button(box(1030,235,43,32),L"•••",A::Color,unlocked,false,false,12);
    p.text(L"Âncora",box(748,272,290,23),13,mid);
    bar.button(box(747,299,326,33),z?anchorText(z->anchor):L"Selecione uma zona",A::AnchorType,unlocked&&!many);
    if(z && !many) {
        auto r=resolve(*z,ui.profile(),ui.desk);
        p.text(r.valid()?L"Janela   "+dimensions(r.frame)+L" px":W(problemText(r.problem)),box(748,333,327,26),12.5,r.valid()?mid:warning);
    }
    bar.button(box(747,366,326,31),z&&z->aspect?L"Proporção preservada":L"Preservar proporção",A::Aspect,unlocked&&!many,z&&z->aspect,false,13);
    p.stroke({748,409},{1072,409},line);
    bar.button(box(747,421,159,34),L"Dividir em colunas",A::SplitX,unlocked&&!many,false,false,13);
    bar.button(box(914,421,159,34),L"Dividir em linhas",A::SplitY,unlocked&&!many,false,false,13);
    bar.button(box(747,463,159,34),L"Duplicar",A::CopyZone,z&&!many);
    bar.button(box(914,463,159,34),L"Excluir",A::Erase,unlocked);
    bar.button(box(747,505,159,34),L"Unir vizinhas",A::Join,n==2);
    bar.button(box(914,505,159,34),L"Selecionar todas",A::SelectAll,!range.empty(),false,false,13);
    bar.button(box(747,547,159,34),L"Igualar larguras",A::EqualX,many,false,false,13);
    bar.button(box(914,547,159,34),L"Igualar alturas",A::EqualY,many,false,false,13);
    p.text(L"Ctrl + clique seleciona várias. Tab alterna.",box(747,593,334,23),13,mid);
    p.text(L"Shift + setas move 10 px. Alt solta o ímã.",box(747,615,334,22),13,mid);
}
void layoutTab(Bar& bar) {
    auto& p=bar.p;auto& prefs=bar.d.profile();
    bar.toggle(149,L"Encaixar janelas",A::Active,prefs.enabled);
    bar.choice(185,L"Tecla no arrasto",modifierText(prefs.modifier),A::ModifierType);
    p.stroke({748,230},{1072,230},line);
    bar.value(245,L"Espaçamento",num(prefs.gap)+L" px",A::GapDown,A::GapUp);
    bar.value(285,L"Margem externa",num(prefs.margin)+L" px",A::PadDown,A::PadUp);
    bar.value(325,L"Opacidade",num(prefs.opacity)+L"%",A::OpacityDown,A::OpacityUp);
    p.stroke({748,372},{1072,372},line);
    bar.toggle(380,L"Adaptar ao mover o notebook",A::Adapt,prefs.adapt);
    bar.toggle(418,L"Reposicionar janelas encaixadas",A::Reflow,prefs.reflow);
    bar.toggle(456,L"Restaurar tamanho ao retirar",A::Preserve,prefs.restore);
    bar.toggle(494,L"Maximizar dentro da zona",A::Maximize,prefs.maximize);
    bar.toggle(532,L"Memorizar zona por aplicativo",A::RememberApps,prefs.remember);
    auto n=prefs.rules.size();
    bar.button(box(748,583,324,34),L"Limpar posições salvas ("+std::to_wstring(n)+L")",A::ClearRules,n>0);
    p.text(L"Ajustes próprios do perfil selecionado.",box(748,616,334,25),12.5,mid);
}

void desksTab(Bar& bar) {
    auto& p=bar.p;auto& d=bar.d;auto& book=d.book;
    p.text(L"Minhas mesas",box(748,151,245,32),18,white,true);
    p.text(num(double(book.others.size()+1))+L" / 16",box(992,153,78,29),13,mid,true,farEnd);
    bar.button(box(748,192,324,37),book.deskName+L"    ▾",A::DeskMenu,true,true);
    p.text(L"Ao salvar, esta será a mesa padrão.",box(749,236,325,22),13.5,mid);
    bar.button(box(748,270,324,37),L"+ Criar versão desta mesa",A::DeskCopy,book.others.size()+1<maxDesks);
    bar.button(box(748,315,158,34),L"Renomear",A::DeskRename);
    bar.button(box(914,315,158,34),L"Excluir",A::DeskDelete,!book.others.empty());
    p.stroke({748,368},{1072,368},line);
    p.text(L"O que fica salvo",box(748,377,328,32),16,white,true);
    p.text(L"Posição do notebook e passagens do mouse.",box(748,411,336,23),13.5,mid);
    p.text(L"Perfis, zonas de Shift e telas extras.",box(748,435,329,23),13.5,mid);
    p.text(L"Os atalhos de captura valem para todas.",box(748,459,329,23),13.5,mid);
    p.stroke({748,501},{1072,501},line);
    bar.button(box(748,524,324,37),L"Voltar à versão anterior",A::UndoApplied,d.hasUndoApplied);
    p.text(L"Reconhecer cria outra mesa usando as janelas",box(748,578,332,23),13.5,mid);
    p.text(L"visíveis. A original fica na lista acima.",box(748,601,330,23),13.5,mid);
}
void docksTab(Bar& bar) {
    auto& p=bar.p;auto& d=bar.d;auto screen=d.extraScreen();
    p.text(L"Telas extras",box(748,152,324,31),18,white,true);
    if(!screen) {
        p.monitor(box(879,259,60,54),sky,2.f);
        p.text(L"Nenhuma tela extra conectada",box(748,337,325,27),16,white,true,centre);
        p.text(L"Conecte uma tela no modo Estender.",box(748,376,325,24),14,mid,false,centre);
        p.text(L"Se ela já foi usada, a passagem fica salva.",box(748,400,325,24),14,mid,false,centre);
        bar.button(box(748,571,325,35),L"Voltar ao mapa",A::Rear);return;
    }
    auto link=d.currentDock();auto edge=link.edge;
    auto rear=findScreen(d.monitors(),d.setup.rear);
    W host=link.front?L"Notebook":rear?rear->name:L"Tela de trás";
    bar.button(box(748,191,324,37),screen->name+L"    ·    "+dimensions(screen->area)+L"   ▾",A::PickExtra);
    bar.choice(236,L"Encaixar em",host+L"   ▾",A::PickHost);
    p.text(L"Escolha a borda de ida e volta",box(748,280,325,25),14,white,true);
    auto pick=[&](int x,int y,int w,Text text,Edge which) {
        bar.button(box(x,y,w,34),text,A(int(A::DockLeft)+int(which)),true,edge==which,false,13);
    };
    pick(854,315,112,L"Topo",Edge::Top);
    pick(748,371,95,L"Esquerda",Edge::Left);
    pick(977,371,95,L"Direita",Edge::Right);
    pick(854,428,112,L"Base",Edge::Bottom);
    auto centreBox=box(854,359,112,59);
    p.round(centreBox,6,0x172731,sky,1.3f);
    p.text(host.size()>11?L"Tela de trás":host,inset(centreBox,9),13,white,true,centre);
    if(edge!=Edge::None) {
        const Point dots[]={{853,388},{967,388},{910,358},{910,419}};
        auto pt=dots[index(edge)];p.dot(pt,10,0x143930);p.arrow(pt,side(edge),green,6.);
        const bool vertical=side(edge);
        Text bands[]={L"Borda inteira",vertical?L"Metade de cima":L"Metade esquerda",
                      L"Faixa central",vertical?L"Metade de baixo":L"Metade direita"};
        bar.choice(474,L"Usar",W(bands[unsigned(link.band)])+L"   ▾",A::PickBand);
    } else p.text(L"Usando a disposição do Windows.",box(749,474,323,35),14,mid);
    bar.button(box(748,524,324,34),L"Seguir o Windows",A::NativeDock,true,edge==Edge::None);
    p.text(edge==Edge::None?L"O Windows controla a passagem para esta tela.":
           link.front?L"Esta faixa substitui a saída do notebook.":L"A volta usa a borda oposta da tela extra.",
           box(748,565,332,22),13,mid);
    bar.button(box(748,596,324,34),L"Editar zonas desta tela",A::ExtraZones);
}
void photosTab(Bar& bar) {
    auto& p=bar.p;auto& d=bar.d;auto photo=d.setup.prefs.capture;
    p.text(L"Capturas",box(748,152,325,31),18,white,true);
    bar.toggle(194,L"Usar Print Screen",A::PhotoPrint,photo.print);
    auto row=[&](int y,Text label,Text key,bool enabled) {
        p.text(label,box(748,y,100,29),14,mid);
        p.text(key,box(849,y,223,29),14,enabled?white:dim,true,farEnd);
    };
    row(236,L"Retângulo",L"Print Screen",photo.print);
    row(269,L"Janela",L"Shift + Print Screen",photo.print);
    p.stroke({748,314},{1072,314},line);
    p.text(L"Macro do mouse",box(748,325,324,31),17,white,true);
    bar.button(box(748,364,324,35),photoLabel(photo.macro)+L"    ▾",A::PhotoMacro);
    if(photo.macro!=MacroKey::Off) {
        row(409,L"Retângulo",photoLabel(photo.macro),true);
        row(442,L"Janela",photoLabel(photo.macro,true),true);
        if(photo.macro==MacroKey::Numpad0) {
            p.text(L"Com Num Lock ligado, Num 0 vira captura.",box(748,483,330,22),13.5,warning);
            p.text(L"Vale para o mouse e o teclado numérico.",box(748,505,330,22),13.5,mid);
        } else {
            p.text(L"Grave o atalho no programa do mouse.",box(748,483,330,22),13.5,mid);
            p.text(L"Segure Shift para mudar para janela.",box(748,505,330,22),13.5,mid);
        }
    }
    p.stroke({748,545},{1072,545},line);
    if(d.photoMask) {
        W key=d.photoMask&1?L"Print Screen":d.photoMask&2?L"Shift + Print Screen":
              photoLabel(photo.macro,(d.photoMask&4)==0);
        p.text(L"Ocupado na última ativação   ·   "+key,box(748,555,334,22),13,warning,true);
    } else p.text(!photo.print && photo.macro==MacroKey::Off?L"Atalhos de captura desligados.":
                   L"Os atalhos funcionam com a mesa ativa.",box(748,555,334,22),13.5,green,true);
    p.text(L"Arraste ou clique para copiar. Esc cancela.",box(748,580,330,22),13.5,mid);
    p.text(L"Cole com Ctrl + V. Nenhum arquivo é salvo.",box(748,602,335,22),13.5,mid);
}
void profilesTab(Bar& bar) {
    auto& p=bar.p;auto& b=bar.d.book;
    p.text(L"Perfis desta mesa",box(748,153,320,30),17,white,true);
    bar.button(box(747,191,326,38),b.profile().name+L"   ▾",A::Profile);
    bar.button(box(747,238,159,35),L"Novo",A::New,b.layouts.size()<maxProfiles);
    bar.button(box(914,238,159,35),L"Duplicar",A::Copy,b.layouts.size()<maxProfiles);
    bar.button(box(747,281,159,35),L"Renomear",A::Rename);
    bar.button(box(914,281,159,35),L"Excluir",A::Delete,b.layouts.size()>1);
    bar.button(box(747,324,159,35),L"Importar",A::Import,b.layouts.size()<maxProfiles);
    bar.button(box(914,324,159,35),L"Exportar",A::Export);
    bar.toggle(372,L"Reabrir o último perfil",A::RestoreProfile,b.resume);
    p.stroke({748,419},{1072,419},line);
    p.text(L"Atalhos da mesa",box(748,430,320,31),17,white,true);
    p.text(L"Editar mesa",box(749,468,140,35),14,mid);
    p.text(chordName(bar.d.setup.prefs.keys.edit),box(891,468,178,35),14,white,true,farEnd);
    bar.toggle(505,L"Mover janela com números",A::NumberKeys,b.hotkeys);
    bar.choice(542,L"Combinação",numberChord(b.modifiers)+L"1 a 9",A::NumberMods);
    p.text(L"Os números seguem a ordem das zonas.",box(748,583,336,22),13,mid);
    p.text(L"Use a mesma combinação com 0 para restaurar.",box(748,606,338,24),13,mid);
}
} // namespace

void paintStudio(Gdiplus::Graphics& g,Draft& d,double scale) {
    auto snap=g.Save();
    g.Clear(color(bg));g.ScaleTransform(float(scale),float(scale));
    Paint p(g);Bar b{p,d};d.controls.clear();
    p.fill(box(0,0,panelWidth,64),panel);p.stroke({0,64},{1120,64},line);
    mark(p,box(24,14,36,36));p.text(L"SMB Display",box(72,0,132,64),21,white,true);
    p.stroke({218,18},{218,46},line);
    auto selector=[&](int x,int width,Text title,Text label,A a,bool active) {
        auto r=box(x,8,width,48);d.controls.push_back({r,a});
        if(d.hovered==a || active)p.round(r,7,active?soft:hover);
        p.text(title,box(x+9,10,width-18,17),11.5,active?pink:mid,true);
        p.text(label,box(x+9,26,width-32,24),14,white,true);
        p.text(L"▾",box(x+width-22,26,15,24),13,mid,true,centre);
    };
    selector(229,160,L"MESA",d.book.deskName,A::DeskMenu,d.tab==5);
    selector(393,134,L"PERFIL",d.profile().name,A::Profile,d.tab==3);
    b.button(box(541,15,100,34),L"Desfazer",A::Undo,d.canUndo());
    b.button(box(649,15,92,34),L"Refazer",A::Redo,d.canRedo());
    b.button(box(749,15,147,34),L"Capturas",A::TabPhotos,true,d.tab==7);
    b.button(box(916,15,122,34),L"Opções",A::TabOptions,true,d.tab==4);
    d.controls.push_back({box(1054,11,42,42),A::Close});
    if(d.hovered==A::Close)p.round(box(1054,11,42,42),7,hover);
    p.cross({1075,32},white,6);
    auto device=[&](double x,bool front) {
        auto r=box(x,84,223,62);auto cmd=front?A::Front:A::Rear;d.controls.push_back({r,cmd});
        auto& s=d.desk.get(front);
        int count=0;for(auto& z:d.profile().items)if(z.front==front && z.extra.empty())++count;
        bool active=d.front==front && d.surfaceId.empty() && d.tab!=6;
        p.round(r,10,active?soft:d.hovered==cmd?hover:panel,active?pink:line);
        p.monitor(box(x+13,105,22,20),active?pink:sky);
        p.text(front?L"NOTEBOOK":L"MAPA DA MESA",box(x+46,92,163,19),12,mid,true);
        p.text(dimensions(s.display)+L"  ·  "+num(count)+(count==1?L" zona":L" zonas"),
               box(x+46,111,171,26),13.5,white,true);
    };
    device(24,false);device(255,true);
    auto extra=box(486,84,220,62);
    d.controls.push_back({extra,A::TabDocks});
    bool showExtra=d.tab==6 || !d.surfaceId.empty();
    p.round(extra,10,showExtra?soft:d.hovered==A::TabDocks?hover:panel,showExtra?pink:line);
    p.monitor(box(500,105,22,20),showExtra?pink:sky);
    p.text(L"TELAS EXTRAS",box(532,92,153,19),12,mid,true);
    auto more=d.extraScreen();
    auto qty=d.monitors().size()-2;
    auto extraTitle=more?(qty>1?std::to_wstring(qty)+L" conectadas":more->name):W(L"Sem tela extra");
    if(!d.surfaceId.empty())if(auto selected=findScreen(d.monitors(),d.surfaceId))
        extraTitle=selected->name+L"  ·  "+std::to_wstring(d.shown().size())+L" zona(s)";
    p.text(extraTitle,box(532,111,147,26),14,white,true);
    p.text(L"›",box(678,96,18,36),21,mid,true,centre);
    auto invalid=d.validity();auto ok=invalid==Issue::Ok;
    p.round(box(24,162,682,490),12,panel,line);
    b.button(box(41,176,175,34),L"Reconhecer minha mesa",A::Recognize,ok && !d.isDrawing(),false,true,13.5);
    b.button(box(223,176,88,34),L"Modelos  ▾",A::Presets,true,false,false,13);
    b.button(box(318,176,49,34),L"Ímã",A::Magnetic,true,d.profile().magnets,false,13);
    b.button(box(374,176,76,34),L"Tela cheia",A::Focus,true,false,false,13);
    b.button(box(457,176,76,34),d.preview?L"Sair":L"Simular",A::Simulate,ok,bool(d.preview),false,13);
    b.button(box(540,176,148,34),d.isDrawing()?L"Cancelar desenho":L"+ Desenhar zona",
        A::DrawZone,true,d.isDrawing(),false,13.5);
    d.map=fitMap({44,231,686,571},d.surface().display);
    canvas(p,d,d.map,false);
    W guidance=L"Clique no notebook ou em uma zona para mover e redimensionar.";
    W summary;
    if(d.preview) {
        summary=d.preview->blocked?L"Limite":d.preview->onFront()?L"Notebook":L"Tela de trás";
        if(auto visiting=d.preview->onExtra())for(auto& screen:d.monitors())
            if(screen.area==visiting->guest)summary=L"Tela extra   ·   "+screen.name;
        summary+=L"   ·   "+std::to_wstring(d.preview->crossings)+L" passagem(ns)";
        guidance=L"Arraste o ponto verde ou use as setas. Pressione P para voltar.";
    } else if(d.isDrawing()) {
        summary=d.drawingNotebook()?L"Desenhe a posição do notebook":d.drawingBlock()?L"Novo bloqueio":L"Nova zona";
        guidance=L"Arraste de um canto ao outro. Esc cancela.";
    } else if(d.isPhysical()) {
        auto r=d.surface().holes.at(size_t(d.layer));
        summary=d.layer?L"Bloqueio "+std::to_wstring(d.layer):W(L"Notebook");
        if(d.setup.prefs.labels)summary+=L"   ·   "+dimensions(r)+L" px    ·    X "+
            percent((r.l-d.surface().display.l)/d.surface().display.width())+L"    Y "+
            percent((r.t-d.surface().display.t)/d.surface().display.height());
    } else if(d.drag && d.drag->moved) {
        auto r=d.drag->candidate;
        summary=dimensions(r)+L" px    ·    X "+num(r.l)+L"   Y "+num(r.t);
    } else {
        auto& profile=d.profile();
        summary=profile.modifier==Modifier::None?L"Arraste a janela e solte na zona.":
                L"Segure "+W(modifierText(profile.modifier))+L" e arraste a janela para encaixar.";
        if(!profile.enabled)summary=L"Encaixe desativado neste perfil.";
    }
    p.dot({52,594},4,d.isPhysical()&&!d.preview?pink:green);
    p.text(summary,box(65,580,618,27),14,white,true);
    if(d.preview || d.isDrawing() || !d.hint.empty() || d.drag) {
        p.text(d.hint.empty()?guidance:d.hint,box(44,606,645,27),13.5,!d.hint.empty()?warning:mid);
    } else {
        b.button(box(43,611,103,29),L"Notebook",A::SelectNotebook,true,d.isPhysical() && !d.layer,false,12.5);
        p.text(L"Zonas",box(162,610,43,30),13,mid,true);
        auto n=std::min<size_t>(9,d.profile().items.size());
        for(size_t i=0;i<n;++i) {
            const auto& z=d.profile().items[i];
            auto key=A(int(A::QuickZone)+int(i));auto r=box(211.+double(i)*34,611,29,29);
            d.controls.push_back({r,key});
            bool on=d.contains(z.id);
            auto tint=resolve(z,d.profile(),d.desk).valid()?z.color:warning;
            p.round(r,6,on?0x353445:d.hovered==key?hover:card,on?tint:line,on?1.8f:1.f);
            p.text(std::to_wstring(i+1),r,13.5,tint,true,centre);
            if(d.hovered==key) {
                W screen=z.front?L"Notebook":L"Atrás";
                if(!z.extra.empty()) {
                    auto ext=findScreen(d.monitors(),z.extra);
                    screen=ext?ext->name:L"Desconectada";
                }
                guidance=z.name+L"  ·  "+screen;
            }
        }
        bool over=d.hovered>=A::QuickZone;
        p.text(over?guidance:L"Tab alterna a seleção",box(518,610,168,30),12.3,mid,false,farEnd);
    }
    p.round(box(724,84,372,568),12,panel,line);
    p.round(box(740,99,340,42),9,bg);
    Text tabs[]={L"Seleção",L"Cursor",L"Encaixe",L"Perfis",L"Mesas"};
    for(int j=0;j<5;++j) {
        auto r=box(744+66.5*j,103,65.5,34);
        auto cmd=j==4?A::TabDesks:A(int(A::TabZone)+j);
        d.controls.push_back({r,cmd});
        bool active=int(cmd)-int(A::TabZone)==d.tab;
        if(active || d.hovered==cmd) p.round(r,6,active?hover:card);
        p.text(tabs[j],r,13,active?white:mid,true,centre);
    }
    if(!d.tab && d.isPhysical())objectTab(b);
    else if(!d.tab)zoneTab(b);
    else if(d.tab==1)cursorTab(b);
    else if(d.tab==2)layoutTab(b);
    else if(d.tab==3)profilesTab(b);
    else if(d.tab==5)desksTab(b);
    else if(d.tab==6)docksTab(b);
    else if(d.tab==7)photosTab(b);
    else optionsTab(b);
    p.fill(box(0,670,1120,74),panel);p.stroke({0,670},{1120,670},line);
    auto conflicts=problems(d.profile(),d.desk);
    p.dot({31,697},4,!ok || conflicts?warning:d.wasActive?green:mid);
    bool start=d.primary()==A::ApplyAndStart;
    W notice=d.wasActive?L"Salve para voltar a usar a mesa.":L"Posicione o notebook e ajuste as zonas no mapa.";
    if(d.tab==6 && d.extraScreen())notice=L"Confira a borda da TV. A linha verde indica a passagem.";
    if(d.tab==5)notice=L"Salvar define a mesa selecionada como padrão.";
    if(d.tab==7)notice=L"Salve e ative a mesa para usar os atalhos de foto.";
    if(d.preview)notice=L"Simulação ativa. Arraste o ponto verde. P para sair.";
    if(!d.profile().enabled)notice=L"Este perfil usa só o cursor. Ative as zonas em Encaixe.";
    if(!d.confirmed)notice=L"Atalho indisponível. Escolha outro em Opções.";
    if(d.liveKeys!=d.setup.prefs.keys)notice=L"Salve os atalhos e reative pela bandeja.";
    if(conflicts)notice=std::to_wstring(conflicts)+L" zona(s) sem espaço. O desenho será preservado.";
    if(!ok)notice=issueText(invalid);
    p.text(notice,box(43,683,572,26),14,!ok||conflicts||!d.confirmed?warning:white,true);
    p.text(L"Pausa de emergência   ·   "+chordName(d.liveKeys.stop),box(43,706,563,23),13,mid);
    const bool valid=ok && !d.isDrawing();
    if(start)b.button(box(627,686,147,42),L"Só salvar",A::Apply,valid);
    else if(d.tab!=1 && d.canStart())
        b.button(box(627,686,147,42),L"Testar 15 s",A::Trial,valid && !d.preview);
    b.button(box(793,686,121,42),L"Cancelar",A::Cancel);
    b.button(box(925,686,171,42),start?L"Salvar e ativar":
        (d.wasActive && d.canStart()?L"Salvar e voltar":L"Salvar"),d.primary(),valid,false,true);
    g.Restore(snap);
}
void paintCanvas(Gdiplus::Graphics& g,Draft& d,int w,int h) {
    g.Clear(color(bg));
    Paint p(g);canvas(p,d,{0,0,double(w),double(h)},true);
    if(d.full) {
        double x=std::max(8.,(w-752.)*.5);
        p.round(box(x,18,752,62),12,bg,line);
        p.text(L"SMB Display   /   "+d.profile().name,box(x+18,23,319,26),16,white,true);
        p.text(d.hint.empty()?(d.isDrawing()?L"Arraste para desenhar.":L"Arraste o notebook ou uma zona."):d.hint,
               box(x+18,48,542,25),14,d.hint.empty()?mid:warning);
        p.text(L"N  Desenhar     ·     F  Voltar     ·     Enter  Aplicar",box(x+325,22,409,27),15,pink,true,farEnd);
    }
}
} // namespace smb::zones
