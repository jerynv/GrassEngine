#include "ValleyModel.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <limits>

using namespace Valley;
static uint32_t fingerprint(const World& w)
{
    uint32_t out=0;
    auto add=[&](float value){
        assert(std::isfinite(value));
        uint32_t bits; std::memcpy(&bits,&value,sizeof(bits));
        out=hash(out^bits);
    };
    for(auto& c:w.terrain)
    {
        add(c.land); add(c.water); add(c.bank); add(c.wet); add(c.flowX); add(c.flowY);
        add(c.shade); add(c.canopy); add(c.cover); add(c.normal.x); add(c.normal.y); add(c.normal.z);
    }
    for(auto& p:w.plants)
    {
        add(p.root.x); add(p.root.y); add(p.root.z); add(p.yaw); add(p.scale.x);
        add(p.scale.y); add(p.scale.z); add(p.health); add(p.variation); add(p.wetness);
        add(float(p.family)); add(float(p.slot)); add(float(p.stage));
    }
    return out;
}
static void connected(const World& w)
{
    // Use the actual six neighbours of the rendered grid. A disconnected pool,
    // a missing mouth or an island of water under a bank fails this check.
    const int first=w.index(-135),last=w.index(135);
    std::vector<bool> visited(w.n*w.n,false);
    std::vector<int> queue={w.mid*w.n+w.mid};
    visited[queue.front()]=true;
    const int n=w.n;
    for(size_t k=0;k<queue.size();++k)
    {
        const int id=queue[k],i=id%n,j=id/n;
        if(i==0 || i==n-1 || j==0 || j==n-1) continue;
        for(int other:{id-1,id+1,id-n,id+n,id-n-1,id+n+1})
        {
            if(!visited[other] && w.terrain[other].land<w.terrain[other].water)
            {
                queue.push_back(other);
                visited[other]=true;
            }
        }
    }
    int count=0;
    for(int j=first;j<=last;++j) for(int i=first;i<=last;++i)
    {
        int id=j*n+i;
        if(w.terrain[id].water<=w.terrain[id].land) continue;
        if(!visited[id]) ++count;
    }
    if(count) std::fprintf(stderr,"disconnected water vertices %d, key %u\n",count,w.river.seed);
    assert(count==0);
}
static void check(const World& w)
{
    connected(w);
    assert(w.axis[w.mid]==0);
    for(int j=1;j<w.n;++j) assert(w.axis[j]>w.axis[j-1]);
    for(int k=0;k<w.n*w.n;++k)
    {
        auto& c=w.terrain[k];
        assert(c.wet>=0 && c.wet<=1 && c.shade>=0 && c.shade<=1 && c.cover>=0 && c.cover<=1);
        assert(c.canopy>=0 && c.canopy<=c.shade+.00001f);
        assert(std::abs(c.normal.dot(c.normal)-1)<.00001f);
        assert(c.flowY<0);
        if(c.bank<0) assert(c.water>=c.land); else assert(c.water<=c.land);
    }
    // A high meadow can have no streamside willows. Test the biome mix
    // directly instead of imposing a minimum for every species in every zone.
    int woody=0,flowering=0;
    for(int i=0;i<Daisy;++i) if(w.count[i]>5) ++woody;
    for(int i=Daisy;i<Stone;++i) if(w.count[i]>5) ++flowering;
    assert(woody>=10 && flowering>=6 && w.count[Stone]>10);
    if(w.river.region==Floodplain) assert(w.count[Willow]>15 && w.count[Bulrush]>25);
    if(w.river.region==Boreal) assert(w.count[Fir]+w.count[Pine]>w.count[Maple]+w.count[Oak]);
    if(w.river.region==Alpine) assert(w.count[Lupine]>w.count[Willow]);
    if(w.river.region==Downs) assert(w.count[Poppy]+w.count[Yarrow]>w.count[Fern]);
    if(w.river.region==Fen) assert(w.count[Bulrush]>125 && w.count[Willow]>24);
    if(w.river.region==Recovery)
    {
        assert(w.ages[Snag]>500 && w.count[Fireweed]>200);
        int scorched=0;
        for(const auto& p:w.plants)
            if(p.stage==Snag && w.river.burn(p.root.x,p.root.y,w.site(p.root.x,p.root.y).bank)>.64f)
                ++scorched;
        assert(scorched>250);
        assert(w.river.burn(10,20,0)==0);
    }
    for(int i=0;i<StageCount;++i) if(i!=Fallen) assert(w.ages[i]>0);
    assert(w.ages[Snag]+w.ages[Fallen]>15);
    for(auto& p:w.plants)
    {
        assert(p.slot>=0 && p.slot<MeshSlots && p.health>=0 && p.health<=1);
        if(p.family==Stone) { assert(p.family==familyOf(p.slot)); continue; }
        const Site s=w.site(p.root.x,p.root.y);
        assert(s.land==p.root.z);
        if(p.family==Bulrush) assert(s.land>=s.water-.22f && s.bank<=1.6f);
        else assert(s.land>s.water && s.bank>0);
        assert(p.family==familyOf(p.slot));
        assert(p.scale.z>0 && p.scale.x>0);
        if(tree(p.family) && p.stage==Sapling) assert(p.slot%Variants==1);
        if(tree(p.family) && p.stage==Veteran) assert(p.slot%Variants!=1);
        if(p.stage==Fallen || p.stage==Snag) assert(p.health==0 && p.slot>=DeadSlot && p.slot<StoneSlot);
    }
    for(int channel=-1;channel<2;++channel)
    {
        float last=-std::numeric_limits<float>::infinity();
        for(int i=0;i<=1040;++i)
        {
            const float d=.125f*i;
            const float y=channel<0 ? d*2-130.f : w.river.branch(channel,d);
            const auto s=w.river.reach(y);
            const float x=s.x+(channel<0 ? 0 : (channel==0?-d:d));
            const auto c=w.river.cell(x,y,s);
            assert(c.water>last && c.water>c.land);
            last=c.water;
            const auto actual=w.site(x,y);
            if(std::max(std::abs(x),std::abs(y))<=125.f && actual.water<=actual.land)
            {
                std::printf("dry reach key=%u channel=%d d=%f x=%f y=%f bank=%f\n",w.river.seed,channel,d,x,y,actual.bank);
                assert(false);
            }
        }
    }
    const auto& river=w.river;
    const auto mid=river.reach(river.focusY);
    const auto center=w.site(mid.x,river.focusY);
    const float depth=center.water-center.land;
    assert(depth>0);
    if(river.form==Island)
    {
        // Both wet threads must meet above and below an actual dry island.
        assert(w.site(mid.x+mid.split*.66f,river.focusY).bank>0);
        float prev=-1e6f;
        for(int k=0;k<=320;++k)
        {
            const float y=river.focusY+river.span*(float(k)/160-1);
            const auto reach=river.reach(y);
            const auto bypass=w.site(reach.x+reach.split,y);
            assert(bypass.water>bypass.land && bypass.water>prev);
            assert(bypass.flowY<0 && bypass.bank<0);
            prev=bypass.water;
        }
    }
    if(river.form==Pool) assert(mid.radius>12 && depth>2.3f && mid.current<.3f);
    if(river.form==Rapids) assert(mid.current>2 && depth<.77f);
    if(river.form==PointBar)
    {
        const float d=river.sideBar*4.f;
        const auto shoal=w.site(mid.x+d,river.focusY);
        const auto deep=w.site(mid.x-d,river.focusY);
        assert(shoal.water>shoal.land && shoal.water-shoal.land<deep.water-deep.land);
    }
    int count=0;
    GrassModel::scatter(18000,7200,7200,w.river.seed,[&](int i,const GrassModel::Patch& patch){
        Site s;
        float sz=0,dry=patch.dry;
        if(!w.meadow(patch.x*.01f,patch.y*.01f,i,s,sz,dry)) return;
        ++count;
        assert(sz>0 && dry>=0 && dry<=1 && s.land>s.water && s.bank>0);
    });
    assert(count>4500 && count<18000);
    int inner=0,rim=0;
    GrassModel::scatter(18000,17250,17250,w.river.seed,[&](int,const GrassModel::Patch& p){
        const float radius=std::max(std::abs(p.x),std::abs(p.y));
        assert(radius<17250 && p.spread>=.92f && p.spread<2.f);
        if(radius<4000) ++inner;
        if(radius>15500) ++rim;
    },.366f);
    assert(inner>1900 && rim>1400);
}
int main(int argc,char** argv)
{
    World w; uint32_t a=0;
    if(argc==2)
    {
        const int n=std::atoi(argv[1]);
        assert(n>0);
        int regions[RegionCount]={},forms[FormCount]={};
        int population[FamilyCount]={};
        int minimum=100000,maximum=0;
        for(int i=0;i<n;++i)
        {
            const uint32_t key=hash(uint32_t(i)+75123);
            w.generate(key);
            ++regions[w.river.region]; ++forms[w.river.form];
            for(int j=0;j<FamilyCount;++j) population[j]+=w.count[j];
            minimum=std::min(minimum,int(w.plants.size()));
            maximum=std::max(maximum,int(w.plants.size()));
            if(i%16==0) {std::printf("sweep %d/%d key %u\n",i,n,key); std::fflush(stdout);}
            check(w);
        }
        if(n>=64) for(int k:population) assert(k>4*n);
        std::printf("PASS %d seeds, populations %d..%d, regions",n,minimum,maximum);
        for(int k:regions) { if(n>=128) assert(k>0); std::printf(" %d",k); }
        std::printf(" reaches");
        for(int k:forms) { if(n>=128) assert(k>0); std::printf(" %d",k); }
        std::puts("");
        return 0;
    }
    for(uint32_t seed: {1337u,17u,1u,0u,42u,2u,5u,12u,0x7fffffffu,0x80000000u,0xffffffffu,9000u,1337u})
    {
        const auto start=std::chrono::steady_clock::now();
        w.generate(seed);
        auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        const auto code=fingerprint(w);
        if(a==0) a=code;
        assert((seed==1337u)==(a==code));
        std::printf("%10u grid=%d region=%d reach=%d %08x %.2fms  counts",seed,w.n,int(w.river.region),int(w.river.form),code,elapsed);
        for(int n:w.count) std::printf(" %d",n);
        std::printf("  states");
        for(int n:w.ages) std::printf(" %d",n);
        std::puts("");
        std::fflush(stdout);
        check(w);
    }
    std::puts("PASS drainage, intersections, sample bounds, habitat, growth, stable replay");
}
