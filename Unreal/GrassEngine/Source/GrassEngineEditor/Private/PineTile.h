#pragma once
#include "GrassModel.h"
#include <array>

// Eight different conifer stands. A strip spans several crowns, so a few
// triangles suffice at the tree line. R transmittance, G snow exposure,
// B sunward side, A silhouette. Horizontal tiling lets the renderer start
// each strip at a different point in the stand.
namespace PineTile
{
using namespace GrassModel;
constexpr int Size=1024,Rows=8,H=Size/Rows;
inline void bake(uint8_t* bgra)
{
    auto byte=[](float f){return uint8_t(sat(f)*255.f+.5f);};
    for(int stand=0;stand<Rows;++stand)
    {
        uint8_t* out=bgra+stand*Size*H*4;
        std::fill(out,out+Size*H*4,uint8_t(0));
        const int count=stand%2==0?67:48;
        for(int k=0;k<count;++k)
        {
            const uint32_t id=hash(9271u*stand+k+3840);
            auto r=[&](int lane){return random01(id,lane);};
            const float x=r(0)*Size;
            const float tall=(.29f+.63f*r(1))*(1-.34f*k/count)*H;
            const float lean=13*(r(5)-.5f);
            const float wide=tall*(.106f+.19f*r(2));
            const float limbs=13+11*r(3);
            for(int j=0;j<tall;++j)
            {
                const float down=j/tall;
                const float crown=.048f+down*(1.45f-.53f*down);
                const int y=H-4-int(tall)+j;
                for(int side:{-1,1})
                {
                    const float branch=down*limbs+.51f*side+.24f*noise(x,down*10,id);
                    const float tier=branch-std::floor(branch);
                    const float reach=wide*crown*(.52f+.48f*tier)*(.72f+.56f*r(19+int(branch)+side));
                    const float centre=x+lean*(1-down);
                    for(int n=0;n<=reach;++n)
                    {
                        const int i=(int(centre)+side*n+Size)%Size;
                        const float twig=random01(hash(id+uint32_t(i)),j);
                        if(n>reach*.62f && twig<.15f) continue;
                        const int row=std::min(H-4,y+int(.25f*n+1.5f*twig));
                        const int m=4*(row*Size+i);
                        const float lum=(1-.61f*down)*(.5f+.47f*r(4))*(.55f+.45f*tier+.24f*twig);
                        out[m]=byte(.5f+.47f*side*n/(reach+1));
                        out[m+1]=byte((1-.45f*down)*(.16f+.68f*tier+.29f*twig));
                        out[m+2]=byte(lum);
                        out[m+3]=255;
                    }
                }
            }
        }
    }
}
}
