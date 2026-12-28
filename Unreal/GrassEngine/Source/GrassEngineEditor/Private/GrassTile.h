#pragma once
#include "GrassModel.h"
#include <array>
#include <vector>

// Bake a repeated, oblique view of the actual blades during asset authoring.
// R is area coverage, G is shaded leaf value, B is exposed straw under snow,
// A is height. Filtering premultiplied channels keeps thin leaves at lower mips.
namespace GrassTile
{
using namespace GrassModel;
constexpr int Size=1024, Samples=2, N=Size*Samples;
constexpr float Metres=16.f;

struct Pixel
{
    uint8_t straw=0,value=0,mask=0,top=0;
};
inline uint8_t byte(float f) { return uint8_t(255.f*sat(f)+.5f); }

inline void bake(uint8_t* bgra)
{
    std::vector<Pixel> hi(N*N);
    struct Point { float x,y,h,t; };
    auto draw=[&](Point a,Point b,Point c,const Leaf& leaf)
    {
        const float bx=b.x-a.x,by=b.y-a.y,cx=c.x-a.x,cy=c.y-a.y;
        const float det=bx*cy-by*cx;
        if(std::abs(det)<.00001f)return;
        const float inv=1.f/det;
        const int x0=int(std::ceil(std::min({a.x,b.x,c.x}))),x1=int(std::floor(std::max({a.x,b.x,c.x})));
        const int y0=int(std::ceil(std::min({a.y,b.y,c.y}))),y1=int(std::floor(std::max({a.y,b.y,c.y})));
        for(int y=y0;y<=y1;++y) for(int x=x0;x<=x1;++x)
        {
            const float u=((x-a.x)*cy-(y-a.y)*cx)*inv,v=((y-a.y)*bx-(x-a.x)*by)*inv;
            if(u<0 || v<0 || u+v>1.f)continue;
            auto& p=hi[(y&(N-1))*N+(x&(N-1))];
            const uint8_t top=byte((a.h+u*(b.h-a.h)+v*(c.h-a.h)+2.f)/66.f);
            if(p.mask && top<=p.top)continue;
            const float t=a.t+u*(b.t-a.t)+v*(c.t-a.t);
            const float snow=smooth((.79f*t+.33f*leaf.phase-.30f)/.60f);
            const float value=(.31f+.67f*leaf.tint)*(.20f+.80f*smooth(t/.88f))*(.87f+.23f*leaf.phase);
            p={byte(.92f-.66f*snow-.12f*leaf.tint),byte(value),255,top};
        }
    };

    constexpr float Half=Metres*50.f;
    // Distribute four subsets independently so a low mip averages blades
    // rather than whole clumps. The terrain mask already provides clumping.
    scatter(4*1469,Half,Half,91217u,[&](int index,const Patch& patch)
    {
        const float cosA=std::cos(patch.yaw),sinA=std::sin(patch.yaw);
        const float thick=.75f+.71f*random01(hash(index+628u),3);
        // Vary the projection around the normal, otherwise parallel tufts
        // become repeated stripes at shallow viewing angles.
        const float heading=Tau*random01(hash(index+81u),2);
        const float leanX=.71f*std::cos(heading),leanY=.71f*std::sin(heading);
        const auto project=[&](Vertex v) {
            constexpr float ratio=N/(2.f*Half);
            const float z=v.p.z*patch.height;
            return Point{(patch.x+cosA*v.p.x-sinA*v.p.y+leanX*z+Half)*ratio,
                         (patch.y+sinA*v.p.x+cosA*v.p.y+leanY*z+Half)*ratio,z,v.t};
        };
        // Decorrelate the subset and species from the scatterer's row stride.
        const auto key=hash(0x835701b3u^uint32_t(index));
        const int first=key&3u;
        for(int i=first;i<32;i+=4)
        {
            const Leaf blade=makeLeaf(i,random01(key,11)<.2f?1:0);
            Point left{},right{};
            for(int s=0;s<=3;s++)
            {
                const float t=s/3.f;
                const Point a=project(leafVertex(blade,t,-1,2.24f*thick));
                const Point b=project(leafVertex(blade,t,1,2.24f*thick));
                if(s) { draw(left,right,b,blade); draw(left,b,a,blade); }
                left=a;right=b;
            }
        }
    });
    for(int y=0;y<Size;y++)for(int x=0;x<Size;x++)
    {
        int sum[4]={};
        for(int j=0;j<Samples;j++)for(int i=0;i<Samples;i++)
        {
            const auto p=hi[(y*Samples+j)*N+x*Samples+i];
            sum[0]+=p.straw;sum[1]+=p.value;sum[2]+=p.mask;sum[3]+=p.top;
        }
        for(int s:sum)*bgra++=uint8_t((s+Samples*Samples/2)/(Samples*Samples));
    }
}
}
