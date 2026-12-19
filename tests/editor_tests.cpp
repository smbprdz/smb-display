#include "zone_editor.hpp"
#include "check.hpp"
#include <cmath>
#include <filesystem>
#include <algorithm>
using namespace smb;
using namespace smb::zones;
using A=Action;
namespace {
Screens demo() {
    Screen a,b;a.name=L"Tela principal";b.name=L"Monitor externo";
    a.area=a.work={0,0,1920,1080};a.id="0123456789abcdef";a.primary=true;
    b.area=b.work={-830,-2160,3010,0};b.id="fedcba9876543210";
    return {a,b};
}
void oneNotebook() {
    auto screens=demo();auto original=defaults(screens);
    Draft d(original,screens,starter(workspace(original,screens)));
    auto before=d.book;
    auto point=[&](double x,double y){auto r=d.desk.get(false).display;return Point{r.l+x*r.width(),r.t+y*r.height()};};
    d.action(A::Redraw);CHECK(d.drawingNotebook() && d.isPhysical());
    d.begin(point(.70,.99),{3,3},false);d.track(point(.35,.55),true);d.finish();
    CHECK(!d.isDrawing() && d.layer==Notebook && d.setup.physical.extra.empty());
    auto g=compile(d.setup,screens);
    CHECK(g.face==g.frame && !g.baseOn && g.extra.empty());
    CHECK(!g.hidden({g.frame.l-3,g.frame.b-1}));
    CHECK(g.hidden({g.frame.l+3,g.frame.b-1}));
    for(int i=0;i<3;++i) {
        Point from=i==0?Point{.5,1078.5}:i==1?Point{1919.5,1078.5}:Point{960.5,.5};
        Point delta=i==0?Point{-5,0}:i==1?Point{5,0}:Point{0,-5};
        Motion state;auto out=advance(g,state,from,delta);
        CHECK(out.crossings==1 && index(out.portal)==unsigned(i));
        CHECK(g.rear.has(out.position) && !g.hidden(out.position));
        state.reset();auto back=advance(g,state,out.position,delta*(-1));
        CHECK(back.crossings==1 && g.front.has(back.position));
    }
    auto after=d.setup;
    d.undo();CHECK(d.setup==original && d.book==before);
    d.redo();CHECK(d.setup==after && d.book==before);
    d.action(A::Redraw);
    d.begin(point(.2,.4),{3,3},false);d.track(point(.2,.4));d.finish();
    CHECK(d.setup==after);
    d.action(A::Redraw);
    d.begin(point(.1,.4),{3,3},false);d.track(point(.28,.7));d.finish(false);
    CHECK(d.setup==after);
    d.action(A::Simulate);CHECK(d.preview && d.preview->onFront());
    d.previewStart(point(.50,.985));d.previewDrag(point(.21,.985));
    CHECK(!d.preview->onFront() && d.preview->crossings==1);
    d.previewDrag(point(.50,.985));CHECK(d.preview->onFront());
    d.action(A::Simulate);CHECK(d.setup==after);
}
void directEdit() {
    auto displays=demo();
    Editor e(defaults(displays),displays);
    auto before=e.draft;
    e.begin({.5,.6},Pan);e.track({.5,.6});e.finish();
    CHECK(e.draft==before && !e.canUndo());
    CHECK(e.hit({.3,.45},{.01,.01})==(North|West));
    CHECK(e.hit({.42,.65},{.01,.01})==Pan);
    CHECK(e.hit({.3,1.},{.01,.01})==(West|South));
    CHECK(e.hit({.1,.05},{.01,.01})==Outside);
    e.begin({.4,.5},Pan);e.track({.34,.45});e.finish();
    CHECK(e.canUndo() && !e.canRedo() && e.issueNow()==Issue::Ok);
    CHECK(std::abs(e.draft.physical.notebook.b-.95)<.00001);
    CHECK(std::abs(e.draft.physical.notebook.l-.24)<.00001);
    auto moved=e.draft;
    e.undo();CHECK(e.draft==before);
    e.redo();CHECK(e.draft==moved);
    e.select(Notebook);e.nudge(West,1,0);
    CHECK(std::abs((e.selected().l-moved.physical.notebook.l)*3840.-1.)<.00001);
    e.nudge(South,0,1);
    CHECK(std::abs((e.selected().b-moved.physical.notebook.b)*2160.-1.)<.00001);
    e.nudge(Pan,1,0);
    CHECK(e.issueNow()==Issue::Ok);
    auto original=e.draft;
    e.begin({.22,.93},Pan);e.track({.24,.94});e.finish(false);
    CHECK(e.draft==original);
    e.restore();CHECK(e.draft==before);
    e.switchScreen(false);CHECK(e.draft.front==before.rear);
    e.undo();CHECK(e.draft==before);
    e.switchScreen(true);CHECK(e.draft.front==before.rear);
}
void extraMasksAndSettings() {
    auto screens=demo();auto settings=defaults(screens);
    Draft ui(settings,screens,starter(workspace(settings,screens)));
    auto pt=[&](double x,double y){auto a=ui.surface().display;return Point{a.l+x*a.width(),a.t+y*a.height()};};
    ui.action(A::AddBlock);CHECK(ui.drawingBlock());
    ui.begin(pt(.14,.15),{1,1},false);ui.track(pt(.04,.04));ui.finish();
    CHECK(ui.setup.physical.extra.size()==1 && ui.layer==Extra);
    CHECK(ui.validity()==Issue::Ok);
    ui.action(A::Erase);CHECK(ui.setup.physical.extra.empty());
    ui.undo();CHECK(ui.layer==Extra);
    ui.action(A::AddBlock);
    ui.begin(pt(.28,.5),{1,1},false);ui.track(pt(.34,.60));ui.finish();
    CHECK(ui.validity()==Issue::Block);
    ui.action(A::PassLeft);CHECK(ui.validity()==Issue::Ok);
    ui.selectPhysical(Extra);CHECK(ui.layer==Extra);
    ui.action(A::RemoveBlock);CHECK(ui.setup.physical.extra.size()==1);
    ui.action(A::GainMore);CHECK(ui.setup.tuning.speed==1.05);
    ui.action(A::ForceMore);CHECK(ui.setup.tuning.threshold==.5);
    ui.action(A::LockLess);CHECK(ui.setup.tuning.hysteresis==1.5);
    ui.action(A::SelectNotebook);CHECK(ui.layer==Notebook);
    ui.action(A::PauseFull);CHECK(!ui.setup.prefs.pauseFullScreen);
    ui.action(A::Raw);CHECK(!ui.setup.prefs.rawEdges);
    auto next=ui.setup;next.prefs.keys.edit.key=VK_F7;ui.setSetup(next);
    CHECK(ui.setup.prefs.keys.edit.key==VK_F7);
    next.prefs.keys.stop.mods=3;ui.setSetup(next);
    CHECK(ui.setup.prefs.keys.stop.mods!=7);
    ui.action(A::ResetPhysical);CHECK(ui.setup.physical==settings.physical && ui.setup.tuning==settings.tuning);
    CHECK(ui.setup.prefs==next.prefs);
    ui.chooseApp(L"Estudio.exe");CHECK(ui.setup.prefs.pauseApps.size()==1);
    ui.chooseApp(L"estudio.EXE");CHECK(ui.setup.prefs.pauseApps.size()==1);
    ui.action(A::RemoveApp);CHECK(ui.setup.prefs.pauseApps.empty());
    ui.chooseMonitor(true,0);CHECK(ui.setup.rear==settings.front);
    ui.undo();CHECK(ui.setup.rear==settings.rear);
}
void safePreview() {
    auto screens=demo();auto settings=defaults(screens);
    Draft ui(settings,screens,starter(workspace(settings,screens)));
    ui.action(A::Simulate);
    CHECK(ui.preview && ui.preview->onFront());
    auto& preview=*ui.preview;
    preview.start({.4,.65});preview.drag({.2,.65});
    CHECK(preview.crossings==1 && !preview.onFront());
    preview.drag({.4,.65});
    CHECK(preview.crossings==2 && preview.onFront());
    preview.start({.52,.6});preview.drag({.52,.25});
    CHECK(!preview.onFront() && preview.crossings==1);
    preview.start({.31,.5});preview.drag({.84,.5});
    CHECK(!preview.onFront());
    auto saved=ui.setup;
    ui.action(A::Simulate);CHECK(!ui.preview && ui.setup==saved);
    ui.action(A::Simulate);ui.action(A::PassTop);CHECK(!ui.preview);
}
void oneMapHistory() {
    auto screens=demo();auto cfg=defaults(screens);auto desk=workspace(cfg,screens);
    Draft ui(cfg,screens,examples(desk));
    CHECK(ui.isPhysical() && ui.layer==Notebook && ui.selection.empty());
    auto original=static_cast<const DeskState&>(ui);
    auto center=desk.get(false).holes.front().centre();
    auto left=resolve(ui.profile().items.front(),ui.profile(),ui.desk).area;
    ui.begin(center,{3,3},false);ui.track(center+Point{96,-45},true);
    auto shifted=ui.setup;
    CHECK(ui.setup!=original.setup && ui.book==original.book);
    CHECK(ui.desk.get(false).holes[0].l==left.r+96);
    auto adapt=resolve(ui.profile().items[0],ui.profile(),ui.desk);
    CHECK(adapt.valid() && adapt.area.r==left.r+96);
    ui.finish();
    auto z0=adapt.area.centre();
    ui.begin(z0,{2,2},false);ui.finish();
    CHECK(!ui.isPhysical() && ui.selected()->id==1);
    ui.rename(L"Áudio",false);
    auto renamed=static_cast<const DeskState&>(ui);
    CHECK(ui.setup==shifted && ui.book!=original.book);
    auto top=ui.desk.get(false).holes.front();
    Point edge{top.centre().x,top.t+.5};
    ui.begin(edge,{3,3},false);ui.track(edge+Point{0,30},true);ui.finish();
    CHECK(ui.isPhysical() && ui.desk.get(false).holes[0].t==top.t+30);
    ui.undo();CHECK(static_cast<const DeskState&>(ui)==renamed);
    ui.undo();CHECK(ui.setup==shifted && ui.book==original.book);
    ui.undo();CHECK(static_cast<const DeskState&>(ui)==original);
    ui.redo();ui.redo();CHECK(static_cast<const DeskState&>(ui)==renamed);
    ui.selectPhysical(Notebook);ui.nudge(3,0,false);CHECK(ui.setup!=renamed.setup);
    ui.undo();CHECK(ui.setup==renamed.setup);
    ui.begin(ui.desk.get(false).holes.front().centre(),{3,3},false);
    ui.track(center+Point{40,-60},true);ui.cancelGesture();
    CHECK(!ui.isDragging() && ui.setup==renamed.setup && ui.book==renamed.book);
    ui.cycleAll(1);CHECK(ui.layer==-1 && ui.selected());
    ui.cycleAll(-1);CHECK(ui.isPhysical());
    ui.action(A::TopMore);
    CHECK(ui.desk.get(false).holes[0].t==top.t+1);
    ui.action(A::Front);CHECK(ui.front && !ui.isPhysical());
    ui.action(A::SelectNotebook);CHECK(!ui.front && ui.isPhysical());
    ui.action(A::DrawZone);ui.begin(center,{1,1},false);
    CHECK(!ui.isDragging() && !ui.hint.empty());
    ui.cancelGesture();
    ui.action(A::Rear);auto before=ui.setup;ui.begin(center,{5,5},false);
    ui.track(center,false);ui.finish();CHECK(ui.setup==before);
    ui.changeDesk(original);CHECK(ui.setup==cfg && ui.book==original.book);
    ui.action(Action(int(Action::QuickZone)+3));
    CHECK(ui.front && ui.selected() && ui.selected()->front);
    ui.action(Action::QuickZone);CHECK(!ui.front && ui.selected() && ui.selected()->id==1);
    ui.action(Action(int(Action::QuickZone)+1),true);
    CHECK(ui.selection.size()==2);
    ui.action(Action::SelectNotebook);CHECK(ui.isPhysical() && !ui.front && ui.selection.empty());
}
} // namespace
void editorTests(){RUN(oneNotebook);RUN(directEdit);RUN(extraMasksAndSettings);RUN(safePreview);RUN(oneMapHistory);}
