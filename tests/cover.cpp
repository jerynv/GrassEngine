#include "ValleyCover.h"
#include "../Unreal/GrassEngine/Source/GrassEngineEditor/Private/GrassTile.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <numeric>
#include <vector>

namespace
{
void groundMask()
{
    Valley::World world;
    world.prepare(1337);
    const int m=world.mid,n=world.n;
    Valley::MeadowCover cover(world);
    auto& center=world.terrain[m*n+m];
    center.land=1;
    center.bank=1;
    // A root contributes to four neighbours without changing total mass.
    assert(!cover.sample(m,m));
    cover.add(.125f,.375f,1,1);
    assert(std::abs(1.f-std::accumulate(cover.mass.begin(),cover.mass.end(),0.f))<1e-6f);
    assert(cover.mass[m*n+m]==.1875f && cover.mass[(m+1)*n+m]==.5625f);
    assert(cover.sample(m,m)>0);
    center.water=1;
    assert(!cover.sample(m,m));
    center.water=0;
    center.bank=-.1f;
    assert(!cover.sample(m,m));
    center.bank=1;
    center.normal.z=.2f;
    assert(!cover.sample(m,m));
    center.normal.z=1;
    cover.add(world.axis.back()+1,.5f,1,1);
    cover.add(2,2,1,0);
    assert(std::accumulate(cover.mass.begin(),cover.mass.end(),0.f)==1.f);
    cover.add(world.axis.front(),world.axis.back(),1,1);
    assert(cover.sample(0,n-1)==0);
    // Match a constant tuft density across 0.5m and 1m vertex spacing,
    // including the mixed-support points at the boundary.
    Valley::MeadowCover uniform(world);
    const int edge=m+Valley::World::Core;
    for(int j=m-2;j<=m+2;j++)for(int i=edge-3;i<=edge+3;i++)
    {
        const float y=world.axis[j];
        for(float x=world.axis[i];x<world.axis[i+1];x+=.5f)
            uniform.add(x+.25f,y+.25f,1,1);
    }
    int value=-1;
    for(int i=edge-1;i<=edge+1;++i)
    {
        auto& s=world.terrain[m*n+i];
        s.land=2;
        s.bank=1;
        const int count=uniform.sample(i,m);
        assert(count>0 && count<255 && (value<0||count==value));
        value=count;
    }
    std::printf("Ground coverage across spacing change %d/255\n",value);
}

void plantedValleys()
{
    // Exercise the real, non-uniform terrain with the same field parameters as
    // River Valley. Check both sides of the handoff, at roots and at vertices.
    constexpr uint32_t seeds[]={1337,9000,0,5,12,2,1,17};
    for(uint32_t seed:seeds)
    {
        Valley::World world;
        world.generate(seed);
        Valley::MeadowCover cover(world);
        const int n=world.n;
        const auto& axis=world.axis;
        struct Root { float x,y; };
        std::vector<Root> roots;
        // A vertex can be reached only from one of the cells that touch it.
        std::vector<bool> supported(n*n,false);
        GrassModel::scatter(344000,17250,17250,seed,[&](int rank,const GrassModel::Patch& p){
            const float x=float(.01*p.x),y=float(.01*p.y);
            Valley::Site site;
            float size=0,dry=p.dry;
            if(!world.meadow(x,y,uint32_t(rank),site,size,dry))return;
            const float border=17250.f-std::max(std::abs(p.x),std::abs(p.y));
            const float taper=.08f+.92f*GrassModel::smooth(border/1240.f);
            cover.add(x,y,p.spread,p.height*size*taper);
            const int corner=world.index(y)*n+world.index(x);
            for(int offset:{0,1,n,n+1})supported[corner+offset]=true;
            roots.push_back({x,y});
        },.366f);
        std::vector<uint8_t> alpha(n*n);
        int empty=0,covered=0;
        for(int j=0;j<n;j++)for(int i=0;i<n;i++)
        {
            const int k=j*n+i;
            const auto& site=world.terrain[k];
            alpha[k]=cover.sample(i,j);
            if(!supported[k] || site.land<=site.water || site.bank<=0.f || site.normal.z<.68f)
                assert(alpha[k]==0);
            if(alpha[k])++covered;
        }
        // Interpolate over the two actual ground triangles. A four-corner
        // bilinear lookup here could hide a missing triangle at the river.
        for(auto p:roots)
        {
            const int x=world.index(p.x),y=world.index(p.y),a=y*n+x;
            const float u=(p.x-axis[x])/(axis[x+1]-axis[x]);
            const float v=(p.y-axis[y])/(axis[y+1]-axis[y]);
            const float weight=(1.f-std::max(u,v))*alpha[a]+std::abs(u-v)*alpha[a+(u>v?1:n)]
                               +std::min(u,v)*alpha[a+n+1];
            if(weight<=0.f)
            {
                // Roots deliberately taper over the outer 12.4 metres.
                // No normally sized plant should disappear from the bed.
                assert(172.5f-std::max(std::abs(p.x),std::abs(p.y))<12.4f);
                ++empty;
            }
        }
        std::printf("Field %u: %zu plants, %d ground vertices, %d roots on blank ground\n",
                    seed,roots.size(),covered,empty);
        assert(!roots.empty() && covered>0 && size_t(empty)*100<roots.size());
    }
}

void filteredTile()
{
    constexpr int size=GrassTile::Size;
    static_assert((GrassTile::N & (GrassTile::N-1))==0);
    std::vector<uint8_t> first(size*size*4),second(first.size());
    GrassTile::bake(first.data());
    GrassTile::bake(second.data());
    assert(first==second);
    double mean[4]={};
    std::vector<float> mask(size*size);
    for(int i=0;i<size*size;i++)
    {
        const auto* pixel=&first[4*i];
        for(int k=0;k<4;k++)
        {
            assert(pixel[k]<=pixel[2]); // All channels premultiplied by coverage.
            mean[k]+=pixel[k]/(255.*size*size);
        }
        mask[i]=pixel[2]/255.f;
    }
    // If these move, review the corresponding averages in the shaders.
    constexpr float target[]={.276f,.187f,.469f,.122f};
    for(int i=0;i<4;i++)assert(std::abs(mean[i]-target[i])<.014);
    float previous=1;
    for(int width=size;width>=1;width/=2)
    {
        double variance=0,sum=0;
        for(int i=0;i<width*width;i++)
        {
            const float t=mask[i];
            sum+=t;
            variance+=(t-mean[2])*(t-mean[2]);
        }
        assert(std::abs(sum/(width*width)-mean[2])<1e-6);
        const float rms=std::sqrt(variance/(width*width));
        assert(rms<previous);
        if(width==128)assert(rms>.12f);
        previous=rms;
        for(int row=0;row<width/2;row++)for(int col=0;col<width/2;col++)
        {
            const int i=(row*width+col)*2;
            mask[row*(width/2)+col]=.25f*(mask[i]+mask[i+1]+mask[i+width]+mask[i+width+1]);
        }
    }
    std::printf("Coverage conserved across 11 mips, mean %.4f\n",mean[2]);
}
}

int main()
{
    groundMask();
    plantedValleys();
    filteredTile();
}
