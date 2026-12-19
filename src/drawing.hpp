#pragma once
#include "ui.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cwchar>
#include <memory>
#include <stdexcept>

namespace smb::drawing {
namespace gd=Gdiplus;
using Ink=unsigned;
using W=std::wstring;
using Text=std::wstring_view;
constexpr Ink bg=0x101216,panel=0x181c23,card=0x1e232d,line=0x303744,hover=0x282f3c;
constexpr Ink pink=0xf09bc9,action=0xb82f75,soft=0x362336,green=0x7ed4ad,sky=0x93c8f8;
constexpr Ink white=0xedf0f6,mid=0xaab4c6,dim=0x788599,warning=0xffb483;
constexpr auto centre=gd::StringAlignmentCenter,farEnd=gd::StringAlignmentFar;
inline gd::Color color(Ink n,BYTE alpha=255) {return gd::Color((unsigned(alpha)<<24)|n);}
inline Rect box(double x,double y,double w,double h) { return {x,y,x+w,y+h}; }
inline Rect inset(Rect r,double n) {return {r.l+n,r.t+n,r.r-n,r.b-n};}
inline gd::RectF rect(Rect r) {return {float(r.l),float(r.t),float(r.width()),float(r.height())};}
inline W num(double n,int precision=0) {
    wchar_t a[64]{};
    swprintf_s(a,L"%.*f",precision,n);
    W s(a);std::replace(s.begin(),s.end(),L'.',L',');return s;
}
inline W percent(double x) {return num(x*100,1)+L"%";}
inline W dimensions(Rect r) { return num(r.width())+L" × "+num(r.height()); }
struct Paint {
    gd::Graphics& g;
    gd::FontFamily family{L"Segoe UI"};
    gd::FontFamily semibold{L"Segoe UI Semibold"};
    explicit Paint(gd::Graphics& gr):g(gr) {
        g.SetSmoothingMode(gd::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(gd::TextRenderingHintAntiAliasGridFit);
        g.SetPixelOffsetMode(gd::PixelOffsetModeHalf);
    }
    void fill(Rect r,Ink ink,BYTE a=255) {
        if(r.width()<=0 || r.height()<=0) return;
        gd::SolidBrush b(color(ink,a));g.FillRectangle(&b,rect(r));
    }
    void stroke(Point p,Point q,Ink ink,float size=1.f,BYTE alpha=255) {
        gd::Pen pen(color(ink,alpha),size);
        pen.SetLineCap(gd::LineCapRound,gd::LineCapRound,gd::DashCapRound);
        g.DrawLine(&pen,float(p.x),float(p.y),float(q.x),float(q.y));
    }
    void round(Rect r,double radius,Ink ink,Ink border=0,float thickness=1.f,BYTE opacity=255) {
        if(r.width()<=0 || r.height()<=0) return;
        auto d=float(std::min({radius*2,r.width(),r.height()}));
        auto a=rect(r);gd::GraphicsPath path;
        if(d<=.5f) path.AddRectangle(a);
        else {
            path.AddArc(a.X,a.Y,d,d,180.f,90.f);
            path.AddArc(a.GetRight()-d,a.Y,d,d,270.f,90.f);
            path.AddArc(a.GetRight()-d,a.GetBottom()-d,d,d,0.f,90.f);
            path.AddArc(a.X,a.GetBottom()-d,d,d,90.f,90.f);
            path.CloseFigure();
        }
        if(opacity) {gd::SolidBrush b(color(ink,opacity));g.FillPath(&b,&path);}
        if(border) {gd::Pen p(color(border),thickness);g.DrawPath(&p,&path);}
    }
    void dot(Point p,double radius,Ink ink) {
        gd::SolidBrush b(color(ink));g.FillEllipse(&b,rect(box(p.x-radius,p.y-radius,2*radius,2*radius)));
    }
    void text(Text s,Rect r,double size,Ink ink,bool bold=false,gd::StringAlignment align=gd::StringAlignmentNear) {
        if(s.empty() || r.width()<1 || r.height()<1) return;
        gd::Font font(bold?&semibold:&family,float(size),gd::FontStyleRegular,gd::UnitPixel);
        gd::SolidBrush b(color(ink));gd::StringFormat fmt(gd::StringFormatFlagsNoWrap);
        fmt.SetAlignment(align);fmt.SetLineAlignment(centre);fmt.SetTrimming(gd::StringTrimmingEllipsisCharacter);
        g.DrawString(s.data(),int(s.size()),&font,rect(r),&fmt,&b);
    }
    void hatching(Rect r,Ink ink,double step) {
        if(r.width()<1 || r.height()<1) return;
        auto snap=g.Save();g.SetClip(rect(r),gd::CombineModeIntersect);
        for(double x=r.l-r.height();x<r.r;x+=step)
            stroke({x,r.b},{x+r.height(),r.t},ink,1.f,63);
        g.Restore(snap);
    }
    void monitor(Rect r,Ink ink,float width=1.6f) {
        auto m=r.centre();
        round({r.l,r.t,r.r,r.b-4},2,0,ink,width,0);
        stroke({m.x,r.b-4},{m.x,r.b},ink,width);
        stroke({m.x-4,r.b},{m.x+4,r.b},ink,width);
    }
    void cross(Point p,Ink c,double b) {
        stroke({p.x-b,p.y-b},{p.x+b,p.y+b},c,1.7f);
        stroke({p.x-b,p.y+b},{p.x+b,p.y-b},c,1.7f);
    }
    void arrow(Point p,bool horizontal,Ink ink,double k) {
        Point a=horizontal?Point{k,0}:Point{0,k},b=horizontal?Point{0,k*.42}:Point{k*.42,0};
        stroke(p-a,p+a,ink,2.f);
        for(double j:{1.,-1.}) {
            stroke(p+a*j,p+a*(j*.58)+b,ink,2.f);
            stroke(p+a*j,p+a*(j*.58)-b,ink,2.f);
        }
    }
};
inline void mark(Paint& p,Rect r) {
    auto scaled=[&](Rect n){return project(r,n);};
    double k=r.width();
    p.round(r,.23*k,action);
    p.round(scaled({.13,.19,.87,.69}),.07*k,0,white,float(k*.058),0);
    p.round(scaled({.34,.47,.83,.81}),.05*k,action,0,1.f);
    p.round(scaled({.40,.54,.80,.81}),.035*k,white);
    p.stroke({r.l+.33*k,r.t+.84*k},{r.l+.87*k,r.t+.84*k},white,float(.045*k));
}
} // namespace smb::drawing
