#pragma once
// Port of Cloud Lab's engine/forms.mjs and engine/library.mjs (ca81df1).
// Copyright (c) 2026 Lovis Odin. Used under the MIT License.
// https://github.com/lovisdotio/cloud-lab
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace GrassCloud
{
constexpr int Width=112, Height=80, Depth=112;

struct Recipe
{
    float spanX,spanY,spanZ,center,extinction;
};

struct Form
{
    // X runs fastest. The vertical axis is Y in Cloud Lab's kilometre space.
    std::vector<uint8_t> data;
    std::array<float,3> offset;
};

namespace detail
{
// Keep the seed recipes in double precision through the byte quantization.
// The public constants and the noise offsets correspond to float uniforms.
struct Spec
{
    double spanX,spanY,spanZ,center,extinction;
    constexpr operator Recipe() const
    {
        return {float(spanX),float(spanY),float(spanZ),float(center),float(extinction)};
    }
};
inline constexpr Spec Specs[]={
    {11.6,7.5,11.6,2,36}, {21,14,17,5,24}, {24,9,17,3,2.25}, {16,8,12,2,19},
    {21,9,21,2.2,19}, {21,6,21,1.1,20}, {23,12,21,3.3,27}, {24,7,24,1.3,21}
};

struct Puff
{
    // Passing a braced initializer to puff() sequences all random draws
    // left to right, including several independent radii in a single lobe.
    double x,y,z,rx,ry,rz,k=.095;
};

class Scaffold
{
    Form form;
    uint32_t state;
    double sx,sy,sz,center;

    double random()
    {
        state+=0x6d2b79f5u;
        uint32_t v=(state^(state>>15))*(1u|state);
        v^=v+(v^(v>>7))*(61u|v);
        return double(v^(v>>14))/4294967296.;
    }

    double jitter(double amount) { return (2*random()-1)*amount; }
    static double square(double x) { return x*x; }

    void puff(Puff p)
    {
        constexpr double gain=127.5/.84;
        const double r=std::min({p.rx,p.ry,p.rz});
        const double rel=1+std::min(.86,.49/r),limit=rel*rel;
        const double width=p.k*gain,scale=gain*r;
        const double cx=p.x*sx+Width*.5-.5,cy=(p.y-center)*sy+Height*.5-.5,cz=p.z*sz+Depth*.5-.5;
        const double ax=p.rx*sx,ay=p.ry*sy,az=p.rz*sz;
        const int x0=std::max(0,int(std::floor(cx-ax*rel))),x1=std::min(Width,int(std::ceil(cx+ax*rel))+1);
        const int y0=std::max(0,int(std::floor(cy-ay*rel))),y1=std::min(Height,int(std::ceil(cy+ay*rel))+1);
        const int z0=std::max(0,int(std::floor(cz-az*rel))),z1=std::min(Depth,int(std::ceil(cz+az*rel))+1);
        if(x0>=x1 || y0>=y1 || z0>=z1) return;

        // Reuse squared radii down each slice. Around the nearest X sample,
        // a slice only widens and then narrows. Carrying both edge positions
        // forward avoids scanning the empty corners on every row.
        std::array<double,Width> dx;
        std::array<double,Height> dy;
        for(int x=x0;x<x1;++x) dx[x]=square((x-cx)/ax);
        for(int y=y0;y<y1;++y) dy[y]=square((y-cy)/ay);
        const int middle=std::clamp(int(cx+.5),x0,x1-1);
        for(int z=z0;z<z1;++z)
        {
            const double dz=square((z-cz)/az);
            int first=middle,last=middle+1;
            double previous=limit;
            for(int y=y0;y<y1;++y)
            {
                const double d=dz+dy[y];
                if(d+dx[middle]>limit) continue;
                if(d<=previous)
                {
                    while(first>x0 && d+dx[first-1]<=limit) --first;
                    while(last<x1 && d+dx[last]<=limit) ++last;
                }
                else
                {
                    // The middle sample passed, so neither edge can cross it.
                    while(d+dx[first]>limit) ++first;
                    while(d+dx[last-1]>limit) --last;
                }
                previous=d;
                uint8_t* row=form.data.data()+(z*Height+y)*Width;
                for(int x=first;x<last;++x)
                {
                    const double v=127.5+scale*(1-std::sqrt(d+dx[x]));
                    const double b=row[x],t=std::max(0.,width-std::abs(b-v));
                    row[x]=uint8_t(std::min(255.,std::max(v,b)+.25*t*t/width+.5));
                }
            }
        }
    }

    void cumulus()
    {
        constexpr double tau=6.2831853071795864769;
        const double tilt=jitter(.17),crown=jitter(.42);
        puff({0,.48,.05,2.9,.63,1.63});
        for(int i=0;i<23;++i)
        {
            const double x=jitter(3.12),r=.38+random()*.65;
            const double z=jitter(1.35)*std::sqrt(1-square(x/3.5));
            puff({x,.32+random()*.28,z,r*1.33,.36+r*.25,r*.96});
        }
        struct Head { double x,y,z,r,h,d; int count; };
        constexpr Head heads[]={
            {-2.47,.84,.07,.83,.68,.83,13},{-1.84,1.27,.35,.85,.84,.89,12},
            {-1.25,1.18,-.61,.77,.90,.83,13},{-.72,1.87,.11,1.16,1.46,1.15,19},
            {-.58,3,.22,1.02,1.12,.97,18},{.47,1.85,.43,1.27,1.54,1.34,18},
            {.75,2.78,.53,.86,.91,.98,15},{.17,1.21,-1.03,1.03,1.14,.89,17},
            {1.51,1.5,-.44,1.06,1.11,.96,17},{2.3,1,.3,.88,.89,.72,14},
            {3.1,.6,.25,.62,.48,.57,8}
        };
        for(const auto& head:heads)
        {
            const double s=1+jitter(.135);
            const double x=head.x+jitter(.23)+tilt*head.y;
            const double y=head.y+jitter(.15)+crown*std::max(0.,head.y-1)*.5;
            const double z=head.z+jitter(.26);
            const double r=head.r*s,h=head.h*s,d=head.d*s;
            puff({x,y,z,r,h,d});
            for(int i=0;i<head.count;++i)
            {
                const double a=random()*tau,v=random()*1.44-.52,u=std::sqrt(1-v*v);
                const double size=.19+random()*.34;
                const double spread=1-size*.67+random()*.23,b=r*size;
                puff({x+r*spread*u*std::cos(a),y+h*v*spread,z+d*u*std::sin(a)*spread,
                      b,b*(.78+random()*.51),b*(.84+random()*.3),.063});
            }
        }
        for(int i=0;i<26;++i)
        {
            const double a=random()*tau,b=.16+.43*random();
            puff({3.57*std::cos(a)+jitter(.46),random()*.76,1.92*std::sin(a)+jitter(.32),b,.47*b,b*.7});
        }
    }

    void cumulonimbus()
    {
        const double shear=.86+jitter(.58);
        puff({-.72,.91,0,5.08,1.19,3.02});
        for(int i=0;i<34;++i)
        {
            const double x=jitter(4.6),z=jitter(1.96);
            const double h=.75+square(random())*3.57;
            puff({x,.61*h,z,.72+random(),.63*h,.67+random()});
        }
        for(int i=0;i<17;++i)
        {
            const double a=i*2.399,w=random()*2.37;
            const double x=-1.9+w*std::cos(a),z=w*std::sin(a);
            const double h=8.69-w*.84+jitter(1.26),r=1.03+jitter(.34);
            puff({x+shear*.5,h*.51,z,r,h*.51,r});
            for(int j=0;j<14;++j)
            {
                const double y=1.06+random()*(h-.72),b=.46+random()*.69;
                puff({x+shear*y*.137+jitter(r),y,z+jitter(r),b,b*1.21,b,.17});
            }
        }
        puff({.67,8.3,.49,7.12,1.07,3.6,.2});
        for(int i=0;i<26;++i)
        {
            const double x=jitter(5.86)+.78,r=random()*.91+.53;
            puff({x,8.26+jitter(.42),jitter(2.18),r*2,r*.58,r,.14});
        }
        puff({-1.33,9.03,-.35,2.3,1.23,1.74});
    }

    void cirrus()
    {
        for(int i=0;i<17;++i)
        {
            const double x=jitter(4.1),y=3+jitter(1.51),z=jitter(4.2);
            const double l=2.24+random()*3.7;
            puff({x,y,z,l,.27+random()*.24,.57+random()*1.51});
            puff({x-l*.64,y-.04,z,l*.62,.24,.6});
        }
    }

    void lenticular()
    {
        const int layers=4+int(2*random());
        const double shift=jitter(.62);
        for(int i=0;i<layers;++i)
        {
            const double t=double(i)/(layers-1);
            const double r=4.2-t*1.17+.79*std::sin(t*4.64)+jitter(.31);
            const double y=1.02+2.41*t,x=shift*(i-1)+jitter(.28);
            puff({x,y,jitter(.24),r,.25+(1-t)*.16,r*.67});
            puff({x+.12,y-.12,jitter(.15),r*.84,.21,r*.56});
        }
    }

    void mammatus()
    {
        puff({0,4.23,1.44,8.82,1.10,7.42});
        for(int j=-3;j<=6;++j) for(int i=-5;i<=5;++i)
        {
            const double x=1.57*(i+.5*(unsigned(j)&1u))+jitter(.34);
            const double z=j*1.42+jitter(.39);
            if(std::hypot(x*.93,z-1.7)>7.95+jitter(.8)) continue;
            const double r=.70+random()*.4;
            const double h=1.17+random()*1.09+.18*std::sin(i*.9+j*.64);
            puff({x,3.29+jitter(.23),z,r,h,r*.96,.14});
            if(random()<.32) puff({x+.57,3.18,z-.51,r*.58,h*.78,r*.52,.15});
        }
    }

    void stratocumulus()
    {
        for(int i=-5;i<=5;++i) for(int j=-6;j<=6;++j)
        {
            if(random()<.21) continue;
            const double x=i*2.12+jitter(.73);
            const double z=j*1.86+.48*std::sin(x*.92+j*.8)+jitter(.23);
            const double r=.66+random()*.84;
            puff({x,.83+jitter(.13),z,1.36*r,.54*r,.75*r,.14});
            puff({x-.63,.94+jitter(.24),z+.16,r,.47*r,.57*r});
        }
    }

    void supercell()
    {
        puff({-.53,3.7,0,3.9,3,3.7});
        puff({.24,6.3,.34,8.64,1.45,6.23});
        puff({-1.21,1.23,-.6,2.07,1.14,1.86});
        for(int i=0;i<90;++i)
        {
            const double a=i*.37,h=.5+random()*5.32;
            const double w=1.19+h*.9+jitter(.43),b=.51+random()*1.04;
            puff({-1+h*.22+std::cos(a)*w,h,std::sin(a)*w*.83,b*1.36,b*.53,b*1.23,.12});
        }
        for(int i=0;i<22;++i)
        {
            const double a=i*.22;
            puff({-.48+2.97*std::cos(a),1.15+jitter(.43),2.67*std::sin(a),.77,.46+random()*.51,.81});
        }
    }

    void sea()
    {
        for(int i=0;i<138;++i)
        {
            const double x=jitter(12),z=jitter(12),r=.34+random()*1.42;
            const double h=.52+std::pow(random(),3)*1.74;
            puff({x,1.05,z,r,h,r,.21});
            puff({x+.59,1.08+h*.35,z+.34,r*.61,h*.59,r*.6});
        }
    }

public:
    Scaffold(const Spec& spec,uint32_t seed) : state(seed),sx(Width/spec.spanX),
        sy(Height/spec.spanY),sz(Depth/spec.spanZ),center(spec.center)
    {
        form.data.resize(Width*Height*Depth);
        form.offset={float(random()),float(random()),float(random())};
    }

    Form make(int kind)
    {
        switch(kind)
        {
            case 1: cumulonimbus(); break;
            case 2: cirrus(); break;
            case 3: lenticular(); break;
            case 4: mammatus(); break;
            case 5: stratocumulus(); break;
            case 6: supercell(); break;
            case 7: sea(); break;
            default: cumulus(); break;
        }
        return std::move(form);
    }
};
}

inline constexpr Recipe Recipes[8]={
    detail::Specs[0],detail::Specs[1],detail::Specs[2],detail::Specs[3],
    detail::Specs[4],detail::Specs[5],detail::Specs[6],detail::Specs[7]
};

inline Form build(int kind,uint32_t seed)
{
    if(kind<0 || kind>=8) kind=0;
    return detail::Scaffold(detail::Specs[kind],seed).make(kind);
}
}
