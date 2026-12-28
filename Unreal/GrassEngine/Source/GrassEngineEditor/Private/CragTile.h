#pragma once
#include "Minerals.h"
#include <vector>

// One periodic sample of a fractured, weathered rock face. The runoff pass
// operates on the whole tile in the editor. In game only filtered slopes,
// channel occupancy and pigment are needed, no erosion loop or height fetches.
namespace CragTile
{
using namespace GrassModel;
constexpr int Size=1024;
constexpr int Mask=Size-1;
inline int index(int i,int j) { return (i&Mask)+Size*(j&Mask); }
struct Bed
{
    float level,strength,pigment;
};
inline Bed sample(float u,float v)
{
    using Minerals::band;
    const float fault=band(2*u,v,4)-.5f;
    const float fold=band(u+v,v,9)-.5f;
    const float crack=band(2*u,v,23)-.5f;
    const float chip=band(u,v,128)-.5f;
    const float p=u+.072f*fault+.018f*fold+.006f*crack+.0024f*chip;
    const float q=v-.14f*fold+.008f*crack+.003f*chip;
    auto ridge=[](float f){return .36f-std::abs(2.f*f-1.f);};
    const float flutes=49*ridge(band(3*p,v,4))+23*ridge(band(4*p,v,8));
    const float outcrop=34*ridge(band(p+q,q,9))+13*ridge(band(2*p,q,21));
    const float chips=6*ridge(band(p,2*q,41))+3*ridge(band(p,q,156))+.85f*ridge(band(p,q,364));
    const float bed=band(p,q,12);
    const float layer=band(p,6*q,13);
    const float strength=sat(.48f*bed+.39f*layer+.13f*band(u,v,54));
    const float pigment=sat(.55f+.52f*(bed-.5f)+.42f*(layer-.5f)+.38f*crack+.25f*chip+.13f*chips);
    return {flutes+outcrop+chips+6*layer,strength,pigment};
}

inline void bake(uint8_t* bgra)
{
    std::vector<Bed> bed(Size*Size);
    std::vector<float> stream(Size*Size);
    for(int j=0;j<Size;++j) for(int i=0;i<Size;++i)
        bed[index(i,j)]=sample((i+.5f)/Size,(j+.5f)/Size);

    // Distribute flow into the three downhill cells. The horizontal edge
    // wraps and the vertical recurrence is warm before retaining a period.
    // Loss bounds the influence of any runoff from the previous period.
    std::vector<float> water(Size),next(Size);
    for(int row=-Size;row<Size;++row)
    {
        std::fill(next.begin(),next.end(),0.f);
        for(int i=0;i<Size;++i)
        {
            const int k=index(i,row);
            const float amount=.955f*water[i]+1.f;
            const float z=bed[k].level;
            auto weight=[&](int dx){
                const float fall=std::max(0.f,1.48f+z-bed[index(i+dx,row+1)].level);
                return fall*fall;
            };
            const float l=weight(-1),m=1.85f*weight(0)+.13f,r=weight(1);
            const float share=amount/(l+m+r);
            next[(i-1)&Mask]+=l*share;
            next[i]+=m*share;
            next[(i+1)&Mask]+=r*share;
            if(row>=0) stream[k]=sat(.092f*std::sqrt(amount)-.087f)*(1.28f-.78f*bed[k].strength);
        }
        next.swap(water);
    }
    auto byte=[](float f){return uint8_t(255*sat(f)+.5f);};
    auto height=[&](int x,int y){
        const int k=index(x,y);
        return bed[k].level-3.8f*stream[k];
    };
    for(int j=0;j<Size;++j) for(int i=0;i<Size;++i)
    {
        const int k=index(i,j);
        const float dx=height(i-1,j)-height(i+1,j),dy=height(i,j-1)-height(i,j+1);
        const float hollow=(height(i-5,j)+height(i+5,j)-2*height(i,j))*.045f;
        *bgra++=byte(.17f+.67f*stream[k]+hollow);
        *bgra++=byte(.5f+.115f*dy);
        *bgra++=byte(.5f+.115f*dx);
        *bgra++=byte(bed[k].pigment);
    }
}
}
