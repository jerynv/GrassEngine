#pragma once
// River-first landscape generator shared by the runtime and the CPU test suite.
// All distances in this file are metres. +Y points upstream. No engine RNG, physics
// queries or frame time enter the layout. Everything is local to the owning field.
#include "GrassModel.h"
#include "ValleyGrid.h"
#include <array>
#include <vector>

namespace Valley
{
using GrassModel::Vec;
using GrassModel::mix;
using GrassModel::sat;
using GrassModel::hash;
using GrassModel::noise;
using GrassModel::random01;
using GrassModel::smooth;

inline float ramp(float a,float b,float x) { return smooth((x-a)/(b-a)); }
inline float sqr(float a) { return a*a; }
inline float dot2(float x,float y) { return x*x+y*y; }
inline float length(float x,float y) { return std::sqrt(dot2(x,y)); }
inline float smin(float a,float b,float k)
{
    return std::min(a,b)-.25f*k*sqr(sat(1.f-std::abs(a-b)/k));
}
inline uint32_t address(int i,int j,uint32_t seed)
{
    return hash((uint32_t(i)*0x8da6b343u) ^ (uint32_t(j)*0xd8163841u) ^ seed);
}
enum Family : uint8_t
{
    Oak, Birch, Fir, Willow, Hazel, Juniper, Pine, Maple, Larch, Rowan, Dogwood, Elder,
    Daisy, Poppy, Lupine, Buttercup, Yarrow, Fireweed, Bellflower, Bulrush, Fern, Heather,
    Stone, FamilyCount
};
enum Stage : uint8_t { Sapling, Mature, Veteran, Snag, Fallen, Mineral, Herb, StageCount };
inline bool shrub(Family f) { return f==Hazel || f==Juniper || f==Dogwood || f==Elder; }
inline bool herb(Family f) { return f>=Daisy && f<Stone; }
inline bool tree(Family f) { return f<Daisy && !shrub(f); }
inline bool needle(Family f) { return f==Pine || f==Fir || f==Larch || f==Juniper; }
enum ReachForm : uint8_t { Island, Pool, Rapids, PointBar, FormCount };
enum Region : uint8_t { Alpine, Boreal, Hardwood, Floodplain, Gorge, Downs, Recovery, Fen, RegionCount };
struct Climate
{
    float runoff,relief,forest,evergreen,humidity,flowers,grade,willow,thicket,reeds;
};
constexpr Climate Climates[]={
    // runoff, relief, forest, needle, moisture, bloom, grade, willow, shrubs, reeds
    { .85f,1.08f,.58f,.76f,-.07f,1.46f,1.08f,.085f,.37f,.07f },
    { .90f,.86f,1.20f,.82f,.02f,.77f,.92f,.19f,.92f,.28f },
    { 1.f,.87f,1.07f,.20f,.04f,1.04f,.94f,.38f,1.05f,.43f },
    { 1.16f,.69f,.90f,.44f,.084f,1.21f,.76f,.56f,.89f,.83f },
    { .86f,1.52f,.85f,.59f,-.026f,.9f,1.62f,.17f,.61f,.17f },
    { .83f,.66f,.35f,.19f,-.167f,1.51f,.64f,.22f,.55f,.19f },
    { .96f,1.16f,1.01f,.73f,-.041f,1.19f,1.14f,.24f,.81f,.31f },
    { 1.39f,.36f,.69f,.14f,.255f,.88f,.41f,.77f,1.16f,1.48f }
};
static_assert(RegionCount==sizeof(Climates)/sizeof(Climate));
constexpr int Variants=3;
constexpr int DeadSlot=Daisy*Variants;
constexpr Family Canopy[]={Oak,Birch,Fir,Willow,Pine,Maple,Larch,Rowan};
constexpr int TreeFamilies=sizeof(Canopy)/sizeof(Family);
constexpr int StoneSlot=DeadSlot+TreeFamilies;
constexpr int HerbSlot=StoneSlot+Variants;
constexpr int MeshSlots=HerbSlot+Stone-Daisy;
inline int deadMesh(Family f) { return DeadSlot+(f>=Pine?int(f)-2:int(f)); }
inline Family familyOf(int slot)
{
    if(slot<DeadSlot) return Family(slot/Variants);
    if(slot<StoneSlot) return Canopy[slot-DeadSlot];
    if(slot<HerbSlot) return Stone;
    return Family(Daisy+slot-HerbSlot);
}

struct Individual
{
    Vec root,scale;
    float yaw,health,variation,wetness;
    Family family;
    Stage stage;
    int slot;
};

struct Section
{
    float x,dx,radius,level,split,splitSlope,activity,current;
};
struct Cell
{
    float land=0,water=0,bank=0,wet=0;
    float flowX=0,flowY=0,shade=0,cover=0;
    // Large crowns remain visible after shrubs and saplings are culled.
    float canopy=0;
    Vec normal{0,0,1};
};
struct Course
{
    uint32_t seed;
    std::array<float,12> phase;
    float mouth[2];
    float run[2];
    float width;
    float trailSide;
    Region region;
    Climate climate;
    ReachForm form;
    float focusY,span,sideBar,splitWidth;

    static Region regionFor(uint32_t key)
    {
        // Stable assignment so adding a new habitat need not renumber the enum.
        constexpr Region zones[]={Floodplain,Boreal,Downs,Alpine,Hardwood,Gorge,Recovery,Fen};
        static_assert(sizeof(zones)/sizeof(Region)==RegionCount);
        return zones[hash(key+3u)%RegionCount];
    }

    explicit Course(uint32_t key=0) : seed(hash(key^0xc623f10u))
    {
        region=regionFor(key);
        climate=Climates[region];
        for(unsigned i=0;i<phase.size();++i) phase[i]=GrassModel::Tau*random01(seed,i);
        mouth[0]=12.f+21.f*random01(seed,13);
        mouth[1]=57.f+31.f*random01(seed,14);
        if(random01(seed,16)>.5f) std::swap(mouth[0],mouth[1]);
        focusY=-50.f-7.f*random01(seed,111);
        span=19.f+4.f*random01(seed,112);
        sideBar=random01(seed,113)>.5f?-1.f:1.f;
        splitWidth=13.1f+2.15f*random01(seed,114);
        const float mode=random01(seed,115);
        form=region==Gorge?Rapids:region==Floodplain?Island:region==Boreal || region==Fen?Pool:
             region==Downs?PointBar:region==Recovery?(mode<.54f?Rapids:Island):
             region==Alpine?(mode<.48f?Pool:Rapids):
             (mode<.23f?Island:mode<.39f?Pool:PointBar);
        width=3.35f+1.05f*random01(seed,15);
        trailSide=random01(seed,98)<.5f?-1.f:1.f;
        for(int k=0;k<2;++k) run[k]=.50f+.32f*random01(seed,17+k);
    }

    // Parameterizing each tributary by lateral displacement rather than world X
    // keeps its source above its mouth even at a tight meander. Derivative > .12.
    float branch(int side,float d) const
    {
        const float a=phase[4+side],b=phase[6+side];
        return mouth[side]+d*run[side]+4.3f*(std::sin(.053f*d+a)-std::sin(a))
             +.87f*(std::sin(.146f*d+b)-std::sin(b));
    }
    float branchSlope(int side,float d) const
    {
        return run[side]+.2279f*std::cos(.053f*d+phase[4+side])
             +.12702f*std::cos(.146f*d+phase[6+side]);
    }
    Section reach(float y) const
    {
        const float a=.026f*y+phase[0], b=.057f*y+phase[1], c=.109f*y+phase[2];
        const float x=13.4f*(std::sin(a)-std::sin(phase[0]))
                     +5.6f*(std::sin(b)-std::sin(phase[1]))
                     +1.53f*(std::sin(c)-std::sin(phase[2]));
        const float dx=.3484f*std::cos(a)+.3192f*std::cos(b)+.16677f*std::cos(c);
        const float joins=ramp(6,-5,y-mouth[0])+ramp(6,-5,y-mouth[1]);
        const float w=width+.51f*joins+.69f*std::sin(.081f*y+phase[8])
                     +.33f*std::sin(.174f*y+phase[9])+.43f*noise(.32f*y,0,seed);
        // Never take the minimum of competing tributary water planes. The graph
        // shares one potential and the junction has no waterfall or T-junction.
        const float z=.0102f*y+.044f*std::sin(.103f*y+phase[10])
                      +.19f*ramp(-16,-10,y)+.28f*ramp(35,43,y)
                      +.049f*std::max(0.f,y-112);
        const float bend=region==Gorge?.72f:region==Alpine?.81f:region==Floodplain?1.18f:region==Fen?1.28f:.96f;
        // Cross sections are sampled once per row. Compute the extra reach
        // tangents here too, including the second thread around an alluvial island.
        const float offset=y-focusY;
        const float u=sat(.5f+offset*(.5f/span));
        const float shape=sqr(std::sin(3.14159265f*u));
        const float slope=1.57079633f/span*std::sin(GrassModel::Tau*u);
        float level=z, speed=1, half=w*climate.runoff;
        float split=0,derivative=0;
        if(form==Island)
        {
            split=sideBar*splitWidth*shape;
            derivative=sideBar*splitWidth*slope;
            half*=1.f-.21f*shape;
        }
        else if(form==Pool)
        {
            // Flatten the potential inside the basin and carry the remaining
            // drop downstream without creating a reverse slope at its spillway.
            auto grade=[this](float at){return .0102f*at+.044f*std::sin(.103f*at+phase[10]);};
            level+=.887f*(grade(focusY+span)-grade(std::clamp(y,focusY-span,focusY+span)));
            half+=(9.9f+6.1f*random01(seed,118))*shape;
            speed=1.f-.81f*shape;
        }
        else if(form==Rapids)
        {
            for(float step:{-9.3f,-.5f,7.4f}) level+=.37f*(ramp(step-1.4f,step+1.4f,offset)-1.f);
            speed+=1.18f*shape;
            half*=1.f-.17f*shape;
        }
        else half+=4.25f*shape;
        return {x*bend,dx*bend,half,level*climate.grade,split,derivative,shape,speed};
    }
    // A short grassy bar on the accessible side of the lower reach. Keep its
    // approach open to foot traffic and leave the far bank entirely wild.
    static constexpr float TrailY=-16.f;
    float trailX(float y) const
    {
        const Section here=reach(y);
        return here.x+trailSide*(here.radius+2.36f)*std::sqrt(1.f+here.dx*here.dx);
    }
    float approach(float x,float y) const
    {
        if(y<TrailY-13.f || y>TrailY+21.f) return 1;
        const float u=(x-trailX(y))*.14f,v=(y-TrailY-3.9f)*.083f;
        return ramp(.53f,1.13f,length(u,v));
    }
    // Patchy disturbance affects regeneration, deadwood, flowers, grass and soil.
    // Sheltered stream banks act as an unburned corridor through the mosaic.
    float burn(float x,float y,float bank) const
    {
        if(region!=Recovery || bank<.75f) return 0;
        const float mosaic=.7f*noise(.031f*x,.031f*y,seed+514)
                          +.3f*noise(.079f*x,.079f*y,seed+515);
        return ramp(.31f,.63f,mosaic)*ramp(.75f,8.5f,bank);
    }
    static float head(float d) { return .032f*std::max(0.f,d-8.f)+.075f*std::max(0.f,d-85.f); }
    Cell cell(float x,float y,const Section& s) const
    {
        Cell out;
        const float rel=x-s.x, d=std::abs(rel), sign=rel<0?-1.f:1.f;
        const int side=rel<0?0:1;
        const float slope=branchSlope(side,d);
        const float alongX=sign+s.dx*slope;
        const float radius=1.03f+.35f*climate.runoff+.24f*std::sin(.164f*d+phase[side+2])+.35f*noise(d*.123f,0,seed+6);
        const float stream=std::abs(y-branch(side,d))/length(alongX,slope)-radius;
        const float main=d/std::sqrt(1+s.dx*s.dx)-s.radius;
        const float tributary=ramp(1.9f,-1.9f,stream-main)*ramp(1.2f,7.5f,d);
        float dist=smin(main,stream,2.65f);
        float splitFlow=0;
        if(form==Island && s.activity>.0001f)
        {
            const float dx=s.dx+s.splitSlope;
            const float bypass=std::abs(rel-s.split)/std::sqrt(1.f+dx*dx)
                              -(1.74f+.46f*noise(y*.15f,0,seed+71))*ramp(.02f,.28f,s.activity);
            splitFlow=ramp(1.4f,-1.4f,bypass-dist);
            dist=smin(dist,bypass,1.21f);
        }
        if(form==PointBar) dist-=s.activity*sideBar*sign*std::min(d*.44f,3.25f);
        const float grit=noise(x*.76f,y*.76f,seed+23);
        const float rag=noise(x*.33f,y*.33f,seed+8);
        const float shore=dist+(.55f*(rag-.5f)+.24f*(grit-.5f))*ramp(-1.5f,-.3f,dist);
        out.bank=shore;
        // A common cross-channel head on the lower reach prevents water
        // climbing over the island on its way back to the main course.
        out.water=s.level+(head(d)-ramp(-17,-27,y)*head(std::min(d,36.f)))*climate.grade;
        const float flowX=-mix(s.dx+splitFlow*s.splitSlope,alongX,tributary), flowY=-mix(1.f,slope,tributary);
        const float speed=(1+.23f*std::sin(.24f*y+phase[11])+.32f*tributary
                          +.35f*ramp(.8f,-1.8f,dist))/length(flowX,flowY);
        out.flowX=speed*s.current*flowX;
        out.flowY=speed*s.current*flowY;
        if(shore<0)
        {
            float depth=(1.32f-.65f*tributary-.71f*splitFlow)*(.81f+.33f*rag+.18f*grit);
            if(form==Pool) depth+=1.84f*s.activity;
            if(form==Rapids) depth*=1.f-.66f*s.activity;
            if(form==PointBar) depth*=1.f-s.activity*sat(.48f+.14f*rel*sideBar)*.81f;
            out.land=out.water-depth*(1-std::exp(shore*(.57f+.44f*tributary)));
            out.wet=1;
            return out;
        }
        // A depositional bar, the floodplain, wooded foothills, then eroded relief.
        // The high-frequency terms fade out below the local sampling resolution.
        const float tall=noise(x*.025f,y*.025f,seed+10);
        const float upland=noise(x*.0083f,y*.0083f,seed+11);
        const float mound=noise(x*.076f,y*.076f,seed+19);
        const float lip=.22f+.73f*noise(x*.112f,y*.112f,seed+3);
        const float bank=(1-std::exp(-.49f*shore))*lip;
        const float pad=ramp(0,5,shore)*(.042f*grit+.14f*rag+.42f*mound+.86f*tall);
        const float hill=ramp(2,38,shore)*(.51f+2.74f*tall+.69f*mound)
                         +ramp(14,98,shore)*(2+16.f*upland+4.f*tall);
        const float r=length(x,y);
        float mountain=0;
        if(region==Downs || region==Fen)
        {
            // Long, soft folds in chalk terrain. The fen keeps its basin flat
            // all the way to the moraine at the horizon.
            const float fold=noise((x+.56f*y)*.0067f,(y-.24f*x)*.0034f,seed+904);
            const float low=ramp(6,58,shore)*ramp(28,142,r);
            const float far=ramp(135,510,r)*ramp(3,120,shore);
            mountain=region==Downs?low*(4+35*fold*fold)+far*(21+66*upland):
                                  low*(2+11*fold)+far*(9+45*upland);
        }
        else if(r>84.f)
        {
            const float warp=92.f*(noise(x*.0031f,y*.0031f,seed+61)-.5f);
            const float outer=.74f*std::abs(x+.23f*y+warp)+.47f*std::abs(y-.27f*x-warp);
            const float ranges=ramp(90.f+82.f*upland,640.f,.46f*r+.54f*outer);
            float ridge=0,amplitude=.57f,f=.002f;
            const float u=x+.41f*y+warp, v=y-.28f*x+.4f*warp;
            for(int octave=0;octave<6;++octave)
            {
                const float blade=1.f-std::abs(2.f*noise(u*f,v*f,seed+65+octave)-1.f);
                ridge+=blade*blade*amplitude;
                amplitude*=.52f; f*=2.06f;
            }
            const float headland=ramp(0.f,107.f+std::max(0.f,r-240.f)*.14f,shore);
            mountain=(ramp(84,245,r)*(5.f+31.f*ridge)+ranges*(28.f+129.f*ridge)
                     +ramp(470,1490,r)*(47.f+333.f*ridge))*headland;
        }
        const float scarp=(region==Gorge?.34f:region==Alpine?.18f:0.f)*ramp(3,28,shore)
                          *std::min(shore,88.f)*(.46f+.72f*tall);
        const float shelf=region==Fen?.24f+.62f*ramp(4,51,shore):1.f;
        out.land=out.water+shelf*(bank+pad+climate.relief*hill)+climate.relief*mountain+scarp;
        out.wet=sat(climate.humidity+.38f+.77f*std::exp(-.069f*shore)+.32f*(upland-.5f)+.28f*(mound-.5f)
                   -.17f*tall-.0071f*hill);
        return out;
    }
};

// Shading interpolates the normals. Loose gravel needs the slope of its
// supporting triangle, particularly along sharp spurs and cliff edges.
enum class SurfaceNormal { Smooth, Geometric };
inline Vec faceNormal(Vec b,Vec c)
{
    Vec n=GrassModel::cross(b,c);
    return (n.z<0?n*-1.f:n).unit();
}

// The piecewise linear interpolation below uses exactly the renderer's diagonal.
// This matters at sharp banks where bilinear interpolation can float a root.
struct Site
{
    float land,water,bank,wet,shade,cover,canopy,flowX,flowY;
    Vec normal;
    bool ledge=false;
};
struct World
{
    Course river;
    std::vector<float> axis;
    std::vector<Cell> terrain;
    std::vector<Individual> plants;
    std::array<int,FamilyCount> count{};
    std::array<int,StageCount> ages{};
    int n=0,mid=0;
    bool compactStrips=false;
    static constexpr int Core=152;
    static constexpr float CoreStep=.5f;

    void prepare(uint32_t key,bool wideShelf=false)
    {
        river=Course(key);
        compactStrips=false;
        plants.clear();
        count.fill(0); ages.fill(0);
        std::vector<float> distances;
        float step=CoreStep;
        for(float d=0;d<2300.f;d+=step)
        {
            distances.push_back(d);
            // The highland track and outcrops continue far beyond the old
            // floodplain. Spend the extra rows there, not out in the lake.
            if(wideShelf && d>=76.f)
            {
                if(d<188.f) step=1.25f;
                else if(d<420.f) step=2.25f;
                else if(d<800.f) step=3.35f;
                else step=std::min(36.f,step*1.052f);
            }
            else if(d>=76 && d<158) step=1.f;
            else if(d>=158) step=std::min(39.f,step*(d<290?1.026f:1.032f));
        }
        mid=int(distances.size())-1;
        n=mid*2+1;
        axis.resize(n);
        for(int k=0;k<=mid;++k) { axis[mid+k]=distances[k]; axis[mid-k]=-distances[k]; }
        terrain.resize(n*n);
    }
    void sampleRow(int j)
    {
        const float y=axis[j];
        const Section s=river.reach(y);
        for(int i=0;i<n;++i) terrain[n*j+i]=river.cell(axis[i],y,s);
    }
    // Approximate upland runoff on a coarser nested grid. Each receiver is the
    // steepest lower neighbour by metric slope, so the directed graph is acyclic.
    // Count contributing square metres in topological order. Water routing ends
    // in channels or closed hollows. Incision never touches the designed bed.
    void weather()
    {
        // Move loose material downslope on the exposed mountain belt. Pairwise
        // transfers use cell area so mass is preserved across spacing changes.
        // The riparian buffer protects the prescribed channel profiles.
        std::vector<float> widths(n,0);
        for(int k=1;k<n-1;++k) widths[k]=.5f*(axis[k+1]-axis[k-1]);
        auto transfer=[&](int i,int j,int offset,float run,float otherWidth,float selfWidth)
        {
            Cell& a=terrain[j*n+i];
            Cell& b=terrain[j*n+i+offset];
            if(a.bank<32 || b.bank<32) return;
            const float amount=.27f*std::max(0.f,std::abs(a.land-b.land)-run*.79f);
            if(amount==0) return;
            const float mass=std::min(std::min(a.land-a.water,b.land-b.water)*.096f,amount)
                           *std::min(selfWidth,otherWidth)*(a.land>b.land?1.f:-1.f);
            a.land-=mass/selfWidth;
            b.land+=mass/otherWidth;
        };
        for(int pass=0;pass<3;++pass)
        {
            for(int j=1;j<n-2;++j) for(int i=1;i<n-2;++i)
            {
                if(std::abs(axis[j])<145 && std::abs(axis[i])<145) continue;
                transfer(i,j,1,axis[i+1]-axis[i],widths[i+1],widths[i]);
                transfer(i,j,n,axis[j+1]-axis[j],widths[j+1],widths[j]);
            }
        }
        constexpr int stride=4;
        struct Drain
        {
            int next=-1,remaining=0;
            float area=0,slope=0,cut=0,damp=0;
        };
        const int m=(n-2)/stride+2;
        std::vector<int> nodes(m);
        std::vector<Drain> graph(m*m);
        std::vector<int> queue;
        queue.reserve(m*m);
        for(int i=0;i<m;++i) nodes[i]=std::min(i*stride,n-1);
        auto source=[&](int i,int j)->const Cell&{return terrain[n*nodes[j]+nodes[i]];};
        auto coord=[&](int i){return axis[nodes[i]];};
        for(int j=1;j<m-1;++j) for(int i=1;i<m-1;++i)
        {
            const Cell& c=source(i,j);
            if(c.bank<=0) continue;
            Drain& from=graph[m*j+i];
            from.area=(coord(i+1)-coord(i-1))*(coord(j+1)-coord(j-1))*.25f;
            for(int dy=-1;dy<=1;++dy) for(int dx=-1;dx<=1;++dx)
            {
                if(dx==0 && dy==0) continue;
                const float fall=c.land-source(i+dx,j+dy).land;
                if(fall<=0) continue;
                const float slope=fall/length(coord(i+dx)-coord(i),coord(j+dy)-coord(j));
                if(slope>from.slope) {from.slope=slope; from.next=m*(j+dy)+i+dx;}
            }
            if(from.next>=0) ++graph[from.next].remaining;
        }
        for(int k=0;k<m*m;++k) if(!graph[k].remaining) queue.push_back(k);
        for(size_t i=0;i<queue.size();++i)
        {
            Drain& from=graph[queue[i]];
            if(from.next>=0)
            {
                Drain& to=graph[from.next];
                to.area+=from.area;
                if(!--to.remaining) queue.push_back(from.next);
            }
            const float stream=std::sqrt(from.area)*river.climate.runoff;
            from.cut=std::min(.029f*stream*std::min(1.7f,from.slope),17.f);
            from.damp=sat(.041f*stream)*(1-ramp(.31f,.95f,from.slope));
        }
        for(int j=0;j<n;++j) for(int i=0;i<n;++i)
        {
            Cell& c=terrain[n*j+i];
            if(c.bank<.1f) continue;
            const int x=std::min(m-2,i/stride),y=std::min(m-2,j/stride);
            const int a=y*m+x;
            const float u=float(i-nodes[x])/(nodes[x+1]-nodes[x]),v=float(j-nodes[y])/(nodes[y+1]-nodes[y]);
            auto sample=[&](float Drain::*param)
            {
                return mix(mix(graph[a].*param,graph[a+1].*param,u),
                           mix(graph[a+m].*param,graph[a+m+1].*param,u),v);
            };
            const float damp=sample(&Drain::damp);
            c.wet=sat(c.wet+.29f*damp);
            c.land-=ramp(2,21,c.bank)*std::min(.25f*(c.land-c.water),sample(&Drain::cut));
        }
    }

    void normalRow(int j)
    {
        const int low=std::max(j-1,0),high=std::min(j+1,n-1);
        for(int i=0;i<n;++i)
        {
            const int l=std::max(i-1,0),r=std::min(i+1,n-1);
            terrain[n*j+i].normal=Vec{
                (terrain[n*j+l].land-terrain[n*j+r].land)/(axis[r]-axis[l]),
                (terrain[n*low+i].land-terrain[n*high+i].land)/(axis[high]-axis[low]),1
            }.unit();
        }
    }
    int index(float x) const
    {
        if(std::abs(x)<Core*CoreStep) return mid+int(std::floor(x/CoreStep));
        return std::clamp(int(std::upper_bound(axis.begin(),axis.end(),x)-axis.begin())-1,0,n-2);
    }
    Site site(float x,float y,SurfaceNormal mode=SurfaceNormal::Smooth) const
    {
        int i=index(x),j=index(y);
        int sx=1,sy=1;
        if(compactStrips)
        {
            if(j<mid-Grid::Span || j>=mid+Grid::Span) sx=Grid::stride(i-mid);
            if(i<mid-Grid::Span || i>=mid+Grid::Span) sy=Grid::stride(j-mid);
            if(sx>1) i-=(i-mid+Grid::Span)%sx;
            if(sy>1) j-=(j-mid+Grid::Span)%sy;
        }
        const float u=sat((x-axis[i])/(axis[i+sx]-axis[i]));
        const float v=sat((y-axis[j])/(axis[j+sy]-axis[j]));
        int a=n*j+i,b=a+(u>v?sx:sy*n),c=a+sx+sy*n;
        float wa=1-std::max(u,v),wb=std::abs(u-v),wc=std::min(u,v);
        // Intersect the ray from the intact corner to the fine edge, then
        // give the edge's two bracketing vertices its barycentric weight.
        auto split=[&](int& l,int& r,float& wl,float& wr,int start,int step,int spans)
        {
            const float weight=wl+wr;
            if(weight<=0) return;
            const float at=mix(axis[start],axis[start+spans],wr/weight);
            const int lo=std::clamp(index(at),start,start+spans-1);
            l+=(lo-start)*step;
            r=l+step;
            wr=weight*sat((at-axis[lo])/(axis[lo+1]-axis[lo]));
            wl=weight-wr;
        };
        if(sx>1)
        {
            if(j==mid+Grid::Span && u>v) split(a,b,wa,wb,i,1,sx);
            if(j+1==mid-Grid::Span && u<=v) split(b,c,wb,wc,i,1,sx);
        }
        if(sy>1)
        {
            if(i==mid+Grid::Span && u<=v) split(a,b,wa,wb,j,n,sy);
            if(i+1==mid-Grid::Span && u>v) split(b,c,wb,wc,j,n,sy);
        }
        const Cell& t=terrain[a]; const Cell& p=terrain[b]; const Cell& q=terrain[c];
        Vec normal;
        if(mode==SurfaceNormal::Geometric)
        {
            auto edge=[&](int k){return Vec{axis[k%n]-axis[a%n],axis[k/n]-axis[a/n],terrain[k].land-t.land};};
            normal=faceNormal(edge(b),edge(c));
        }
        else normal=(t.normal*wa+p.normal*wb+q.normal*wc).unit();
        auto blend=[&](float Cell::*member) { return wa*t.*member+wb*p.*member+wc*q.*member; };
        return {blend(&Cell::land),blend(&Cell::water),blend(&Cell::bank),blend(&Cell::wet),
                blend(&Cell::shade),blend(&Cell::cover),blend(&Cell::canopy),
                blend(&Cell::flowX),blend(&Cell::flowY),normal};
    }

    void shadeDisk(float x,float y,float radius,float opacity,bool litter)
    {
        const int maxX=index(x+radius)+1,maxY=index(y+radius)+1;
        for(int j=index(y-radius);j<=maxY;++j)
            for(int i=index(x-radius);i<=maxX;++i)
            {
                const float fall=sat(1-dot2(axis[i]-x,axis[j]-y)/(radius*radius));
                Cell& c=terrain[n*j+i];
                float& value=litter ? c.cover : c.shade;
                value+=(1.f-value)*fall*opacity;
                if(!litter && radius>1.9f)
                    c.canopy+=(1.f-c.canopy)*fall*opacity*ramp(1.9f,3.1f,radius);
            }
    }
    void add(const Individual& p)
    {
        plants.push_back(p); ++count[p.family]; ++ages[p.stage];
        if(p.family<Daisy && p.stage<Snag)
        {
            constexpr float crown[]={4.7f,3.6f,3.35f,4.75f,1.42f,1.15f,4.1f,4.7f,3.4f,3.2f,1.14f,1.66f};
            const bool slim=tree(p.family) && p.slot%Variants==1;
            const float radius=crown[p.family]*p.scale.x*(slim?.76f:1.f);
            shadeDisk(p.root.x,p.root.y,radius,(.37f+.44f*p.health)*(p.family==Birch?.72f:1.f),false);
        }
        if(herb(p.family)) return;
        const float radius=p.family==Stone ? p.scale.x*.88f : (shrub(p.family)?.62f:.86f)*p.scale.x;
        shadeDisk(p.root.x,p.root.y,std::max(.55f,radius),1.f,true);
    }
    // Spatial competition is evaluated in fixed hash order per cell, across
    // all species. Shrubs are evaluated after the light field has been built.
    void succession()
    {
        const uint32_t key=river.seed;
        constexpr float step=3.05f;
        constexpr int extent=68, size=extent*2+1;
        std::vector<int> owner(size*size,-1);
        plants.reserve(18500);
        for(int j=-extent;j<=extent;++j) for(int i=-extent;i<=extent;++i)
        {
            const uint32_t k=address(i,j,key+1249);
            auto r=[k](int lane){return random01(k,lane);};
            const float x=(i+.9f*r(0)-.45f)*step, y=(j+.9f*r(1)-.45f)*step;
            const Site s=site(x,y);
            if(s.bank<.58f || s.land<s.water+.19f || s.normal.z<.69f || s.land>63.f) continue;
            const float grove=noise(x*.048f,y*.048f,key+544);
            const float elevation=sat((s.land-4)*.067f);
            const float opening=ramp(4,23,s.bank);
            const float fringe=ramp(39,101,length(x,y));
            const float density=river.climate.forest*(.064f+.74f*grove*grove+.31f*fringe+.11f*elevation)
                              *(.47f+.53f*opening)*ramp(66,36,s.land);
            const float refuge=river.approach(x,y);
            const float riparian=river.region==Alpine?.13f:river.region==Gorge?.63f:1.f;
            const float waterline=mix(riparian,1.f,ramp(7,34,s.bank));
            const float edge=river.region==Alpine?.14f:river.region==Floodplain?.56f:
                             river.region==Downs?.031f:river.region==Fen?.37f:1.f;
            const float glade=edge==1.f?1.f:mix(edge,1.f,ramp(12,river.region==Downs?91:55,length(x,y)));
            if(r(2)>density*waterline*refuge*glade || (std::abs(y+14.f)<10 && s.bank<8)) continue;
            const float birchStand=noise(x*.025f,y*.025f,key+104);
            const float conifer=sat(river.climate.evergreen-.26f+.41f*elevation+.49f*(.56f-s.wet)
                                   +.84f*(.5f-birchStand));
            // Each species has a habitat preference and a separate stand signal.
            // The latter represents correlated dispersal from earlier generations.
            const float local=noise(.054f*x,.054f*y,key+965);
            const float mixStand=.64f*local+.36f*r(5);
            Family family;
            if(s.bank<7.6f && r(3)<river.climate.willow) family=Willow;
            else if(r(4)<conifer)
                family=mixStand<.401f?Pine:mixStand>.631f?Larch:Fir;
            else if(mixStand<.38f) family=Maple;
            else if(mixStand>.675f) family=Rowan;
            else family=r(16)<.14f+.53f*birchStand+.23f*s.wet?Birch:Oak;
            const float burn=river.burn(x,y,s.bank);
            const float vitality=sat(.73f-.38f*std::abs(s.wet-(needle(family)?.34f:family==Willow?.84f:.58f))
                                        +.49f*(r(6)-.45f)+.13f*(s.normal.z-.83f));
            const float age=r(7);
            Stage stage=age<.19f?Sapling:age>.832f?Veteran:Mature;
            if(r(8)<.026f+.091f*(1-vitality)) stage=r(9)<.48f?Fallen:Snag;
            if(burn>0)
            {
                // Some fire survivors keep their mature crowns. Most severely
                // burned cells contain a snag or a cohort of pioneer saplings.
                if(r(17)<.65f*burn) stage=r(18)<.18f?Fallen:Snag;
                else if(r(19)<.93f*burn) { stage=Sapling; family=r(20)<.73f?Birch:Rowan; }
            }
            const float growth=(stage==Sapling?.24f+.36f*r(10):stage==Veteran?1.04f+.22f*r(10):
                                .63f+.44f*r(10))*(.86f+.24f*vitality);
            const float sizeX=growth*(.82f+.36f*r(11))*(stage==Veteran?1.14f:1.f);
            const int cell=(j+extent)*size+(i+extent);
            bool blocked=false;
            for(int row=std::max(j-1,-extent);row<=j && !blocked;++row)
                for(int col=std::max(i-1,-extent);col<=std::min(i+1,extent);++col)
                {
                    const int slot=owner[(row+extent)*size+col+extent];
                    if(slot<0) continue;
                    const Individual& other=plants[slot];
                    if(dot2(x-other.root.x,y-other.root.y)<sqr(1.77f*(sizeX+other.scale.x)))
                    { blocked=true; break; }
                }
            if(blocked) continue;
            float yaw=GrassModel::Tau*r(12);
            if(stage==Fallen)
            {
                // Logs lie along the contour, clear of steep or submerged ground.
                yaw=std::atan2(s.normal.x,-s.normal.y)+(r(13)<.5f?3.141593f:0.f);
                const Site end=site(x+5.f*std::cos(yaw),y+5.f*std::sin(yaw));
                if(end.bank<0 || std::abs(end.land-s.land)>.65f || s.normal.z<.92f) stage=Snag;
            }
            owner[cell]=int(plants.size());
            // The same three batch slots now describe branch habit. Juveniles
            // favour an upright leader. Veterans retain a mix of intact and
            // broken crowns. Deadwood uses the family's separate mesh.
            const float habit=r(14);
            const int form=stage==Sapling?1:stage==Veteran?(habit<.78f?2:0):
                           habit<.55f?0:habit<.76f?1:2;
            const int slot=stage>=Snag ? deadMesh(family) : family*Variants+form;
            add({{x,y,s.land},{sizeX,sizeX,stage==Fallen?growth*.59f:growth},yaw,
                 stage>=Snag?0.f:vitality,r(15),s.wet,family,stage,slot});
        }
        for(int j=-69;j<=69;++j) for(int i=-69;i<=69;++i)
        {
            const uint32_t k=address(i,j,key+844);
            const float x=(i+random01(k,0)-.5f)*1.86f, y=(j+random01(k,1)-.5f)*1.86f;
            const Site s=site(x,y);
            if(s.bank<.38f || s.land-s.water<.14f || s.normal.z<.75f || s.cover>.31f || s.shade>.85f) continue;
            const float density=noise(x*.106f,y*.106f,key+73);
            const float light=1-std::abs(.35f-s.shade);
            if(random01(k,2)>(.014f+.61f*sqr(density))*light*(.71f+.37f*s.wet)
                    *river.climate.thicket*river.approach(x,y)*(1-.73f*river.burn(x,y,s.bank))) continue;
            const float patch=noise(.062f*x,.062f*y,key+863);
            const float pick=.51f*patch+.49f*random01(k,3)+.33f*(s.wet-.47f)-.28f*(river.climate.evergreen-.4f);
            const Family family=pick<.379f ? Juniper : pick<.557f ? Hazel : pick<.694f ? Dogwood : Elder;
            const float growth=.39f+.84f*random01(k,4);
            const float width=growth*(.76f+.48f*random01(k,5));
            add({{x,y,s.land},{width,width,growth},GrassModel::Tau*random01(k,6),.42f+.56f*random01(k,7),
                 random01(k,8),s.wet,family,growth<.59f?Sapling:growth>1.13f?Veteran:Mature,
                 family*Variants+int(Variants*random01(k,9))});
        }
        // Bar gravels occur in sorted groups. A second, sparse population supplies
        // glacial boulders in the woodland and talus at the slope break.
        for(int scale=0;scale<2;++scale)
        {
            const int range=scale?66:118;
            const float cellSize=scale?2.47f:.61f;
            for(int j=-range;j<=range;++j) for(int i=-range;i<=range;++i)
            {
                const uint32_t k=address(i,j,key+222+scale);
                const float x=(i+random01(k,0)-.5f)*cellSize, y=(j+random01(k,1)-.5f)*cellSize;
                const Site s=site(x,y);
                const float rapid=river.form==Rapids ? ramp(21.f,8.f,std::abs(y-river.focusY))*ramp(2.7f,-.9f,s.bank):0;
                if(s.cover>.48f || s.bank< -2.95f-2.f*rapid || (!scale && s.bank>2.9f)) continue;
                const float cluster=noise(x*.33f,y*.33f,key+955);
                const float bank=1-ramp(.15f,2.9f,std::abs(s.bank));
                const float chance=scale ? .018f+.36f*bank+.52f*ramp(.93f,.65f,s.normal.z)+.65f*rapid
                                         : bank*(.15f+.86f*cluster);
                if(random01(k,2)>chance*(scale?river.approach(x,y):1.f)) continue;
                const float radius=scale ? .38f+(1.74f-.63f*rapid)*sqr(random01(k,3)) : .057f+.36f*sqr(random01(k,3));
                const float height=radius*(.36f+.61f*random01(k,4));
                if(s.land+.72f*height<s.water) continue;
                add({{x,y,s.land-.21f*height},{radius,radius*(.55f+.49f*random01(k,5)),height},
                     GrassModel::Tau*random01(k,6),1.f,random01(k,7),s.wet,Stone,Mineral,
                     StoneSlot+int(Variants*random01(k,8))});
            }
        }
    }

    // Patch-forming herbs have separate random streams from trees. More flowers
    // can never move an old oak or change a boulder at the confluence.
    void understory()
    {
        const uint32_t key=river.seed;
        for(int j=-89;j<=89;++j) for(int i=-89;i<=89;++i)
        {
            const uint32_t k=address(i,j,key+345211);
            auto r=[k](int c){ return random01(k,c); };
            const float x=.74f*(i-.5f+r(0)),y=.74f*(j-.5f+r(1));
            const Site s=site(x,y);
            if(s.bank<-.33f || s.land-s.water<-.205f || s.cover>.59f || s.normal.z<.74f) continue;
            const float patch=noise(.16f*x,.16f*y,key+684);
            const float edge=noise(.055f*x,.055f*y,key+224);
            const float selector=.77f*edge+.23f*r(3);
            Family family;
            if(s.bank<.94f && s.wet>.78f)
            {
                if(r(4)>(.19f+.72f*patch)*river.climate.reeds*river.approach(x,y)) continue;
                family=Bulrush;
            }
            else if(s.shade>.31f && s.wet>.31f)
            {
                if(r(4)>.14f+.6f*patch*s.shade) continue;
                family=Fern;
            }
            else
            {
                if(s.bank<.78f || s.shade>.58f) continue;
                const float spread=.024f+.62f*ramp(.44f,.92f,patch);
                if(r(4)>river.climate.flowers*spread*(1-.87f*s.shade)) continue;
                if(river.region==Recovery && r(7)<.94f*river.burn(x,y,s.bank)) family=Fireweed;
                else if(river.region==Downs && r(7)<.71f) family=selector<.43f?Poppy:selector<.72f?Yarrow:Daisy;
                else if(river.region==Boreal && s.wet<.49f && r(7)<.53f) family=Heather;
                else if(river.region==Alpine && selector<.44f) family=r(7)<.71f?Lupine:Bellflower;
                else if(s.wet<.26f && r(9)<.64f) family=Heather;
                else if(selector<.274f) family=Fireweed;
                else if(selector<.371f) family=Bellflower;
                else if(selector<.478f) family=Daisy;
                else if(selector<.582f) family=Buttercup;
                else if(selector<.667f) family=Lupine;
                else if(selector<.758f) family=Yarrow;
                else family=Poppy;
            }
            const int colony=family==Bulrush || family==Fern ? 1+int(2*r(15)) : 1+int(3*r(14));
            for(int m=0;m<colony;++m)
            {
                const uint32_t id=hash(k+uint32_t(421*m));
                const float direction=GrassModel::Tau*random01(id,23);
                const float spread=m==0?0.f:.22f+.55f*random01(id,22);
                const float u=x+spread*std::cos(direction),v=y+spread*std::sin(direction);
                const Site soil=site(u,v);
                if(soil.cover>.65f || soil.normal.z<.74f || (family==Bulrush ?
                   (soil.bank>1.6f || soil.land-soil.water<-.22f) : soil.land<soil.water+.07f)) continue;
                const float height=(.69f+.57f*random01(id,16))*(.85f+.32f*soil.wet)*(family==Bulrush?.87f:1.f);
                const float width=height*(.89f+.38f*random01(id,17));
                add({{u,v,soil.land},{width,width,height},direction,.43f+.54f*random01(id,19),
                     random01(id,20),soil.wet,family,Herb,HerbSlot+family-Daisy});
            }
        }
        // Shade out the fine grasses under rosettes after flower placement.
        // The ordering of herb candidates cannot feed back into their habitat.
        for(const auto& p:plants) if(herb(p.family))
            shadeDisk(p.root.x,p.root.y,(p.family==Fern?.80f:.55f)*p.scale.x,p.family==Fern?.79f:.36f,true);
    }
    bool meadow(float x,float y,uint32_t rank,Site& s,float& size,float& dry) const
    {
        s=site(x,y);
        if(s.bank<.18f || s.land-s.water<.09f || s.normal.z<.77f) return false;
        const float edge=sat(.21f+.85f*ramp(.2f,1.69f,s.bank)+.47f*(noise(.47f*x,.47f*y,river.seed+12)-.5f));
        const float burn=river.burn(x,y,s.bank);
        if(random01(hash(rank^river.seed),3) >= edge*(1-.85f*s.cover)*(1-.67f*s.shade)*(1-.61f*burn)) return false;
        size=(.62f+.59f*s.wet+.17f*noise(.3f*x,.3f*y,river.seed+10))*(1-.29f*s.shade)*(1-.41f*s.cover);
        size*=river.region==Fen?1.22f:1.f-.41f*burn;
        dry=sat(.63f*dry+.48f*(1.f-s.wet)-.07f*s.shade+.23f*burn+(river.region==Downs?.31f:0.f));
        return true;
    }
    void generate(uint32_t key)
    {
        prepare(key);
        for(int j=0;j<n;++j) sampleRow(j);
        weather();
        for(int j=0;j<n;++j) normalRow(j);
        succession();
        understory();
    }
};
}
