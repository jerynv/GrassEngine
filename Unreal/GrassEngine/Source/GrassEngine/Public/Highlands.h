#pragma once
#include "ValleyModel.h"

// Local metres. The old ice stream ran along Y. Its deep trough lies west
// of the origin. The depositional bench on the east bank carries the fields.
namespace Valley::Fell
{
struct CrossSection
{
    float east,west,head;
};

struct Habitat
{
    float pasture,hay,bracken,cliff,path;
};

struct Shape
{
    uint32_t key;
    float scale,phase,lean,rise,breadth;

    explicit Shape(const Course& source,float height=1.f)
        : key(hash(source.seed+773915u)), scale(std::clamp(height,.35f,1.55f)),
          phase(GrassModel::Tau*random01(key,7)), lean(random01(key,1)-.5f),
          rise(.88f+.24f*random01(key,2)), breadth(746.f+186.f*random01(key,3)) {}

    float roll(float x,float y,int lane) const {return noise(x,y,key+lane)-.5f;}
    float cove(float y) const
    {
        return (66*roll(.0031f*y,0,60)+23*roll(.011f*y,0,61)+8.9f*roll(.046f*y,0,62)
               +.96f*roll(.23f*y,0,63)+.42f*roll(.54f*y,0,64));
    }
    float shore(float y) const
    {
        // Pin the first beach to the origin but let neighbouring spits and
        // the long axis of the loch change with the valley seed.
        // Spurs from the upper glen reach further across the water
        // than the gravel fans at the foot of the fields.
        const float t=std::abs(y);
        const float spur=ramp(310,880,t)*(26*roll(.024f*y,1,219)+58*roll(.0061f*y,1,218));
        const float arm=ramp(806,2090,t)*(121.f+91.f*roll(.0033f*y,1,217));
        return cove(y)-cove(0)+.07f*lean*y+86*(std::sin(phase+.0025f*y)-std::sin(phase))*ramp(63,660,t)
            +spur-arm;
    }
    CrossSection section(float y) const
    {
        const float end=(y>0?1770.f:2030.f)+172.f*roll(0,y*.0037f,67);
        const float near=shore(y);
        const float tongues=52*roll(y*.0091f,0,68)+19*roll(y*.0172f,0,69);
        const float far=-breadth+174*roll(y*.0015f,0,65)+61*roll(y*.0062f,0,66)+.051f*lean*y
            +tongues+84*ramp(1120,1720,std::abs(y));
        return {near,std::min(near-372.f,far),std::abs(y)-end};
    }

    float pathY(float x) const
    {
        // A short series of bends on the open moor takes the path around the
        // rock step. The same curve cuts gates in the field walls.
        return -76.f+1.055f*x+15.f*std::sin(.024f*x+phase)+6.3f*std::sin(.063f*x+.59f*phase)
              +1.55f*std::sin(.17f*x+.42f*phase)+76.f*ramp(372,598,x)-31.f*ramp(627,785,x);
    }
    // Face the bend just ahead. The wider chord keeps small wiggles in
    // the path from swinging the view left and right at running speed.
    float trailHeading(float x) const
    {
        return std::atan2(pathY(x+14)-pathY(x-8),22.f)*(360.f/GrassModel::Tau);
    }
    float trail(float x,float y) const
    {
        if(x<0 || x>925) return 1000;
        const float grade=(pathY(x+.5f)-pathY(x-.5f));
        return (y-pathY(x))/std::sqrt(1+grade*grade);
    }

    // The widest planting mask extends 2.3 m either side of the path.
    // Its bends total less than 23 m and the plan slope is below 3, so
    // an offset greater than 32 m cannot affect a root or a loose stone.
    float plantingTrail(float x,float y) const
    {
        if(x<0 || x>925) return 1000;
        const float centre=-76.f+1.055f*x+76.f*ramp(372,598,x)-31.f*ramp(627,785,x);
        return std::abs(centre-y)<32?trail(x,y):1000.f;
    }

    // Survey lines bend along the contours. The inverse and forward maps
    // share the same shear, so wall footings meet at the parcel corners.
    float bow(float y) const
    {
        return 21*roll(.0038f*y,0,31)+13*roll(.009f*y,0,32)+.048f*y;
    }
    float fieldY(float u,float v) const
    {
        return v+u*.126f+19*roll(u*.006f,v*.0013f,33);
    }
    float fieldX(float u,float y) const { return u+bow(y); }
    static constexpr float Borders[]={37,106,189,258};
    static constexpr float Ends[]={-807,-676,-515,-361,-244,-130,-26,86,186,311};
    static int strip(float u)
    {
        return u<Borders[1]?0:u<Borders[2]?1:2;
    }

    float escarpment(float y) const
    {
        return 555.f+72.f*roll(y*.004f,0,14)+30.f*roll(y*.011f,0,15)+.079f*y;
    }
    float bed(float x,float y) const
    {
        // Rock bands are inclined along the length of the ridge, then
        // displaced by faults. This field also orients the large outcrops.
        const float offset=x-escarpment(y);
        const float fault=roll(.0047f*x+.0012f*y,.013f*y-.0079f*x,81);
        const float fissure=roll(.038f*x+.023f*y,.017f*y-.033f*x,82);
        return offset+20*fault+5.2f*fissure+8.4f*roll(x*.031f,y*.033f,16)+3.6f*roll(x*.121f,y*.097f,17);
    }
    float gully(float x,float y) const
    {
        const float warping=47.f*roll(.0036f*x,y*.006f,41)+19.f*roll(.012f*x,.011f*y,42)
                           +5.5f*roll(x*.034f,y*.022f,43);
        const float t=(y+warping)*.0069f-.00135f*x;
        const float r=std::abs(2.f*roll(x*.0015f,t,44));
        const float tributary=std::abs(2.f*roll(x*.0044f,.0068f*y+t*1.63f,45));
        const float head=roll(x*.0054f+.001f*y,t*.57f,49);
        return (.6f*ramp(.25f,.004f,r)+.4f*ramp(.17f,0,tributary))*(.76f+.65f*head);
    }

    Cell ground(float x,float y,const CrossSection& row) const
    {
        Cell p;
        const bool west=x<(row.east+row.west)*.5f;
        const float edge=west?row.west-x:x-row.east;
        const float rough=.94f*roll(x*.28f,y*.33f,22)+.41f*roll(x*.66f,y*.55f,23);
        // Keep the terminal moraine oblique and broken. A flat end
        // across the full width of the trough reads as a mesh boundary.
        float head=row.head;
        if(head> -378)
        {
            const float t=(x-row.west)/(row.east-row.west)-.5f;
            head+=ramp(-378,-64,head)*(143*std::clamp(t,-.7f,.7f)
                +119*roll(x*.0048f,y*.0015f,70)+42*roll(x*.013f,y*.002f,71));
        }
        const float local=-smin(-edge,-head,305.f)+rough;
        const float inland=west?-breadth-x:x;
        // A pebble beach should not emboss its bends on the entire hillside.
        const float d=mix(local,-smin(-inland,-head,460.f),
                          ramp(58.f,286.f,std::min(local,inland)));
        p.bank=d;
        p.water=0.f;
        if(d<=0)
        {
            p.land=std::min(-.001f,.224f*d-.00123f*d*d);
            p.land=std::max(p.land,-66.f+11.f*roll(.005f*x,.0042f*y,26));
            p.wet=1.f;
            return p;
        }
        const float low=roll(.028f*x,.031f*y,8);
        const float medium=roll(.009f*x,.0097f*y,9);
        const float riseAtBank=(1.f-std::exp(-.107f*d))*(1.11f+.61f*low+.42f*medium);
        const float beach=riseAtBank+std::min(32.f,d)*.037f+ramp(.2f,8,d)*(
            .23f*rough+.24f*roll(.108f*x,.103f*y,24)+.54f*low+.72f*medium);
        const float broad=roll(x*.00137f,y*.00163f,5);
        const float spur=roll(x*.0034f+.00063f*y,y*.0036f-.0013f*x,6);
        const float ripple=roll(.0057f*x,.0076f*y,7);
        const float cut=gully(x,y);
        const float height=scale*rise;
        const float end=ramp(-170,420,row.head);
        const float wild=ramp(350,690,std::abs(y+65));
        const float away=ramp(290,571,d);
        const float flutes=roll(.0023f*x,.017f*y-.004f*x,18);
        const float lowRock=1-std::abs(roll(x*.015f,y*.016f,19)*2);
        const float highRock=1-std::abs(roll(x*.046f,y*.043f,20)*2);
        const float detail=6.8f*(lowRock-.46f)+2.8f*(highRock-.46f);
        // U-shaped section. The west face rises almost at the water's edge.
        // The exposed headwall has short hanging valleys and a rolling lip.
        float z;
        if(west)
        {
            const float foot=std::max(0.f,d+48*spur*ramp(0,145,d));
            const float rim=754+176*broad+64*spur;
            const float t=foot/(rim+30);
            const float wall=.40f*t+.60f*smooth(t*1.04f);
            const float opening=ramp(-420,-1840,y);
            const float top=(408.f+136*broad+63*spur)*(1-.64f*opening);
            const float face=wall*top;
            z=face-std::max(0.f,t-1.f)*.46f*top;
            const float hollow=ramp(.04f,.38f,t)*ramp(1.07f,.78f,t);
            z+=ramp(3,275,d)*(40*spur+5*medium+14*ripple+detail*.81f+67*broad*away)
               +hollow*(18*flutes-13*cut+7*roll(.011f*x,.027f*y+.016f*x,75))-38*ramp(.92f,1.6f,t);
            z*=1-.33f*opening;
        }
        else
        {
            const float terrace=ramp(0,290,d)*(11.9f+8*spur)+.030f*std::min(240.f,d);
            const float slope=ramp(171,909,d+15*spur)*(184.f+71*broad);
            const float t=bed(x,y);
            const float over=1-.81f*ramp(813,1380,d);
            // Hard beds form a ragged central step. Thinner beds pinch
            // out at different heights and leave a weathered talus apron.
            const float split=roll(.0031f*x+.004f*y,.0096f*y,84);
            const float toe=t+67*split-26*cut;
            const float cap=t-57*roll(x*.0068f,y*.0051f,85)+24*ripple;
            const float crags=(12+18*split)*ramp(-146,-64,toe)
                             +(31-14*split)*ramp(-30,13,t)+(17-4*split)*ramp(34,97,cap);
            const float scarp=1-ramp(21,86,std::abs(t));
            const float strata=1-std::abs(2*roll(.026f*x+.017f*y,.047f*x-.012f*y,86));
            const float broken=scarp*(5.2f*(strata-.64f)+6.7f*roll(.077f*x,.092f*y,87));
            const float block=ramp(261,519,d);
            const float hill=std::max(block,wild*.83f)*ramp(0,180,d);
            const float swell=185*ramp(807,1680,d);
            z=terrace+slope+over*crags+swell;
            z+=(2*low+6*medium+5.4f*ripple)*ramp(3,144,d);
            z+=hill*(53*spur+7*medium+26*ripple+71*broad+7*flutes+detail*(.67f+1.06f*scarp)+broken-13*cut);
            z+=ramp(920,1810,d)*(293*broad+71*spur);
            // Broad side valleys interrupt the high bench, keeping trees and
            // soil in the dips instead of outlining a horizontal altitude.
            z+=wild*ramp(0,297,d)*(42+42*spur+65*broad-13*cut);
            z+=ramp(139,351,d)*(22*spur+11*medium-8*cut);
        }
        // The hanging valley gives a shallow route through the headwall.
        // Its floor climbs gradually and its flanks merge with the outcrops.
        if(!west && x>80 && x<1440)
        {
            const float y0=pathY(x);
            const float g=ramp(80,230,x)*ramp(1440,824,x);
            const float glen=ramp(365,22,std::abs(y-y0))*g;
            const float shoulder=3+.065f*x+.133f*std::max(0.f,x-164)
                +.199f*std::max(0.f,x-278)+.16f*std::max(0.f,x-422);
            const float floor=shoulder+35*broad+16*spur+9*ripple+4*medium+detail*.36f-8*cut;
            z=mix(z,floor,glen);
        }
        const float moraine=35+58*broad+32*spur+16*ripple-8*cut+detail;
        z=mix(z,moraine+std::max(0.f,row.head)*.20f,end);
        p.land=std::max(std::min(.2f,.15f*d),beach+ramp(0,38,d)*height*(-smin(-z,-d*.011f,1.8f)));
        const float hollow=std::max(0.f,cut-.17f);
        p.wet=sat(.69f-.00148f*p.land-.37f*medium+.19f*low-.31f*spur+
                  .35f*hollow+.29f*std::exp(-d*.087f));
        return p;
    }

    // Route runoff before the final trail grading. The area-weighted
    // transfer and drainage passes leave the loch and exposed beach alone.
    void erode(World& w) const
    {
        w.weather();
        grade(w);
    }

    // Relax steep grades along the path in arc length. Spread cut and fill
    // over the adjacent bank before computing normals and planting roots.
    void grade(World& w) const
    {
        constexpr int End=932;
        std::array<float,End+1> height{},run{};
        for(int k=0;k<=End;++k)
        {
            const float y=pathY(float(k));
            height[k]=w.site(float(k),y).land;
            if(k) run[k]=run[k-1]+length(1.f,y-pathY(float(k-1)));
        }
        const float limit=.51f*scale;
        for(int n=0;n<4;++n)
        {
            const auto old=height;
            for(int k=2;k<End-2;++k)
            {
                const int r=std::min({k,End-k,3+k/30});
                height[k]=.54f*old[k]+.23f*(old[k-r]+old[k+r]);
            }
            for(int k=1;k<=End;++k)
                height[k]=std::min(height[k],height[k-1]+limit*(run[k]-run[k-1]));
            for(int k=End-1;k>0;--k)
                height[k]=std::min(height[k],height[k+1]+limit*(run[k+1]-run[k]));
        }
        for(int i=w.mid;i<w.n && w.axis[i]<End-1;++i)
        {
            const float x=w.axis[i],y=pathY(x);
            const int k=int(x);
            const float target=mix(height[k],height[k+1],x-k);
            const float transition=ramp(28,134,x)*ramp(923,816,x);
            const float radius=8+53*ramp(93,503,x);
            const float slope=(pathY(x+1)-pathY(x-1))*.5f;
            const float crossfall=(height[k+1]-height[k])*slope/(1+slope*slope);
            for(int j=w.index(y-radius);j<w.n && w.axis[j]<y+radius;++j)
            {
                Cell& p=w.terrain[j*w.n+i];
                if(p.bank<6) continue;
                const float dy=w.axis[j]-y;
                const float fade=ramp(radius,4,std::abs(dy));
                const float top=target+dy*crossfall+.14f*roll(x*.23f,w.axis[j]*.21f,21);
                const float cut=std::clamp(top-p.land,-9.f,9.f);
                p.land=std::max(.3f,p.land+cut*fade*transition);
            }
        }
    }

    Habitat habitat(float x,float y,float bank,float height,float nz) const
    {
        return habitatAt(x,y,bank,height,nz,trail(x,y));
    }

    Habitat habitatAt(float x,float y,float bank,float height,float nz,float path) const
    {
        if(bank<=6) return {0,0,0,0,path};
        // A parcel edge can bow by at most 17 m across the valley and
        // 9.5 m along it. Only evaluate the survey inside those envelopes.
        const float survey=x-.048f*y;
        if(survey>=Borders[0]-18 && survey<=Borders[3]+18 && y>=Ends[0]-40 && y<Ends[9]+80)
        {
            const float u=x-bow(y);
            if(u>=Borders[0] && u<=Borders[3])
            {
                const float v=y-.126f*u;
                for(int j=0;j<10;++j)
                {
                    if(v>Ends[j]+10 || (v>=Ends[j]-10 && y>=fieldY(u,Ends[j]))) continue;
                    if(j==0) break;
                    const auto id=address(strip(u),j,key+85);
                    return {1,.12f+random01(id,1)*.88f,0,0,path};
                }
            }
        }
        const float swath=roll(.014f*x,.012f*y,50)+.58f*roll(.059f*x,.054f*y,51);
        const float margin=ramp(6,17,bank)*ramp(.56f,.83f,nz);
        const float open=margin*ramp(.93f,2.3f,std::abs(path));
        const float heather=roll(.0038f*x,.004f*y,72);
        const float bracken=open*ramp(-.16f,.22f,swath+.27f*heather)*ramp(7,50,height)*ramp(386,193,height);
        // The cliff and its offsets move the bed by less than 70 m.
        // Skip the fault field beyond that range plus its 55 m margin.
        const float fault=std::abs(x-555.f-.079f*y)<126.f?1-ramp(12,55,std::abs(bed(x,y))):0.f;
        const float bare=.71f*swath+.53f*roll(.0051f*x,.0032f*y,52)+.43f*fault;
        const float cliff=ramp(7,84,bank)*ramp(.5f,.88f,1-nz+bare+.00082f*height+.145f);
        return {0,0,bracken,cliff,path};
    }
};
}
