#include "zones.hpp"
#include "check.hpp"
#include <algorithm>
#include <random>
namespace {
using namespace smb;
using namespace smb::zones;
Desk sampleDesk() {
    return {{{Surface{{-1200,-2000,2800,0},{-1200,-2000,2800,-40},{{200,-1000,1700,0}}},
              Surface{{0,0,2000,1000},{0,0,2000,952},{}}}}};
}
void deskGeometry() {
    auto d=sampleDesk();Profile p;
    preset(p,d,false,Preset::Columns);preset(p,d,true,Preset::Columns);
    CHECK(p.items.size()==4 && problems(p,d)==0);
    auto a=resolve(p.items[0],p,d);auto b=resolve(p.items[1],p,d);
    CHECK(a.area==Rect{-1200,-2000,200,-40});
    CHECK(b.area==Rect{200,-2000,1700,-1000});
    CHECK(a.frame.r+12==b.frame.l && a.frame.t==-1992);
    CHECK(at(p,d,{0,-450})->id==1);
    CHECK(at(p,d,{220,-1999})->id==2);
    CHECK(at(p,d,{225,-999})==nullptr);
    CHECK(at(p,d,{2020,-700})->id==3);
    CHECK(at(p,d,{10,420})->id==4);
    CHECK(!at(p,d,{5,995}));
    CHECK(shellFrame({0,0,100,100},{8,1,8,8})==Rect{-8,-1,108,108});
    auto count=p.items.size();
    CHECK(!add(p,d,false,{0,-1800,1200,-200},Anchor::Fixed));
    CHECK(count==p.items.size());
    auto m=magnet(p,d,false,0,{-550,-1950,196,-1200},4,10);
    CHECK(m.r==200 && m.l==-550);
    auto part=magnet(p,d,false,0,{-1195,-1996,105,-1200},0,10);
    CHECK(part.l==-1200 && part.t==-2000 && part.width()==1300);
    preset(p,d,false,Preset::Header);
    CHECK(p.items.size()==4 && !problems(p,d));
    CHECK(at(p,d,{1600,-1001})->anchor==Anchor::AboveAll);
    CHECK(at(p,d,{80,-1000})->anchor==Anchor::LeftLow);
}
void anchoredLayout() {
    auto d=sampleDesk();Profile p;
    preset(p,d,false,Preset::Columns);
    auto copy=p;
    auto& s=d.displays[0];
    s.holes[0]={125,-1300,1750,0};
    CHECK(!problems(p,d) && p==copy);
    CHECK(resolve(p.items[0],p,d).area.r==125);
    CHECK(resolve(p.items[1],p,d).area.b==-1300);
    CHECK(resolve(p.items[2],p,d).area.l==1750);
    auto a=p.items[0];a.locked=true;CHECK(resolve(a,p,d).problem==Problem::Hidden);
    p.items[1].aspect=true;
    auto t=resolve(p.items[1],p,d);
    CHECK(t.valid() && t.area.width()/t.area.height()==1.5);
    changeAdaptation(p,d,false);auto base=resolve(p.items[1],p,d);
    s.holes[0].t=-1500;
    CHECK(resolve(p.items[1],p,d).area==base.area && problems(p,d)>0);
    s.holes[0].t=-1300;
    changeAdaptation(p,d,true);CHECK(!problems(p,d));
    s.holes.push_back({-800,-450,-400,-100});
    CHECK(problems(p,d)==1 && p.items.size()==3);
    CHECK(!at(p,d,{-530,-310}));
    Zone fixed;fixed.front=true;
    bind(fixed,d.get(true),{1600,652,2000,952},Anchor::LowerRight);
    d.displays[1].work={0,0,1800,800};
    CHECK(resolve(fixed,p,d).area==Rect{1400,500,1800,800});
}
void layoutOperations() {
    auto d=sampleDesk();Profile p;unsigned created=0;
    auto id=add(p,d,true,d.get(true).work,Anchor::Relative);
    CHECK(id);
    CHECK(split(p,d,id,true,.25)==Problem::Ok);
    auto other=p.items.back().id;
    CHECK(resolve(p.items[0],p,d).area.width()==500);
    CHECK(distribute(p,d,{id,other},true)==Problem::Ok);
    CHECK(resolve(p.items[0],p,d).area.width()==1000);
    CHECK(merge(p,d,id,other)==Problem::Ok && p.items.size()==1);
    CHECK(duplicate(p,d,id,created)==Problem::Ok && created!=id);
    auto* z=lookup(p,created);CHECK(z);z->locked=true;
    CHECK(split(p,d,created,true)==Problem::Locked);
    CHECK(merge(p,d,id,created)==Problem::Locked);
    CHECK(remove(p,created)==Problem::Locked);
    CHECK(distribute(p,d,{id,created},false)==Problem::Locked);
    z->locked=false;p.rules.push_back({L"editor.exe",created});
    CHECK(merge(p,d,id,created)==Problem::Ok && p.rules[0].zone==id);
    CHECK(remove(p,id)==Problem::Ok && p.rules.empty());
    preset(p,d,false,Preset::Columns);
    auto original=p;
    CHECK(merge(p,d,p.items[0].id,p.items[2].id)==Problem::Incompatible && p==original);
    CHECK(distribute(p,d,{p.items[0].id,p.items[2].id},true)==Problem::Hidden && p==original);
    preset(p,d,true,Preset::Thirds);
    CHECK(!problems(p,d) && p.items.size()==6);
    Profile test;
    id=add(test,d,true,{20,20,550,430},Anchor::Relative);
    CHECK(duplicate(test,d,id,created)==Problem::Ok);
    CHECK(!resolve(test.items[0],test,d).area.overlaps(resolve(test.items[1],test,d).area));
}
void zoneProperties() {
    auto d=sampleDesk();Profile p;
    preset(p,d,false,Preset::Columns);
    std::mt19937 r(342543);
    for(int i=0;i<5000;++i) {
        d.displays[0].holes[0]={-1100.+r()%2350,-1980.+r()%1800,1400.+r()%1350,0};
        p.gap=int(r()%65);p.margin=int(r()%75);
        for(auto& z:p.items) {
            auto t=resolve(z,p,d);
            if(t.valid()) {
                CHECK(t.area.includes(t.frame) && d.get(false).clear(t.frame));
                CHECK(at(p,d,t.frame.centre())->id==z.id);
            } else CHECK(!t.valid() && !problemText(t.problem).empty());
        }
    }
}
}
void zoneTests(){RUN(deskGeometry);RUN(anchoredLayout);RUN(layoutOperations);RUN(zoneProperties);}
