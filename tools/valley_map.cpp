// Browser adapter for the Unreal layout model. No DOM, RNG, file or network calls.
// Compile as a WASI reactor with tools/build_map.py. The browser supplies a seed
// and reads one RGBA map, a census and point samples directly from linear memory.
#include "ValleyModel.h"
#include <array>

namespace
{
using namespace Valley;
World world;
constexpr int Width=1152, Height=648;
std::array<uint32_t,Width*Height> pixels;
std::array<int32_t,8+FamilyCount+StageCount> census;
std::array<int32_t,Fallen+1> stages;
std::array<float,12> sample;
constexpr int All=-1, Dead=-2;

struct Color
{
    float r,g,b;
    Color shade(float f) const { return {r*f,g*f,b*f}; }
    uint32_t pack() const
    {
        auto u=[](float x) {return uint32_t(std::clamp(x,0.f,255.f)+.5f);};
        return u(r)|(u(g)<<8u)|(u(b)<<16u)|0xff000000u;
    }
};
Color tint(Color a, Color b, float t)
{
    t=sat(t);
    return {mix(a.r,b.r,t),mix(a.g,b.g,t),mix(a.b,b.b,t)};
}
Color contour(Color base, float height, float line)
{
    const float v=height*.20f;
    const float d=std::abs(v-std::floor(v+.5f));
    return base.shade(1.f-.24f*ramp(line,0.f,d));
}
Color paint(const Site& s, float x,float y, int layer, float metres)
{
    const float sun=std::clamp(.47f+.53f*s.normal.z+.41f*(s.normal.y-s.normal.x),.43f,1.19f);
    const float depth=s.water-s.land;
    if(depth>0.f)
    {
        const float stream=sat(depth*1.35f);
        const float noisePhase=.35f*std::sin(2.2f*x-5.2f*y)+.65f*std::sin(1.1f*x+2.8f*y);
        auto c=tint({149,212,195},{23,99,130},stream);
        return c.shade(1.f+.052f*noisePhase);
    }
    const float band=std::min(.15f,.008f+metres*.28f*(1.f-s.normal.z*s.normal.z));
    if(layer==1) return tint({235,199,132},{22,85,102},s.wet).shade(sun);
    if(layer==2) return tint({230,217,183},{23,73,52},s.shade*1.28f).shade(sun);
    if(layer==3)
    {
        Color c=tint({106,155,122},{237,215,156},s.land/17.f);
        c=tint(c,{150,103,78},(s.land-17.f)/42.f);
        return contour(tint(c,{255,250,234},(s.land-59.f)/68.f),s.land,band).shade(sun);
    }
    Color c=tint({214,193,121},{119,161,98},s.wet+.04f);
    c=tint(c,{214,199,165},ramp(4.f,0.f,s.bank));
    c=tint(c,{132,113,101},world.river.burn(x,y,s.bank)*.89f);
    c=tint(c,{146,134,116},ramp(.9f,.67f,s.normal.z)+ramp(32.f,62.f,s.land));
    c=tint(c,{236,235,219},ramp(76.f,129.f,s.land));
    c=tint(c,{35,85,50},s.shade*.75f);
    return contour(c,s.land,band).shade(sun);
}
// Stage zero is the unfiltered map. A selected stage is one-based so a
// sapling filter can be distinguished from no filter. The general map's
// stage histogram covers trees only. Shrubs have their own family views.
bool matches(const Individual& p, int family, int stage)
{
    if(stage && (int(p.stage)+1!=stage || (family==All && !tree(p.family))))return false;
    if(family==Dead)return p.stage==Snag || p.stage==Fallen;
    return family==All || p.family==family;
}
void stamp(const Individual& p,float scale,int focus,int stage)
{
    const bool highlight=focus!=All || stage;
    if(highlight?!matches(p,focus,stage):herb(p.family))return;
    const float x=p.root.x*scale+Width*.5f,y=-p.root.y*scale+Height*.5f;
    const bool bare=p.stage==Snag || p.stage==Fallen;
    const float meters=p.family==Stone?.57f:shrub(p.family)?.89f:bare?.67f:needle(p.family)?1.74f:2.38f;
    const float radius=highlight?3.8f:std::max(.9f,meters*scale*p.scale.x);
    if(x<-radius || x>=Width+radius || y<-radius || y>=Height+radius)return;
    const Color leaf=needle(p.family)?Color{41,92,65}:shrub(p.family)?Color{130,151,63}:Color{90,134,58};
    const Color col=p.family==Stone?Color{145,133,119}:bare?Color{100,70,57}:leaf;
    for(int v=std::max(0,int(y-radius));v<=std::min(Height-1,int(y+radius));++v)
    for(int u=std::max(0,int(x-radius));u<=std::min(Width-1,int(x+radius));++u)
    {
        const float a=(u-x)/radius,b=(v-y)/radius,r=a*a+b*b;
        if(r>1.f) continue;
        const float light=1.14f-.23f*r-.22f*(a+b)+.34f*(p.variation-.5f);
        Color spot=highlight?(r>.62f?Color{93,36,30}:Color{255,102,54}):col.shade(light);
        pixels[v*Width+u]=spot.pack();
    }
}
}

#define MAP_API(name) extern "C" __attribute__((export_name(#name)))
MAP_API(generate) const int32_t* generate(int32_t seed)
{
    world.generate(uint32_t(seed));
    census.fill(0);
    census[0]=world.river.region; census[1]=world.river.form;
    census[2]=Width; census[3]=Height;
    for(int i=0;i<FamilyCount;++i)
    {
        const Family f=Family(i);
        const int n=world.count[i];
        census[tree(f)?4:shrub(f)?5:herb(f)?6:7]+=n;
        census[8+i]=n;
    }
    for(int i=0;i<StageCount;++i)census[8+FamilyCount+i]=world.ages[i];
    return census.data();
}
MAP_API(stageCounts) const int32_t* stageCounts(int focus)
{
    if(!world.n || focus<Dead || focus>=Daisy)return nullptr;
    stages.fill(0);
    for(const auto& p:world.plants)
        if(p.stage<=Fallen && matches(p,focus,int(p.stage)+1))++stages[p.stage];
    return stages.data();
}
MAP_API(map) const uint32_t* drawMap(int layer,int focus,float width,int stage)
{
    if(!world.n || !(width>=100 && width<=2048) || stage<0 || stage>Fallen+1) return nullptr;
    const float step=width/Width;
    const bool highlight=focus!=All || stage;
    for(int v=0;v<Height;++v)
    for(int u=0;u<Width;++u)
    {
        const float x=(u-Width*.5f)*step,y=(Height*.5f-v)*step;
        const auto s=world.site(x,y);
        const auto c=paint(s,x,y,layer,step);
        pixels[v*Width+u]=(highlight?tint(c,{247,241,221},.47f):c).pack();
    }
    if(layer==0 || highlight)
        for(const auto& p:world.plants)stamp(p,1.f/step,focus,stage);
    return pixels.data();
}
MAP_API(query) const float* query(float x,float y,int focus,int stage)
{
    if(!world.n || !(std::abs(x)<=1024.f && std::abs(y)<=1024.f) || stage<0 || stage>Fallen+1)return nullptr;
    const auto s=world.site(x,y);
    sample={s.land,std::max(0.f,s.water-s.land),s.wet,s.shade,s.flowX,s.flowY,
            -1,-1,0,0,0,world.river.burn(x,y,s.bank)};
    float best=focus==All && !stage?4.f:25.f;
    for(const auto& p:world.plants)
    {
        if(!matches(p,focus,stage))continue;
        const float d=dot2(x-p.root.x,y-p.root.y);
        if(d>=best)continue;
        best=d;
        sample[6]=float(p.family); sample[7]=float(p.stage); sample[8]=p.health;
        sample[9]=p.root.x; sample[10]=p.root.y;
    }
    return sample.data();
}
MAP_API(nextSeed) int32_t nextSeed(int32_t start,int region,int reach)
{
    if(region<-1 || region>=RegionCount || reach<-1 || reach>=FormCount)return start;
    // Bounded even when a requested climate and channel cannot occur together.
    for(uint32_t i=1;i<=4096;++i)
    {
        const uint32_t key=uint32_t(start)+i;
        if((region<0 || Course::regionFor(key)==region) && (reach<0 || Course(key).form==reach))
            return int32_t(key);
    }
    return start;
}
