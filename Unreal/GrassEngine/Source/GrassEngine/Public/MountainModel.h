#pragma once
// A stationary mountain belt for observers in the river valley. Distances are
// in local metres. Static topology keeps rock, shadow and snow in registration
// even on a fast camera pan. No stream of camera-dependent rebuilds is needed.
#include "ValleyModel.h"

namespace Valley::Mountain
{
// The river sampler has metre-scale bends. Outside the occupied valley,
// filter them before the next row spacing exceeds the stream width. A
// gradually widening thalweg keeps adjacent rows connected. The central
// course and confluences retain their original samples.
inline void uplandRow(World& w,int j)
{
    const Course& valley=w.river;
    const float y=w.axis[j];
    const auto s=valley.reach(y);
    const uint32_t seed=valley.seed;
    const float high=ramp(220,595,std::abs(y));
    const float delta=std::max(0.f,std::abs(y)-220.f);
    const float sign=y>0?1.f:-1.f;
    const auto join=valley.reach(sign*220);
    const float ease=std::exp(-delta/26.f);
    const float a=.0032f*y+valley.phase[1],b=.0061f*y+valley.phase[3];
    const float centre=mix(join.x+join.dx*sign*delta*ease,21*std::sin(a)+6*std::sin(b),high);
    const float dx=mix(join.dx*(1-delta/26.f)*ease,.0672f*std::cos(a)+.0366f*std::cos(b),high);
    const float half=mix(join.radius,5.8f+4.4f*ramp(385,930,std::abs(y)),ramp(0,90,delta));
    const bool gorge=valley.region==Gorge;
    for(int i=0;i<w.n;++i)
    {
        const float x=w.axis[i];
        const float d=std::max(std::abs(x),std::abs(y));
        if(d<=220.f) continue;
        Cell& c=w.terrain[j*w.n+i];
        const float reach=ramp(220,485,d);
        const float width=std::abs(x-(delta>0?centre:s.x));
        const float shore=width/std::sqrt(1+dx*dx)-half;
        const float branch=c.bank;
        if(delta>0 && std::abs(x)<110)
        {
            c.bank=mix(c.bank,shore,ramp(110,74,std::abs(x)));
            c.flowX=-dx*s.current;
            c.flowY=-s.current;
        }
        // At a distance the original river potential lifts dry hills by up
        // to 107 m/km. Only the tributary bed needs to retain that head.
        const float water=mix(s.level,c.water,ramp(45,146,width));
        const float blend=std::max(reach,high*ramp(112,70,std::abs(x)));
        const float floor=mix(c.water,water,blend);
        const float depth=c.land-c.water;
        c.water=floor;
        if(c.bank<0)
        {
            c.land=floor-std::max(.001f,mix(std::max(0.f,-depth),1.48f*(1-std::exp(.62f*c.bank)),blend));
            c.wet=1;
            continue;
        }
        const float u=x+.39f*y;
        const float v=y-.34f*x;
        const float basin=noise(u*.00111f,v*.00093f,seed+673);
        const float spur=noise(u*.0022f,v*.0035f,seed+671);
        const float ribs=1.f-std::abs(2*spur-1);
        const float talus=noise(u*.0093f,v*.007f,seed+678);
        // Tributary cuts run down each wall toward the main stream. A
        // narrow mouth flares into a bowl high on the flank. Vary the
        // mouth positions on opposite banks to break up parallel walls.
        const float along=y+.27f*width+58*(basin-.5f);
        const float slot=noise(along*.0038f,x*.0012f,seed+680);
        const float channel=sqr(1-std::abs(2*slot-1));
        const float valleyWidth=((gorge?.117f:.21f)*d+57)*(.69f+.51f*spur+.86f*channel);
        const float flank=ramp(0,valleyWidth,c.bank);
        const float ridge=(.066f+.128f*basin+.093f*ribs*ribs)*std::min(1770.f,d);
        const float notch=channel*ramp(18,135,c.bank);
        const float block=1-.42f*notch+.091f*(talus-.5f);
        const float head=std::max(0.f,water-s.level);
        const float plateau=std::max(9.f,.98f*ridge-.56f*head);
        const float apron=(4+18*talus)*ramp(0,48,c.bank);
        const float relief=valley.climate.relief;
        float bed=flank*plateau*block*relief+apron*std::min(relief,1.f);
        if(gorge)
        {
            // Resistant beds form thin ledges on the red canyon walls.
            const float band=.018f*(bed+.09f*x+.12f*y+32*basin);
            const float shelf=band-std::floor(band);
            bed+=17.f*(ramp(.35f,.65f,shelf)-shelf)*ramp(24,104,bed);
        }
        c.land=floor+mix(std::max(depth,.01f),bed,blend);
        if(branch<0 || std::abs(x)<110) c.wet=mix(c.wet,ramp(37,0,c.bank),blend);
    }
}

// Keep all original drainage nodes. Smooth only the poorly sampled
// high country. The wet edge, channel slope and planted core stay fixed.
// The second pass cannot race the first or feed back into its neighbours.
template<class Rows>
void foothills(World& w,Rows each)
{
    w.compactStrips=true;
    each(w.n,[&](int j){uplandRow(w,j);});
    const int n=w.n;
    std::vector<float> relief(w.terrain.size());
    const int start=w.index(425.f)-w.mid;
    each(n,[&](int j)
    {
        const int a=std::max(j-1,0),b=std::min(n-1,j+1);
        for(int i=0;i<n;++i)
        {
            if(std::max(std::abs(i-w.mid),std::abs(j-w.mid))<start) continue;
            const int id=j*n+i;
            const Cell& c=w.terrain[id];
            if(c.bank<10) continue;
            const int l=std::max(i-1,0),r=std::min(n-1,i+1);
            const float x=w.axis[r]-w.axis[l],y=w.axis[b]-w.axis[a];
            const float dx=.5f*(w.terrain[j*n+l].land+w.terrain[j*n+r].land)-c.land;
            const float dy=.5f*(w.terrain[a*n+i].land+w.terrain[b*n+i].land)-c.land;
            const float talus=.42f*(dx*ramp(12,60,x)+dy*ramp(12,60,y));
            relief[id]=std::max(c.water+.02f-c.land,talus*ramp(10,56,c.bank));
        }
    });
    each(n,[&](int j)
    {
        for(int i=0;i<n;++i)
            if(relief[j*n+i]!=0) w.terrain[j*n+i].land+=relief[j*n+i];
    });
}

inline void foothills(World& w)
{
    foothills(w,[](int n,auto fn){for(int j=0;j<n;++j) fn(j);});
}

struct Point
{
    float x,y,h;
};

struct Spine
{
    Point a;
    float ux,uy,run,rise,grade;
    explicit Spine(Point p,Point q,float wall) : a(p)
    {
        run=std::max(1.f,length(q.x-p.x,q.y-p.y));
        ux=(q.x-p.x)/run;
        uy=(q.y-p.y)/run;
        rise=(q.h-p.h)/run;
        grade=wall;
    }
    float height(float x,float y) const
    {
        const float dx=x-a.x,dy=y-a.y;
        const float u=std::clamp(dx*ux+dy*uy,0.f,run);
        const float height=a.h+u*rise;
        const float d=std::sqrt(dot2(dx-u*ux,dy-u*uy)+44.f*44.f)-44.f;
        // Steep headwalls above, a gentler apron below. Intersecting aprons
        // leave a broad floor between the much narrower upper divides.
        const float f=sat(1.f-d*grade/height);
        return height*f*(.56f+.44f*f);
    }
};

struct Relief
{
    float lift,snow,forest;
};
constexpr Relief Profiles[]={
    {1.13f,1640,980}, {.96f,1560,940}, {.79f,1710,1100}, {1.f,1830,1060},
    {1.11f,2480,642}, {.56f,1850,570}, {1.06f,1840,870}, {.34f,1580,512}
};
static_assert(sizeof(Profiles)/sizeof(Relief)==RegionCount);

inline float heading(const Course& river)
{
    return 2.03f+.73f*(random01(river.seed,971)-.5f);
}

class Divide
{
    static constexpr int Bins=32;
    static constexpr float BinWidth=1100;
    std::array<std::vector<Spine>,Bins*Bins> hills;
    uint32_t seed;
    static int bin(float v)
    {
        return std::clamp(int(v/BinWidth+.5f*Bins),0,Bins-1);
    }
    void add(Point a,Point b,float wall)
    {
        const float reach=std::max(a.h,b.h)/wall+44.f;
        const int x0=bin(std::min(a.x,b.x)-reach),x1=bin(std::max(a.x,b.x)+reach);
        const int y0=bin(std::min(a.y,b.y)-reach),y1=bin(std::max(a.y,b.y)+reach);
        for(int j=y0;j<=y1;++j) for(int i=x0;i<=x1;++i)
            hills[j*Bins+i].emplace_back(a,b,wall);
    }
    void chain(int count,float angle,float radius,float height,int layer)
    {
        const float da=GrassModel::Tau/count;
        Point first{},last{};
        for(int i=0;i<=count;++i)
        {
            const uint32_t k=hash(seed+uint32_t(i)+uint32_t(layer)*411u);
            auto r=[k](int channel){return random01(k,channel);};
            const float theta=angle+da*(i+.41f*(r(2)-.5f));
            const float c=std::cos(theta),s=std::sin(theta);
            const float distance=radius*(.84f+.34f*r(3));
            float z=height*(.58f+.47f*r(4));
            if(layer==1)
            {
                // A high source massif, lower lateral passes, a second group
                // of summits in the opposing watershed. No level rim.
                z*=.87f+.13f*std::cos(2.f*(theta-angle));
                if(i==0) z=distance*(.37f+.059f*r(5));
                else if(i==1 || i==count-1) z*=.8f;
            }
            Point crest{i==0?distance*std::cos(angle):distance*c,i==0?distance*std::sin(angle):distance*s,z};
            if(!i) first=crest;
            if(i==count) crest=first;
            if(i)
            {
                const float gap=.25f+.5f*r(8);
                const float dx=crest.x-last.x,dy=crest.y-last.y;
                const float shift=(r(9)-.5f)*.36f;
                Point saddle{last.x+dx*gap-dy*shift,last.y+dy*gap+dx*shift,
                             std::min(last.h,crest.h)*(.46f+.45f*r(10))};
                add(last,saddle,.68f+.52f*r(11));
                add(saddle,crest,.63f+.54f*r(12));
            }
            last=crest;
            if(i==count) break;
            // Split the inward spur at a shoulder. The two flanks enclose
            // a stepped cirque, with rock ribs radiating out below its lip.
            const float descent=std::min(crest.h*(.41f+.3f*r(14)),distance*.27f);
            const float bias=(r(13)-.5f)*1.16f;
            Point shoulder{crest.x-descent*(c+bias*s),crest.y-descent*(s-bias*c),crest.h*(.58f+.31f*r(15))};
            add(crest,shoulder,.80f+.56f*r(16));
            for(int j=0;j<2;++j)
            {
                const float spread=(j?1.f:-1.f)*(.14f+.82f*r(18+j));
                const float drop=shoulder.h*(.53f+.51f*r(21+j));
                Point foot{shoulder.x-drop*(c+spread*s),shoulder.y-drop*(s-spread*c),
                           shoulder.h*(.23f+.28f*r(25+j))};
                add(shoulder,foot,.79f+.51f*r(27+j));
            }
        }
    }
public:
    Relief climate;
    explicit Divide(const Course& river,float scale=1.f) : seed(hash(river.seed+7546)),climate(Profiles[river.region])
    {
        climate.lift*=std::clamp(scale,.35f,1.55f);
        const float axis=heading(river);
        chain(15,axis-.29f,4680,950,0);
        chain(12,axis,8320,2830,1);
        chain(17,axis+.19f,12850,3750,2);
    }

    float bedrock(float x,float y) const
    {
        // Shear the strata at several wavelengths before evaluating the
        // divide. Both sides of each crest share the same fault offsets.
        const float a=.87f*x-.49f*y,b=.49f*x+.87f*y;
        float p=x+740*(noise(a*.00082f,b*.00068f,seed)-.5f)
                 +218*(noise(x*.0026f,y*.0024f,seed+1)-.5f);
        float q=y+613*(noise(a*.00063f,b*.00091f,seed+2)-.5f)
                 +194*(noise(a*.0022f,b*.0029f,seed+3)-.5f);
        const float fold=noise(p*.00168f,q*.00146f,seed+4);
        const float joint=noise(a*.0062f,b*.0069f,seed+5);
        p+=86*(joint-.5f);
        q+=78*(noise(x*.0061f,y*.0053f,seed+6)-.5f);
        float bed=0;
        for(const auto& ridge:hills[bin(q)*Bins+bin(p)]) bed=std::max(bed,ridge.height(p,q));
        const float flank=noise(p*.00044f,q*.00040f,seed+7);
        const float fill=(.047f*length(x,y)+96)*(.6f+.82f*flank);
        const float rock=1.f-std::abs(2.f*fold-1.f);
        const float cuts=1.f-std::abs(2.f*noise(a*.0046f,b*.0039f,seed+8)-1.f);
        const float base=-smin(-fill,-bed,237.f);
        const float detail=(218*(rock-.5f)+94*(cuts-.5f)+54*(joint-.5f)
                           +36*(noise(x*.013f,y*.011f,seed+9)-.5f));
        return base+detail*(.29f+.71f*ramp(210,1060,base));
    }
};
}
