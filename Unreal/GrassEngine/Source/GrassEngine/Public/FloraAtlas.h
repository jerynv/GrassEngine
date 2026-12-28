#pragma once
#include "GrassModel.h"

namespace Flora
{
enum class Species : uint8_t
{
    Oak, Birch, Fir, Willow, Hazel, Juniper, Pine, Maple, Larch, Rowan, Dogwood, Elder
};
constexpr int SpeciesCount=12;
constexpr int AtlasSize=4096;

namespace Detail
{
using GrassModel::hash;
using GrassModel::mix;
using GrassModel::random01;
using GrassModel::sat;
using GrassModel::Tau;

constexpr int Columns=8;
constexpr int Cell=AtlasSize/Columns;
constexpr int Inset=4;

// Each shoot grows from bottom centre to the top. A set occupies twelve
// cells. Three sets of fine sprays, two sets for groups of twigs and four
// extra variants of the original tree species fill the power-of-two atlas.
inline int sprayTile(Species species,int lod,uint32_t key)
{
    const int i=int(species);
    const float choice=random01(key,31);
    const int style=lod ? (choice<.5f?3:4) : (i<4 && choice>=.75f?5:int(choice*(i<4?4:3)));
    return i+SpeciesCount*style;
}
struct Pt
{
    float x,y;
    Pt operator+(Pt b) const { return {x+b.x,y+b.y}; }
    Pt operator-(Pt b) const { return {x-b.x,y-b.y}; }
    Pt operator*(float k) const { return {x*k,y*k}; }
};

struct Painter
{
    uint8_t* tile;
    Species type;
    bool dense;
    bool decorated;
    bool conifer() const
    {
        return type==Species::Fir || type==Species::Juniper ||
               type==Species::Pine || type==Species::Larch;
    }
    static uint8_t channel(float x) { return uint8_t(sat(x)*255.f+.5f); }
    void dab(int x,int y,float light,float twig,float pigment,float opacity)
    {
        uint8_t* out=tile+4*((Cell-1-y)*AtlasSize+x);
        const float before=out[3]/255.f;
        const float alpha=opacity+before*(1-opacity);
        const float weight=opacity/alpha;
        out[0]=channel(mix(out[0]/255.f,light,weight));
        // Keep the axis behind each blade for winter. A hidden twig has
        // lower green than visible wood and cannot tint a healthy leaf.
        const float old=out[1]/255.f;
        const float hidden=twig==0.f && old>.535f?std::min(old,.66f):0.f;
        out[1]=channel(std::max(hidden,mix(old,twig,weight)));
        out[2]=channel(mix(out[2]/255.f,pigment,weight));
        out[3]=channel(alpha);
    }

    // One signed-distance stroke models wood, a needle, or a folded lamina.
    // Coordinates are in texels. The footprint of the rim is one texel wide.
    void stroke(Pt a,Pt b,float radius,uint32_t key,bool wood,bool petal=false)
    {
        const Pt delta=b-a;
        const float len=std::sqrt(delta.x*delta.x+delta.y*delta.y);
        if (len<.5f) return;
        const Pt axis=delta*(1/len);
        const float curve=wood?0:radius*(random01(key,1)-.5f)*.9f;
        const bool needle=conifer();
        const float base=wood?.45f:petal?.74f+.12f*random01(key,2):.446f+.376f*random01(key,2);
        const float pigment=wood?.3f:petal?1.f:.22f+.50f*random01(key,3);
        const float fold=random01(key,4)-.5f;
        const float bound=radius+std::abs(curve)+1.f;
        const int x0=std::max(Inset,int(std::min(a.x,b.x)-bound));
        const int x1=std::min(Cell-Inset,int(std::max(a.x,b.x)+bound)+1);
        const int y0=std::max(Inset,int(std::min(a.y,b.y)-bound));
        const int y1=std::min(Cell-Inset,int(std::max(a.y,b.y)+bound)+1);
        for (int y=y0;y<y1;++y)
        for (int x=x0;x<x1;++x)
        {
            const Pt d{float(x)+.5f-a.x,float(y)+.5f-a.y};
            const float h=d.x*axis.x+d.y*axis.y;
            if (h<-.5f || h>len+.5f) continue;
            const float t=sat(h/len),bow=4*t*(1-t);
            const float side=d.x*axis.y-d.y*axis.x-bow*curve;
            float width;
            if (wood) width=radius*(1-.48f*t);
            else if (petal)
            {
                const float notch=type==Species::Dogwood ? .21f*sat(1.f-std::abs(side)/(.27f*radius)) : 0;
                width=t>1-notch ? 0 : radius*std::sqrt(bow)*(.68f+.59f*t);
            }
            else if (needle) width=radius*(1-.70f*t*t);
            else
            {
                const float wave=Tau*(t+(side<0?.013f:0));
                if (type==Species::Oak)
                    width=radius*std::sqrt(bow)*(.58f+.40f*t+.19f*std::cos(4.7f*wave));
                else if (type==Species::Birch)
                    width=radius*std::sqrt(bow)*(1.24f-.94f*t+.042f*std::sin(14*wave));
                else if (type==Species::Hazel)
                    width=radius*std::sqrt(bow)*(1.2f-.63f*t+.042f*std::sin(17*wave));
                else if (type==Species::Maple)
                    width=radius*bow*(1.27f-.85f*t+.075f*std::cos(6*wave));
                else if (type==Species::Rowan || type==Species::Elder)
                    width=radius*bow*(1.17f-.44f*t+.064f*std::sin(11*wave));
                else width=radius*bow*(1.16f-.39f*t);
            }
            const float opacity=sat(std::min(width-std::abs(side),std::min(h,len-h))+.5f);
            if (opacity<=0) continue;
            const float midrib=wood || needle ? 0 : sat(1.2f-std::abs(side))*(1-.6f*t);
            const float edge=side/radius;
            const float vein=t*6.f-.92f*std::abs(edge);
            const float veins=wood || needle ? 0 : sat(1.f-std::abs(vein-std::round(vein))*10.f);
            const float light=base+.11f*(t-.35f)+fold*.34f*edge+.17f*midrib+.064f*veins;
            dab(x,y,light,wood?1.f:petal?.5f:0.f,pigment,opacity);
        }
    }

    // Convex fruit and the small disc at the centre of each flower.
    void button(Pt center,float radius,float light)
    {
        const int x0=std::max(Inset,int(center.x-radius-1)),y0=std::max(Inset,int(center.y-radius-1));
        const int x1=std::min(Cell-Inset,int(center.x+radius+2)),y1=std::min(Cell-Inset,int(center.y+radius+2));
        for (int y=y0;y<y1;++y)
        for (int x=x0;x<x1;++x)
        {
            const float dx=(x+.5f-center.x)/radius,dy=(y+.5f-center.y)/radius;
            const float r=std::sqrt(dx*dx+dy*dy);
            const float alpha=sat(radius*(1-r)+.5f);
            if (alpha<=0) continue;
            const float glint=sat(1-12*((dx+.26f)*(dx+.26f)+(dy-.33f)*(dy-.33f)));
            dab(x,y,std::max(.60f,light+.12f*(dy-dx)-.11f*r+.21f*glint),.5f,1.f,alpha);
        }
    }

    void floret(Pt center,float size,uint32_t key)
    {
        const int petals=type==Species::Dogwood ? 4 : 5;
        const float turn=Tau*random01(key,0);
        for (int j=0;j<petals;++j)
        {
            const float angle=turn+Tau*j/petals;
            const Pt tip=center+Pt{std::cos(angle),std::sin(angle)}*(size*(.89f+.19f*random01(key,1+j)));
            stroke(center,tip,size*(petals==4?.49f:.44f),hash(key+j),false,true);
        }
        button(center,size*.19f,.73f);
    }

    void inflorescence(Pt stem,Pt center,uint32_t key)
    {
        stroke(stem,center,2.1f,key,true);
        if (type==Species::Dogwood)
        {
            floret(center,(dense?21.f:28.f)*(1+.36f*random01(key,6)),key);
            return;
        }
        const bool fruit=type==Species::Rowan;
        const int count=fruit?22:59;
        const float radius=(fruit?29.f:48.f)*(dense?.82f:1.f);
        for (int j=0;j<count;++j)
        {
            const uint32_t k=hash(key+310+j);
            const float a=2.39996323f*j+.34f*random01(k,3);
            const float r=radius*std::sqrt(float(count-j)/count);
            const Pt p=center+Pt{std::cos(a),std::sin(a)*(fruit?.83f:.53f)}*r;
            if (fruit) button(p,radius*(.232f+.098f*random01(k,1)),.79f+.14f*random01(k,7));
            else floret(p,radius*(.093f+.065f*random01(k,1)),k);
        }
    }

    // Opposite pairs of serrated leaflets plus a terminal leaflet.
    void pinnate(Pt start,Pt end,Pt axis,Pt side,float size,uint32_t key)
    {
        const bool rowan=type==Species::Rowan;
        const int pairs=rowan?7:4;
        stroke(start,end,1.7f,key,true);
        for (int j=0;j<2*pairs;++j)
        {
            const uint32_t k=hash(key+17+j);
            const float t=(j/2+.54f+.13f*random01(k,0))/pairs;
            const Pt base=start+(end-start)*t;
            const float reach=size*(.87f+.22f*random01(k,1)-.24f*t*t);
            const float forward=(rowan?.36f:.53f)+.33f*t;
            const Pt tip=base+(axis*forward+side*(j&1?.87f:-.87f))*reach;
            stroke(base,tip,reach*(rowan?.185f:.259f),k,false);
        }
        stroke(end,end+axis*(size*.87f),size*(rowan?.174f:.241f),hash(key+54),false);
    }

    void needles(Pt start,Pt end,Pt axis,Pt side,float size,uint32_t key)
    {
        const bool larch=type==Species::Larch;
        const int groups=larch ? 7 : 18;
        stroke(start,end,1.73f,key,true);
        for (int j=0;j<groups;++j)
        {
            const uint32_t k=hash(key+220+j);
            const Pt root=start+(end-start)*((j+.83f)/groups);
            const float angle=(j&1?-1.f:1.f)*(.35f+.72f*random01(k,1));
            const int count=larch?11:2;
            for (int n=0;n<count;++n)
            {
                const float heading=larch ? angle+.27f*(n-5) : angle+.123f*n;
                const float len=size*(.65f+.53f*random01(k,8+n));
                const Pt tip=root+(axis*std::cos(heading)+side*std::sin(heading))*len;
                stroke(root,tip,len*(larch?.043f:.033f),k+n,false);
            }
        }
    }

    void fan(Pt start,Pt end,int count,float size,uint32_t key)
    {
        const Pt v=end-start;
        const float len=std::sqrt(v.x*v.x+v.y*v.y);
        const Pt axis=v*(1/len),side{axis.y,-axis.x};
        if (type==Species::Rowan || type==Species::Elder)
            return pinnate(start,end,axis,side,size,key);
        if (type==Species::Larch || type==Species::Pine)
            return needles(start,end,axis,side,size,key);
        const bool needle=conifer();
        const float aspect=type==Species::Dogwood?.283f:type==Species::Oak?.33f:type==Species::Birch?.38f:
            type==Species::Hazel?.44f:type==Species::Willow?.138f:type==Species::Fir?.055f:.084f;
        stroke(start,end,needle?1.65f:2.3f,key,true);
        for (int i=0;i<=count;++i)
        {
            const uint32_t k=hash(key+i);
            const float t=i==count?1.f:(i+.18f+.63f*random01(k,1))/count;
            const Pt root=start+v*t;
            const float skew=(i&1?-1.f:1.f)*(i==count?.16f:.63f+.80f*random01(k,2)-.35f*t);
            const float forward=type==Species::Willow?1.4f:needle?.62f:.74f;
            const float length=size*(.71f+.43f*random01(k,3))*(1-.14f*t);
            const Pt tip=root+(axis*forward+side*skew)*(length/std::sqrt(forward*forward+skew*skew));
            const float radius=length*aspect*(.64f+.43f*random01(k,4));
            if (type==Species::Maple)
            {
                const Pt dir=tip-root,across{dir.y,-dir.x};
                for (int l=0;l<4;++l)
                {
                    const Pt lobe=root+dir*(l<2?.23f:.61f)+across*((l&1?1.f:-1.f)*(l<2?.44f:.50f));
                    stroke(root,lobe,length*(l<2?.124f:.155f),hash(k+l),false);
                }
                stroke(root,tip,length*.18f,k,false);
            }
            else stroke(root,tip,radius,k,false);
        }
    }

    void spray(uint32_t key)
    {
        const bool needle=conifer();
        const bool willow=type==Species::Willow;
        const bool compound=type==Species::Rowan || type==Species::Elder;
        const bool tuft=type==Species::Pine || type==Species::Larch;
        const int count=tuft?(dense?22:17):needle?(dense?26:18):
            willow || compound?(dense?21:16):(dense?17:11);
        const float size=type==Species::Pine?(dense?43.f:54.f):
            type==Species::Larch?(dense?24.f:29.f):needle?(dense?28.f:35.f):
            type==Species::Rowan?(dense?42.f:51.f):willow?(dense?54.f:70.f):(dense?46.f:58.f);
        const float height=Cell-Inset-size*.99f;
        const float bend=(random01(key,1)-.5f)*48.f;
        const float lean=(random01(key,2)-.5f)*60.f;
        auto stem=[&](float t) {
            return Pt{Cell*.5f+lean*t+bend*std::sin(t*3.14f),Inset+(height-Inset)*t};
        };
        for (int i=0;i<count;++i)
            stroke(stem(float(i)/count),stem(float(i+1)/count),5.f-3.f*i/count,key,true);
        for (int i=0;i<count;++i)
        {
            const uint32_t k=hash(key+i);
            const float t=.069f+.909f*(i+.6f*random01(k,1))/(count+1.f);
            const float sign=(i&1)?1.f:-1.f;
            const Pt base=stem(t);
            const float reach=(needle?211.f:willow?185.f:190.f)*(dense?.85f:.65f)+(dense?45.f:73.f)*random01(k,2);
            const float span=reach*(1.f-t*t)*(.80f+.23f*std::sin(t*5.f));
            const float rise=(willow?139.f:needle?91.f:112.f)*(.64f+.69f*random01(k,3));
            const Pt tip{mix(base.x,Cell*.5f,.7f)+sign*span,base.y+std::min(rise,(height-base.y)*.80f)};
            if (needle)
            {
                const Pt dir=tip-base,across{dir.y,-dir.x};
                for (int j=0;j<(tuft?4:6);++j)
                {
                    const uint32_t n=hash(k+j);
                    const float at=.08f+(tuft?.20f:.125f)*j;
                    const Pt origin=base+dir*at;
                    const Pt twig=origin+dir*.26f+across*((j&1?1.f:-1.f)*(.18f+.14f*random01(n,6)));
                    fan(origin,twig,dense?16:13,size*.75f,n);
                }
            }
            fan(base,tip,needle?29:dense?10:8,size,k);
        }
        if (compound)
        {
            // The rachis of each pinnate leaf ends with a single leaflet.
            // Branching once keeps the main shoot from looking like a single
            // implausibly long compound leaf.
            for (int j=0;j<3;++j)
            {
                const Pt end=stem((j+1)/3.f)+Pt{j==0?34.f:j==1?-37.f:2.f,0};
                fan(stem((j+.42f)/3.f),end,0,size,hash(key+400+j));
            }
        }
        else
            for (int j=1;j<6;++j)
                fan(stem(j/6.f),stem((j+1)/6.f),needle?19:dense?7:4,size,hash(key+400+j));
        if (decorated)
        {
            const int heads=type==Species::Dogwood?7:5;
            for (int j=0;j<heads;++j)
            {
                const uint32_t k=hash(key+850+j);
                const float t=.26f+.56f*(j+random01(k,1))/heads;
                const Pt base=stem(t);
                const float dy=type==Species::Rowan?-24.f:49.f;
                const Pt center=base+Pt{(j&1?1.f:-1.f)*(42.f+82.f*random01(k,2)),dy};
                inflorescence(base,center,k);
            }
        }
    }
};
}

// Linear RGBA = brightness, twig visibility, pigment, cutout alpha. Pigment
// occupies .22 .. .72. Fruit and flowers encode B=1, G=.5, R=shading.
// A neutral leaf colour in transparent texels keeps filtered edges clean.
inline void makeAtlas(uint8_t* rgba)
{
    for (int i=0;i<AtlasSize*AtlasSize;++i)
    {
        rgba[4*i]=162; rgba[4*i+1]=0; rgba[4*i+2]=128; rgba[4*i+3]=0;
    }
    constexpr int n=Detail::Columns;
    for (int i=0;i<n*n;++i)
    {
        uint8_t* tile=rgba+4*Detail::Cell*((i/n)*AtlasSize+i%n);
        const int style=i/SpeciesCount;
        const Species kind=Species(i%SpeciesCount);
        Detail::Painter painter{tile,kind,style==3 || style==4,
                                kind>=Species::Rowan && (style==2 || style==4)};
        painter.spray(GrassModel::hash(2039+i));
    }
}
}
