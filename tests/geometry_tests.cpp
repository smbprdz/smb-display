#include "geometry.hpp"
#include "check.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <random>
using namespace smb;
namespace {
const Rect rear{-1200,-2000,2800,0},front{0,0,2000,1000};
const Calibration ref{{.3,.4,.7,.8},{.29,.39,.71,.83},{.28,.83,.72,1},true,{}};
const Layout g=makeLayout(rear,front,ref,{});
bool near(double a,double b,double e=.0001) { return std::abs(a-b)<=e; }
Result go(Point from,Point d,const Layout& layout=g) {
    Motion s;
    auto r=move(layout,s,from,d);
    CHECK(layout.visible(r.position)); return r;
}
void portals() {
    for (double f:{.0001,.125,.25,.5,.75,.9999}) {
        for(bool left:{true,false}) {
            double sign=left?-1.:1.;
            Point start{left?.5:1999.5,1000*f};
            auto out=go(start,{sign*10.5,0});
            CHECK(out.crossings==1 && out.portal==(left?Edge::Left:Edge::Right));
            CHECK(near(out.position.x,(left?-40:1640)+sign*8));
            CHECK(near(out.position.y,-1200+800*f));
            auto in=go(out.position,{-sign*8.4,0});
            CHECK(in.crossings==1 && near(in.position.x,start.x) && near(in.position.y,start.y));
        }
        auto out=go({2000*f,.5},{0,-10.5});
        CHECK(out.crossings==1 && out.portal==Edge::Top);
        CHECK(near(out.position.x,1600*f) && near(out.position.y,-1228));
        auto in=go(out.position,{0,8.4});
        CHECK(in.crossings==1 && near(in.position.x,2000*f) && near(in.position.y,.5));
    }
}
void diagonalAndVelocity() {
    auto r=go({10,410},{-40,-80});
    CHECK(near(r.position.x,-64) && near(r.position.y,-936));
    auto a=go({-120,-900},{2000,0});
    CHECK(a.crossings==2 && near(a.position.x,1960));
    auto corner=go({10,10},{-20,-20});
    CHECK(corner.portal==Edge::Top && corner.crossings==1);
    CHECK(near(corner.position.x,-8) && near(corner.position.y,-1228));
    auto exact=go({-50,-1230},{20,20});
    CHECK(exact.stopped && !exact.crossings);
    Layout gain=g;gain.tuning.speed=2;
    auto fast=go({5,500},{-10,0},gain);
    CHECK(near(fast.position.x,-48));
    auto back=go(fast.position,{16,0},gain);
    CHECK(near(back.position.x,5));
}
void nativeSeamAndSlide() {
    auto x=go({1800,-10},{10,50});
    CHECK(near(x.position.x,1810) && x.position.y<0 && x.stopped);
    auto base=go({-100,-100},{200,5});
    CHECK(base.position.x<-80 && near(base.position.y,-95));
    CHECK(go({500,999},{0,90}).stopped);
    auto closed=g;closed.tuning.portals={false,false,false};
    CHECK(go({30,32},{-80,0},closed).stopped);
    CHECK(go({700,3},{0,-10},closed).stopped);
    CHECK(go({-60,-980},{50,0},closed).stopped);
    CHECK(go({1700,-980},{-100,0},closed).stopped);
    CHECK(go({500,-1300},{0,100},closed).stopped);
    CHECK(go({500,500},{0,0}).adjusted==false);
}
void impossibleConfigurations() {
    CHECK(validate(rear,front,ref,{})==Issue::Ok);
    CHECK(validate(front,front,ref,{})==Issue::Screen);
    auto c=ref;c.face.l=.1;
    CHECK(validate(rear,front,c,{})==Issue::Containment);
    c=ref;c.extra={{.27,.44,.31,.56}};
    CHECK(validate(rear,front,c,{})==Issue::Block);
    c=ref;c.frame.l=0;
    CHECK(validate(rear,front,c,{})==Issue::Portal);
    c=ref;c.base.b=std::numeric_limits<double>::quiet_NaN();
    CHECK(validate(rear,front,c,{})==Issue::Rectangle);
    Tuning t;t.speed=0;
    CHECK(validate(rear,front,ref,t)==Issue::Parameters);
    c=ref;c.extra.resize(17);
    CHECK(validate(rear,front,c,{})==Issue::Rectangle);
    t={};t.portals={false,false,false};c=ref;c.extra={{0,0,1,1}};
    CHECK(validate(rear,front,c,t)==Issue::Block);
}
void noBounce() {
    auto a=g;a.tuning.threshold=2;
    Motion s;
    Point p{.5,500};
    for(int i=0;i<2;i++){
        auto q=move(a,s,p,{-1,0});p=q.position;CHECK(q.stopped && a.front.has(p));
    }
    auto x=move(a,s,p,{-1,0});
    CHECK(x.crossings==1);
    auto r=move(a,s,x.position,{1,0});
    CHECK(!r.crossings && a.rear.has(r.position));
    auto k=move(a,s,r.position,{4,0});
    CHECK(k.crossings==1 && a.front.has(k.position));
    Point b{10.5,50.5};
    for(int j=0;j<10;++j) b=move(a,s,b,{.15,.05}).position;
    CHECK(near(b.x,12) && near(b.y,51));
}
void gainAndResidual() {
    Motion s;
    auto a=g;a.tuning.speed=.5;
    Point p{-200.5,-1777.5};
    auto v=advance(a,s,p,{1,0});
    CHECK(near(v.position.x,-200.));
    auto q=advance(a,s,v.position,{1,0});
    CHECK(q.adjusted && near(q.position.x,-199.5));
    auto frontMove=advance(a,s,{120,400},{12,11});
    CHECK(!frontMove.adjusted && frontMove.position==Point{132,411});
    a.tuning.speed=1.5;
    auto rearMove=advance(a,s,p,{10,10});
    CHECK(rearMove.adjusted && near(rearMove.position.x,p.x+15));
    auto crossing=advance(a,s,{4,420},{-20,0});
    CHECK(crossing.crossings==1 && near(crossing.position.x,a.frame.l-19.2));
    auto inverse=advance(a,s,crossing.position,{16,0});
    CHECK(inverse.crossings==1 && near(inverse.position.x,4));
}
void overlappingMasks() {
    auto c=ref;c.extra={{.02,.02,.20,.14},{.06,.05,.10,.23}};
    auto a=makeLayout(rear,front,c,{});
    auto r=go({-900,-1800},{1,1},a);
    CHECK(!a.hidden(r.position) && r.adjusted);
    auto v=go({-1100,-1990},{400,500},a);
    CHECK(v.stopped && !a.hidden(v.position));
    auto t=go({-1150,-1960},{30,-1},a);
    CHECK(!t.crossings);
}
void scaleAndFuzz() {
    std::mt19937 rng(624510);
    for(auto host:{Rect{-5120,0,0,2160},Rect{-377,-2160,3463,0},Rect{0,-768,1366,0}}) {
        auto c=ref;c.extra={{0,.2,.15,.34}};
        auto a=makeLayout(host,front,c,{});
        CHECK(validate(host,front,c,{})==Issue::Ok);
        std::uniform_real_distribution<double> x(-3900,3900);
        Point p=front.centre(); Motion s;
        for(int i=0;i<40000;++i) {
            auto r=move(a,s,p,{x(rng),x(rng)});
            CHECK(a.visible(r.position));
            CHECK(a.visible({std::floor(r.position.x)+.5,std::floor(r.position.y)+.5}));
            CHECK(r.crossings<=3);
            p=r.position;
        }
    }
}
void geometryBench() {
    using clock=std::chrono::steady_clock;
    auto a=g;
    for(unsigned i=0;i<maxBlocks;++i) a.extra.push_back({-1100.+i*30,-1900,-1090.+i*30,-1810});
    Motion s;
    std::array<double,200> batches{};
    double checksum=0;
    Point p{510.5,600.5};
    std::mt19937 gen(4267);
    std::array<Point,1024> deltas;
    for(auto& d:deltas) d={int(gen()%2801)-1400.,int(gen()%2801)-1400.};
    for(double& v:batches) {
        auto start=clock::now();
        for (auto d:deltas) {p=move(a,s,p,d).position;checksum+=p.y;}
        v=std::chrono::duration<double,std::micro>(clock::now()-start).count()/deltas.size();
    }
    double total=0;
    for(double x:batches) total+=x;
    std::sort(batches.begin(),batches.end());
    std::printf("geometry: 204800 steps 16 masks mean %.4f us/event batch-p95 %.4f max %.4f sum %.1f\n",
        total/batches.size(),batches[189],batches.back(),checksum);
    CHECK(std::isfinite(checksum));
    CHECK(total/batches.size()<100);
}
} // namespace
#if defined(_WIN32) && !defined(SMB_GEOMETRY_ONLY)
#include <winrt/base.h>
void configTests();
void safetyTests();
void editorTests();
void studioTests();
void snapTests();
void deskTests();
#endif
void zoneTests();
int main() try {
    std::setvbuf(stdout,nullptr,_IONBF,0);
    RUN(portals);RUN(diagonalAndVelocity);RUN(nativeSeamAndSlide);
    RUN(impossibleConfigurations);RUN(noBounce);RUN(gainAndResidual);RUN(overlappingMasks);
    RUN(scaleAndFuzz);RUN(geometryBench);zoneTests();
#if defined(_WIN32) && !defined(SMB_GEOMETRY_ONLY)
    // Mirror the application: keep one STA for the full lifetime of WinRT factories.
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    configTests(); safetyTests(); editorTests(); studioTests(); snapTests(); deskTests();
    winrt::uninit_apartment();
#endif
    std::printf("PASS %d cases / %d assertions\n",cases,assertions);
    return 0;
} catch(const std::exception& e) {
    std::fprintf(stderr,"FAIL %s\n",e.what());return 1;
}
