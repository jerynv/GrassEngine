#pragma once
#include "Highlands.h"

namespace Valley::Fell
{
// Keep the crown, mineral and herb passes ordered. ReadPlant can then skip
// stones without a second copy of the survey, just as it does by the river.
inline void groves(World& w,const Shape& shape)
{
    const uint32_t key=shape.key;
    w.plants.reserve(200000);
    for(int layer=0;layer<2;++layer)
    {
        const float step=layer?2.2f:3.9f;
        for(int j=-int(1380/step);j<=int(1290/step);++j)
            for(int i=-int(264/step);i<int(818/step);++i)
            {
                const uint32_t k=address(i,j,key+532+layer);
                auto r=[k](int lane){ return random01(k,lane); };
                const float x=step*(i+.82f*r(1)),y=step*(j+.82f*r(2));
                const Site s=w.site(x,y);
                if(s.bank<6.9f || s.land<.4f || s.land>146.f || s.normal.z<.74f) continue;
                const float trail=std::abs(shape.trail(x,y));
                if(trail<4.f || s.land>113) continue;
                const auto h=shape.habitat(x,y,s.bank,s.land,s.normal.z);
                if(h.pasture>0) continue;
                const float group=shape.roll(x*.028f,y*.024f,83);
                const float patch=shape.roll(x*.007f,y*.008f,81);
                const float fringe=ramp(7,19,s.bank)*ramp(52,26,s.bank);
                const float wall=1-ramp(6,33,std::abs(x-shape.bow(y)-274));
                const float gill=ramp(.28f,.57f,patch+group*.51f+.13f*shape.gully(x,y));
                const float woods=std::max({fringe*.91f,wall*.69f,gill});
                const float cover=sat(woods*(1.06f+.65f*group+.23f*patch))*ramp(116,42,s.land);
                // The often grazed head of the track is open moor. Woods
                // persist lower down the slope, in gullies and along walls.
                const float grazing=ramp(5,13+49*ramp(206,314,x),trail);
                const float margin=grazing*ramp(10.f,19.f,s.bank)*ramp(97,59,s.land);
                if(r(0)>(layer?.56f:1.f)*cover*margin) continue;
                const float mixKind=r(3)+group*.35f;
                Family kind=mixKind<.26f?Birch:mixKind<.47f?Rowan:mixKind<.81f?Oak:Maple;
                if(layer) kind=r(3)<.49f?Hazel:r(4)<.62f?Dogwood:Juniper;
                else if(s.land>85 && r(12)<.38f) kind=Pine;
                const int variant=int(r(4)*Variants);
                const float size=(.61f+.49f*r(5))*(1-.19f*sat(s.land/146))*(layer?1.13f:1.f);
                const Stage stage=size<.66f?Sapling:size>.99f?Veteran:Mature;
                // Exposure shortens the upper woods. Their wider crowns
                // break up the edge between grazed land and open bracken.
                const float open=ramp(18,69,s.land);
                const float width=size*(layer?1.12f:1.28f+.18f*open);
                const float height=size*(.89f+.31f*r(6))*(1-.28f*open);
                w.add({{x,y,s.land},{width,width,height},GrassModel::Tau*r(7),
                       .55f+.45f*r(8),r(9),s.wet,kind,stage,kind*Variants+variant});
            }
    }
    // Fine stones follow spits and bars. Heavier deposits collect on the
    // inside of a cove. Leave the main shore on either side continuous.
    for(int j=-1800;j<=1800;++j)
    {
        const float y=j*.5f;
        const float edge=shape.shore(y);
        const float beach=noise(.039f*y,1,key+173);
        for(int i=0;i<9;++i)
        {
            const uint32_t k=address(i,j,key+646);
            auto r=[k](int lane){return random01(k,lane);};
            if(r(1)>.18f+.62f*beach) continue;
            const float x=edge-1.7f+(6+6*beach)*r(2),v=y+.5f*r(3);
            const auto s=w.site(x,v);
            const float size=.035f+.24f*sqr(r(4))+.48f*sqr(sqr(r(5)))*sqr(beach);
            if(s.land<-.4f*size || s.bank>4.8f+4*beach) continue;
            w.add({{x,v,s.land-.18f*size},{size,size*(.47f+.51f*r(6)),size*(.19f+.53f*r(7))},
                   r(8)*GrassModel::Tau,1,r(9),s.wet,Stone,Mineral,StoneSlot+int(Variants*r(10))});
        }
    }
    // Pebbles and fist-sized fragments gather in the wheel ruts.
    for(int i=0;i<5303;++i)
    {
        const uint32_t k=address(i,0,key+728);
        auto r=[k](int lane){return random01(k,lane);};
        const float x=16+i*.159f;
        const float wear=noise(.16f*x,.5f,key+729);
        if(r(1)>.23f+.83f*wear) continue;
        const float dy=shape.pathY(x+.5f)-shape.pathY(x-.5f);
        const float v=(r(2)>.5f?1:-1)*(.27f*sqr(r(3))+.76f*r(4));
        const float y=shape.pathY(x)+v*std::sqrt(1+dy*dy);
        const auto s=w.site(x,y);
        if(s.bank<3.f) continue;
        const float size=(.034f+.116f*sqr(r(5))+.18f*sqr(sqr(r(6))))*(.59f+.74f*wear);
        w.add({{x,y,s.land-.15f*size},{size,size*(.42f+.55f*r(7)),size*(.17f+.24f*r(8))},
               r(9)*GrassModel::Tau,1,r(10),s.wet,Stone,Mineral,StoneSlot+int(Variants*r(11))});
    }
    // Small perennials in sheltered pockets on the slopes. Group centres
    // use coarse cells and each centre has its own stream for lateral spread.
    for(int j=-126;j<=196;++j) for(int i=-12;i<185;++i)
    {
        const uint32_t k=address(i,j,key+755);
        auto r=[k](int lane){return random01(k,lane);};
        const float x=(i+r(0))*4.6f,y=(j+r(1))*4.6f;
        const auto s=w.site(x,y);
        if(s.bank<3 || s.normal.z<.74f || s.land>435) continue;
        const auto h=shape.habitat(x,y,s.bank,s.land,s.normal.z);
        const float high=ramp(24,130,s.land);
        const float fern=std::max(s.shade*.58f,h.bracken*1.14f);
        if(r(3)>.07f+.14f*high+fern*.84f || (h.pasture>0 && r(5)>.28f)) continue;
        const Family family=fern>.19f && r(4)>.1f?Fern:high>.35f?Heather:r(6)<.61f?Yarrow:Buttercup;
        const int count=family==Fern?4+int((9+6*high)*r(8)):2+int(6*r(8));
        for(int t=0;t<count;++t)
        {
            const float u=x+(r(12+t)-.5f)*6.1f,v=y+(r(33+t)-.5f)*6.1f;
            const auto p=w.site(u,v);
            if(p.bank<2.94f || p.land<.2f || p.normal.z<.73f || std::abs(shape.trail(u,v))<1.2f) continue;
            const float size=(.68f+.69f*r(51+t))*(family==Fern?1.39f+.29f*high:1.f);
            w.add({{u,v,p.land},{size,size,size*(.74f+.55f*r(68+t))},GrassModel::Tau*r(83+t),
                   .64f+.36f*r(102+t),r(127+t),p.wet,family,Herb,HerbSlot+family-Daisy});
        }
    }
}

struct Block
{
    Vec root,scale;
    float yaw,pitch;
    int slot;
};

// Broken beds run across the fall line. Sample each block independently
// so a rib crossing a notch cannot float over the opposite slope.
template<class Sample,class Place>
void summitBeds(uint32_t seed,Vec peak,Sample sample,Place place)
{
    constexpr float grid=14.f;
    const int cx=int(std::floor(peak.x/grid)),cy=int(std::floor(peak.y/grid));
    for(int j=cy-14;j<=cy+14;++j) for(int i=cx-14;i<=cx+14;++i)
    {
        const uint32_t k=address(i,j,seed+7351);
        auto r=[k](int lane){return random01(k,lane);};
        const float x=(i+r(0))*grid,y=(j+r(1))*grid;
        const float distance=length(x-peak.x,y-peak.y);
        if(distance>194.f) continue;
        float h;
        Vec normal;
        if(!sample(x,y,h,normal)) continue;
        const float ridge=2.f*std::abs(noise(.021f*x-.004f*h,.016f*y,seed+7711)-.5f);
        const float edge=ramp(194.f,64.f,distance);
        const float face=ramp(.99f,.54f,normal.z);
        const float stratum=ramp(.37f,.05f,ridge);
        if(r(2)>=edge*(.09f+.45f*stratum+.38f*face)) continue;
        const float yaw=std::atan2(normal.y,normal.x)+.47f*(r(3)-.5f);
        const float dx=std::cos(yaw),dy=std::sin(yaw);
        const float size=(.43f+1.16f*sqr(r(4)))*(.72f+.67f*face+.42f*stratum);
        const int count=2+int(3*r(5));
        for(int b=0;b<count;++b)
        {
            const float run=(b-.5f*(count-1))*size*(2.37f+.91f*r(6)),jog=(r(7+b)-.5f)*size*1.7f;
            const float px=x-run*dy+jog*dx,py=y+run*dx+jog*dy;
            float z;
            Vec n;
            if(!sample(px,py,z,n) || n.z<.34f) continue;
            const float s=size*(.63f+.59f*r(11+b));
            const float depth=.64f+.44f*r(15+b);
            const Vec scale={s*(.69f+.5f*r(19+b)),s,s*(.71f+.49f*r(23+b))};
            place(Block{{px,py,z-depth*s},scale,yaw+.54f*(r(27+b)-.5f),0,int(5*r(31+b))});
        }
    }
}

// Wall segments follow the local Y axis. Keep the endpoints in contact even
// on steep ground, omitting whole stones where the track passes through.
template<class Place>
void enclosures(const World& w,const Shape& shape,Place place)
{
    int run=0;
    auto wall=[&](float a,float b,auto at)
    {
        int count=std::max(1,int(std::ceil((b-a)/4.f)));
        const auto first=at(a);
        Vec last{first.x,first.y,w.site(first.x,first.y).land};
        for(int j=1;j<=count;++j)
        {
            Vec p=at(mix(a,b,float(j)/count));
            p.z=w.site(p.x,p.y).land;
            const Vec mid=(p+last)*.5f;
            const Vec d=p-last;
            last=p;
            if(std::abs(shape.trail(mid.x,mid.y))<3.7f || w.site(mid.x,mid.y).bank<3.2f)continue;
            const uint32_t k=address(run,j,shape.key+334);
            const float width=length(d.x,d.y);
            const float len=length(width,d.z);
            if(len<.1f)continue;
            place(Block{mid,{.92f+.18f*random01(k,0),.25f*(len+.15f),.9f+.24f*random01(k,1)},
                std::atan2(-d.x,d.y),std::atan2(d.z,width),9+int(k%3)});
        }
        ++run;
    };
    for(float u:Shape::Borders)
        wall(shape.fieldY(u,Shape::Ends[0]),shape.fieldY(u,Shape::Ends[9]),
             [&](float y){return Vec{shape.fieldX(u,y),y,0};});
    for(int j=0;j<10;++j)
        for(int i=0;i<3;++i)
        {
            if(j>0 && j<9 && random01(address(i,j,shape.key+749),1)<.17f)continue;
            wall(Shape::Borders[i],Shape::Borders[i+1],[&](float u){
                const float v=shape.fieldY(u,Shape::Ends[j]);
                return Vec{shape.fieldX(u,v),v,0};
            });
        }
}

// The steepest strata form long ribs. Secondary boulders lie below their
// parent, get smaller with distance and are sunk into the receiving slope.
template<class Place>
void outcrops(const World& w,const Shape* fell,Place place)
{
    const auto key=w.river.seed;
    const float size=13.f;
    for(int j=-127;j<=127;++j) for(int i=-141;i<=122;++i)
    {
        const uint32_t k=address(i,j,key+2123);
        auto r=[k](int lane){return random01(k,lane);};
        const float x=(i+r(0))*size,y=(j+r(1))*size;
        const auto s=w.site(x,y);
        if(s.bank<6 || s.land<s.water+2 || s.land<(fell?31:52) || (!fell && std::max(std::abs(x),std::abs(y))<216)) continue;
        if(fell && std::abs(fell->trail(x,y))<10)continue;
        const float ridge=fell?fell->habitat(x,y,s.bank,s.land,s.normal.z).cliff:ramp(.87f,.51f,s.normal.z);
        const float band=fell?1-ramp(5,24,std::abs(fell->bed(x,y))):0;
        const float crack=noise(.024f*x,.019f*y,key+2137);
        const float ledge=ramp(.36f,.77f,crack+.72f*ridge+.68f*band);
        const bool distant=length(x,y)>1110;
        const float ledges=fell?ramp(29,130,s.land)*ramp(902,524,s.land):0.f;
        const float chance=(.009f+.13f*ridge+.79f*band+.224f*ledges)*ledge*(distant?.28f:1.f);
        if(r(3)>chance)continue;
        const float yaw=std::atan2(s.normal.y,s.normal.x)+.45f*(r(4)-.5f);
        const float dx=std::cos(yaw),dy=std::sin(yaw);
        const float height=(.52f+1.32f*r(5))*(.44f+.71f*ridge+.51f*band)*(distant?1.66f:1.f);
        const int count=2+int(r(6)*3);
        for(int t=0;t<count;++t)
        {
            const float u=(t-(count-1)*.5f)*height*(2.2f+.97f*r(7));
            const float v=(r(t+9)-.46f)*height*2.f;
            const float px=x-u*dy+v*dx,py=y+u*dx+v*dy;
            const auto p=w.site(px,py);
            const float h=height*(.53f+.71f*r(t+15));
            if(p.bank<4 || (fell && std::abs(fell->trail(px,py))<5*h))continue;
            const Vec dims={h*(.78f+.63f*r(30+t)),h*(.88f+.27f*r(41+t)),h*(.78f+.61f*r(26+t))};
            place(Block{{px,py,p.land-.42f*h},dims,yaw+.52f*(r(54+t)-.5f),0,int(5*r(22+t))});
        }
        if(distant)continue;
        for(int t=0;t<10;++t)
        {
            const float u=(r(74+t)-.5f)*height*15;
            const float v=height*(2+14*sqr(r(89+t)));
            const float px=x-u*dy+v*dx,py=y+u*dx+v*dy;
            const auto p=w.site(px,py);
            if(p.bank<2 || (fell && std::abs(fell->trail(px,py))<2.1f)) continue;
            const float h=(.085f+1.26f*sqr(r(106+t)))*height/(1.f+.14f*v);
            place(Block{{px,py,p.land-.2f*h},{h,h*(.61f+.65f*r(118+t)),h*(.52f+.6f*r(131+t))},
                         r(147+t)*GrassModel::Tau,0,5+int(r(161+t)*4)});
        }
    }
}
}
