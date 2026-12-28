#pragma once

#include "FloraModel.h"
#include "ValleyModel.h"

// Small plants use real two-sided geometry. The petal, corolla, spike and
// fern paths have different silhouettes even when colour is removed.
namespace HerbModel
{
using namespace GrassModel;
using Valley::Family;
enum Pigment { Stalk, Blade, Petal, Pollen, Catkin, Bud };
constexpr float Golden=2.39996323f;

inline Vec polar(float angle) { return {std::cos(angle),std::sin(angle),0}; }
inline Vec across(Vec n) { return cross(n,std::abs(n.z)<.91f ? Up : Vec{1,0,0}).unit(); }

template<class Add,class Face>
struct Shape
{
    Family kind;
    uint32_t key;
    int lod;
    Add& vertex;
    Face& tri;
    float height;

    int detail(int a,int b,int c) const { return lod==0?a:lod==1?b:c; }
    int v(Vec p,Vec n,Pigment role,float t,float tone) const
    {
        const float f=sat((p.z+1)/height);
        n=(n+Up*.34f).unit();
        return vertex(Flora::Vertex{p,n,across(n),float(role),t,tone,.32f+.68f*f,f*f,random01(key,19)});
    }
    void face(int a,int b,int c) const { tri(a,b,c,false); }
    // Triangular or flat cross section at screen sizes below a pixel.
    void stalk(Vec from,Vec to,float radius,Pigment role=Stalk) const
    {
        Vec n=(to-from).unit(),u=across(n),w=cross(u,n);
        const int sides=role==Catkin?detail(7,5,3):detail(3,2,2);
        int prevA=0,prevB=0;
        for(int i=0;i<=(sides==2?1:sides);++i)
        {
            const float angle=Tau*i/sides;
            const Vec out=u*std::cos(angle)+w*std::sin(angle);
            const float r=radius*(sides==2?1.67f:1.f);
            const int a=v(from+out*r,out,role,0,.29f);
            const int b=v(to+out*(r*.79f),out,role,1,.60f);
            if(i) { face(prevA,prevB,b); face(prevA,b,a); }
            prevA=a; prevB=b;
        }
    }
    void lamina(Vec start,Vec delta,Vec bow,Vec width,int steps,Pigment role,float tone) const
    {
        const Vec side=width.unit();
        const Vec n=cross(side,delta).unit();
        if(!lod && role==Petal)
        {
            // Five curved ribs form the cup and a round, lightly rolled rim.
            // At a distance the lower LODs keep just the outline.
            const Vec unit=delta.unit();
            const float span=std::sqrt(width.dot(width));
            int last[3]={},row[3]={};
            for(int i=0;i<5;++i)
            {
                const float u=i*.237f;
                const float w=.066f+std::sqrt(4*u*(1-u))*(.54f+.76f*u);
                const Vec p=start+delta*u+bow*(4*u*(1-u));
                const Vec normal=cross(side,delta+bow*(4-8*u)).unit();
                for(int j=0;j<3;++j)
                {
                    const float q=float(j-1);
                    const Vec edge=width*(w*q)+normal*(span*w*q*q*.28f)
                                  +unit*(span*.064f*q*std::sin(u*4.9f));
                    const int id=v(p+edge,(normal-side*(.41f*q)).unit(),role,u,tone*(j==1?1.f:.83f));
                    if(i && j) { face(last[j-1],last[j],id); face(last[j-1],id,row[j-1]); }
                    row[j]=id;
                }
                std::copy(row,row+3,last);
            }
            const int tip=v(start+delta,n,role,1,tone);
            face(last[0],last[1],tip);
            face(last[1],last[2],tip);
            return;
        }
        const float boost=lod==0?1.f:lod==1?1.16f:1.53f;
        int a=0,b=0;
        for(int i=0;i<steps;++i)
        {
            const float u=float(i)/steps;
            const Vec p=start+delta*u+bow*(4*u*(1-u));
            const float shape=role==Petal ? .078f+std::sin(u*2.29f) : .19f+std::sin(u*3.05f);
            const Vec half=width*(shape*boost);
            const int c=v(p-half,(n-side*.31f).unit(),role,u,tone*.91f);
            const int d=v(p+half,(n+side*.31f).unit(),role,u,tone);
            if(i) { face(a,b,d); face(a,d,c); }
            a=c; b=d;
        }
        face(a,b,v(start+delta,n,role,1,tone));
    }

    void disc(Vec p,Vec dir,float radius,int parts,Pigment role,float tone) const
    {
        const Vec right=across(dir),forward=cross(dir,right);
        const int center=v(p+dir*(.27f*radius),dir,role,0,tone);
        int prev=0;
        for(int i=0;i<=parts;++i)
        {
            const Vec delta=right*std::cos(Tau*i/parts)+forward*std::sin(Tau*i/parts);
            const int id=v(p+delta*radius,(dir+delta*.48f).unit(),role,1,tone);
            if(i) face(center,prev,id);
            prev=id;
        }
    }

    void bloom(Vec p,Vec dir,uint32_t id,float radius) const
    {
        const Vec right=across(dir),forward=cross(dir,right);
        const bool daisy=kind==Valley::Daisy;
        const bool cup=kind==Valley::Buttercup || kind==Valley::Poppy;
        const bool bell=kind==Valley::Bellflower;
        const int petals=daisy?detail(15,9,6):kind==Valley::Poppy?detail(6,5,4):detail(5,4,4);
        const float width=daisy?.23f:cup?.74f:.52f;
        const float rise=bell?1.32f:cup?.67f:.13f;
        if(lod==2)
        {
            disc(p,dir,radius*1.25f,6,Petal,.68f);
            return;
        }
        for(int j=0;j<petals;++j)
        {
            const float a=Tau*j/petals+.15f*random01(id,j+22);
            const Vec radial=right*std::cos(a)+forward*std::sin(a);
            const Vec tip=radial*(radius*(.86f+.24f*random01(id,j+47)))+
                         dir*(radius*(rise+(cup?.37f:.19f)*(random01(id,j+35)-.5f)));
            const Vec curve=dir*(radius*(cup?-.17f:.09f))+radial*(bell?-.11f*radius:0.f);
            lamina(p,tip,curve,cross(radial,dir)*(radius*width),detail(3,2,2),Petal,.48f+.43f*random01(id,j+15));
        }
        disc(p+dir*(.09f*radius),dir,.314f*radius,detail(12,5,3),Pollen,.82f);
        if(!lod)
        {
            const int seeds=daisy?27:bell?5:13;
            for(int j=0;j<seeds;++j)
            {
                const Vec out=right*std::cos(Golden*j)+forward*std::sin(Golden*j);
                const float t=std::sqrt((j+.5f)/seeds);
                const Vec top=p+dir*(radius*(bell?.93f:.21f-.074f*t))+out*(.32f*t*radius);
                if(bell) stalk(p,top,.043f,Pollen);
                disc(top,(dir+out*t*.41f).unit(),radius*.056f,5,Pollen,.37f+.59f*random01(id,79+j));
            }
        }
    }

    void flower(uint32_t id,Vec root,float angle,float h) const
    {
        const auto r=[id](int c){return random01(id,c);};
        const Vec lean=polar(angle);
        const Vec end=root+Up*h+lean*(h*(.047f+.26f*r(2)));
        const Vec elbow=root+(end-root)*.47f-lean*(.051f*h);
        if(lod<2) { stalk(root,elbow,.206f); stalk(elbow,end,.177f); }
        else stalk(root,end,.34f);
        auto at=[&](float t) { return lod==2 ? root+(end-root)*t :
                    t<.47f ? root+(elbow-root)*(t/.47f) : elbow+(end-elbow)*((t-.47f)/.53f); };
        const int leafCount=detail(7,4,1);
        for(int i=0;i<leafCount;++i)
        {
            const Vec outward=polar(angle+i*Golden);
            const float t=.09f+.48f*i/leafCount;
            const float radius=h*(.267f-.22f*t);
            const Vec to=outward*radius+Up*(radius*(.12f+.51f*r(i+3)));
            lamina(at(t),to,Up*(radius*.24f),cross(outward,Up)*(radius*.12f),
                   detail(4,2,2),Blade,.31f+.6f*r(i+33));
        }
        if(kind==Valley::Lupine || kind==Valley::Fireweed || kind==Valley::Heather)
        {
            const int whorls=detail(29,14,6);
            for(int i=0;i<whorls;++i)
            {
                const float t=float(i)/whorls;
                const Vec outward=polar(angle+i*Golden);
                const float radius=(4.2f-2.3f*t)*(kind==Valley::Heather?.58f:1.f);
                const Vec base=at(.62f+.38f*t);
                const float tone=.33f+.61f*r(i+88);
                const Vec side=cross(outward,Up);
                if(lod || t>.91f)
                {
                    lamina(base,(outward+Up*(.42f+t))*radius,Up*(-.24f*radius),
                        side*(radius*(lod==2?.91f:.48f)),detail(3,2,2),t>.91f?Bud:Petal,tone);
                    continue;
                }
                // Winged pea flowers, open four-lobed stars and pendant bells.
                const Vec joint=base+(outward*.39f+Up*(.27f+.23f*t))*radius;
                stalk(base,joint,.096f);
                if(kind==Valley::Lupine)
                {
                    lamina(joint,(outward*.3f+Up*.68f)*radius,outward*(-.12f*radius),
                           side*(radius*.37f),3,Petal,tone);
                    for(float sign:{-1.f,1.f})
                    {
                        const Vec wing=(outward*.61f+Up*.19f+side*(.19f*sign))*radius;
                        lamina(joint,wing,Up*(-.12f*radius),(side+Up*(.51f*sign)).unit()*(.18f*radius),3,Petal,.69f*tone);
                    }
                    disc(joint+(Up*.39f+outward*.24f)*radius,outward,.136f*radius,6,Petal,1.5f);
                }
                else if(kind==Valley::Fireweed)
                {
                    for(int j=0;j<4;++j)
                    {
                        const float a=j*Tau*.25f+.64f;
                        const Vec radial=side*std::cos(a)+Up*std::sin(a);
                        lamina(joint,(outward*.21f+radial*.46f)*radius,outward*(-.07f*radius),
                               cross(outward,radial)*(.187f*radius),3,Petal,tone);
                    }
                    disc(joint+outward*.14f*radius,outward,.093f*radius,6,Pollen,tone);
                }
                else
                {
                    const Vec dir=(outward-Up*.43f).unit();
                    disc(joint+dir*(.21f*radius),dir,.32f*radius,7,Petal,tone);
                    lamina(joint,dir*.59f*radius,Up*(.16f*radius),side*.36f*radius,3,Petal,tone);
                    disc(joint+dir*.58f*radius,dir,.16f*radius,6,Petal,1.32f);
                }
            }
        }
        else if(kind==Valley::Yarrow)
        {
            const int heads=detail(13,8,4);
            for(int j=0;j<heads;++j)
            {
                const Vec outward=polar(j*Golden+angle);
                const Vec p=end+outward*(6.f*std::sqrt((j+.5f)/heads))+Up*(3.9f-2.5f*j/heads);
                if(lod==0) stalk(end,p,.09f);
                disc(p,Up,detail(13,18,24)*.1f,detail(6,4,3),Petal,.65f+.25f*r(j+73));
            }
        }
        else
        {
            const Vec normal=(lean*(.19f+.78f*r(39))+Up*(kind==Valley::Bellflower?-.32f:1.f)).unit();
            const float radius=kind==Valley::Daisy?3.18f:kind==Valley::Buttercup?2.12f:kind==Valley::Poppy?4.6f:2.33f;
            bloom(end,normal,id,radius);
        }
    }
    void reeds() const
    {
        const int leaves=detail(14,9,6);
        for(int i=0;i<leaves;++i)
        {
            const Vec dir=polar(Golden*i);
            const Vec root=dir*(7.5f*random01(key,i+307))-Up*5;
            const Vec to=dir*(12+31*random01(key,i+198))+Up*(height*(.42f+.53f*random01(key,i+6)));
            lamina(root,to,Up*21.f-dir*5,cross(dir,Up)*(1.41f+.67f*random01(key,i+68)),detail(6,4,3),Blade,random01(key,i+81));
        }
        for(int i=0;i<2;++i)
        {
            const Vec dir=polar(1.83f*i);
            const Vec root=dir*6.f-Up*6;
            const Vec top=root+Up*(height*(i==0?1.f:.83f))+dir*14.f;
            const Vec axis=(top-root).unit();
            stalk(root,top,.46f);
            stalk(top-axis*17.f,top,1.72f,Catkin);
            disc(top,axis,1.42f,detail(7,5,3),Catkin,.58f);
            if(!lod) stalk(top,top+axis*4.f,.24f,Bud);
        }
    }

    void bracken() const
    {
        const int fronds=detail(8,6,5),teeth=detail(14,8,4);
        for(int i=0;i<fronds;++i)
        {
            const Vec dir=polar(i*Golden);
            const Vec side=cross(dir,Up);
            const float radius=height*(.55f+.41f*random01(key,i+44));
            auto along=[&](float u) { return dir*(radius*(.33f*u+.67f*u*u))+Up*(radius*(1.97f*u-1.41f*u*u)-2); };
            for(int j=1;j<=teeth;++j)
            {
                const float t=float(j)/teeth;
                const Vec start=along(t);
                stalk(along(float(j-1)/teeth),start,lod?.48f:.32f);
                if(t<.22f) continue;
                const float len=radius*(.28f-.23f*t*t);
                for(float sign:{-1.f,1.f})
                {
                    const Vec delta=(side*sign+dir*.39f+Up*(.43f-.72f*t))*len;
                    const Vec lateral=cross(delta,Up).unit();
                    const float tone=.21f+.55f*random01(key,j+33*i);
                    if(lod)
                    {
                        lamina(start,delta,Up*(len*.16f),lateral*(len*(lod==2?.51f:.23f)),2,Blade,tone);
                        continue;
                    }
                    // Deeply divided pinnae with an arched rachis. Alternate
                    // the pinnules and keep their tips narrow enough to see gaps.
                    const Vec normal=cross(lateral,delta).unit();
                    int a=0,b=0;
                    constexpr int segments=12;
                    for(int k=0;k<segments;++k)
                    {
                        const float u=float(k)/segments;
                        const float fan=std::sqrt(1-u)*(.13f+.061f*std::sin(3.7f*u));
                        const Vec p=start+delta*u+Up*(len*.53f*u*(1-u));
                        const Vec edge=lateral*(len*fan);
                        const Vec tilt=delta*(.058f*(1-u));
                        const int c=v(p-edge*(k%2?.43f:1.f)+tilt,(normal-lateral*.23f).unit(),Blade,u,tone*.77f);
                        const int d=v(p+edge*(k%2?1.f:.43f),(normal+lateral*.23f).unit(),Blade,u,tone);
                        if(k) { face(a,b,d); face(a,d,c); }
                        a=c; b=d;
                    }
                    face(a,b,v(start+delta,normal,Blade,1.f,tone));
                }
            }
        }
    }

    void build() const
    {
        if(kind==Valley::Fern) { bracken(); return; }
        if(kind==Valley::Bulrush) { reeds(); return; }
        const int stems=kind==Valley::Heather?detail(6,4,3):kind==Valley::Lupine || kind==Valley::Fireweed?2:3;
        for(int i=0;i<stems;++i)
        {
            const uint32_t id=hash(key+uint32_t(i));
            const float angle=i*Golden+.36f*random01(id,15);
            flower(id,polar(angle)*(3+8*random01(id,19))-Up*2,angle,height*(.78f+.34f*random01(id,61)));
        }
    }
};
template<class Add,class Face>
void build(Family kind,uint32_t key,int level,Add&& add,Face&& face)
{
    constexpr float height[]={61,68,86,50,77,97,59,139,68,44};
    static_assert(sizeof(height)/sizeof(float)==Valley::Stone-Valley::Daisy);
    Shape<Add,Face>{kind,key,level,add,face,height[kind-Valley::Daisy]}.build();
}
}
