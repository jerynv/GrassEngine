#pragma once
#include "GrassModel.h"

// Four decorrelated periodic fields, baked once. R pebble relief, G mineral
// tint, B fractal moisture/fissures and A fine sand. Coordinates wrap on both axes.
namespace Minerals
{
using namespace GrassModel;
constexpr int Size=1024;
inline uint32_t tile(int x,int y,int n)
{
    return hash(uint32_t((x+n)%n+(y+n)%n*n)+2576419u*n);
}
inline float band(float u,float v,int n)
{
    const float x=u*n,y=v*n;
    const int i=int(std::floor(x)),j=int(std::floor(y));
    const float a=smooth(x-i),b=smooth(y-j);
    return mix(mix(random01(tile(i,j,n),6),random01(tile(i+1,j,n),6),a),
               mix(random01(tile(i,j+1,n),6),random01(tile(i+1,j+1,n),6),a),b);
}
inline void bakeRow(uint8_t* bgra,int row)
{
    const float v=(row+.5f)/Size;
    const auto byte=[](float c){return uint8_t(sat(c)*255.f+.5f);};
    for(int col=0;col<Size;++col)
    {
        const float u=(col+.5f)/Size;
        const float fine=band(u,v,192);
        const float grit=.51f*fine+.26f*band(u,v,410)+.23f*random01(tile(col,row,Size),13);
        const float grain=.45f*band(u,v,6)+.27f*band(u,v,12)+.141f*band(u,v,24)
                          +.08f*band(u,v,48)+.04f*band(u,v,96)+.019f*fine;
        const int n=41;
        const float x=u*n+.21f*band(u,v,33)+.065f*grit,y=v*n+.19f*band(u,v,37)+.065f*fine;
        float nearest=16,second=16;
        uint32_t id=0;
        const int ii=int(std::floor(x)),jj=int(std::floor(y));
        for(int j=jj-1;j<=jj+1;++j) for(int i=ii-1;i<=ii+1;++i)
        {
            const uint32_t key=tile(i,j,n);
            const float dx=x-i-.05f-.9f*random01(key,0),dy=y-j-.05f-.9f*random01(key,1);
            const float d=dx*dx+dy*dy;
            if(d<nearest) { second=nearest; nearest=d; id=key; }
            else if(d<second) second=d;
        }
        const float edge=std::sqrt(second)-std::sqrt(nearest);
        const float dome=smooth(edge*4.3f)*(.58f+.28f*random01(id,2))*(1.f-.71f*nearest);
        *bgra++=byte(.5f+1.74f*(grain-.5f));
        *bgra++=byte(random01(id,3));
        *bgra++=byte(.09f+dome+.19f*(grit-.5f));
        *bgra++=byte(.5f+1.61f*(grit-.5f));
    }
}
}
