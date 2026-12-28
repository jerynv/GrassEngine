#pragma once
// Port of Cloud Lab's engine/noise.mjs (ca81df1), Copyright (c) 2026 Lovis Odin.
// MIT license in CloudLab-LICENSE.txt. Only used while authoring the volume.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace CloudCells
{
constexpr int Size=96;

class Lattice
{
    int n,channels;
    std::vector<float> data;

    // Only the two neighbours of a point in [0,n) can be outside the tile.
    int wrap(int x) const { return x<0?x+n:x==n?0:x; }
    int index(int x,int y,int z) const
    {
        return channels*(wrap(x)+n*(wrap(y)+n*wrap(z)));
    }

    static double smooth(double x) { return x*x*(3-2*x); }
    static double mix(double a,double b,double t) { return a+t*(b-a); }

public:
    Lattice(int side,int count,uint32_t& state) : n(side),channels(count),data(n*n*n*channels)
    {
        for(float& sample:data)
        {
            state=1664525u*state+1013904223u;
            sample=float(double(state)/4294967296.);
        }
    }

    double value(double x,double y,double z) const
    {
        x*=n; y*=n; z*=n;
        const int i=int(x),j=int(y),k=int(z);
        const double u=smooth(x-i),v=smooth(y-j),w=smooth(z-k);
        const auto row=[&](int b,int c)
        {
            return mix(data[index(i,b,c)],data[index(i+1,b,c)],u);
        };
        return mix(mix(row(j,k),row(j+1,k),v),mix(row(j,k+1),row(j+1,k+1),v),w);
    }

    double cells(double x,double y,double z) const
    {
        x*=n; y*=n; z*=n;
        const int i=int(x),j=int(y),k=int(z);
        double nearest=1;
        for(int c=k-1;c<=k+1;++c)
            for(int b=j-1;b<=j+1;++b)
                for(int a=i-1;a<=i+1;++a)
                {
                    const int q=index(a,b,c);
                    const double dx=a-x+data[q],dy=b-y+data[q+1],dz=c-z+data[q+2];
                    nearest=std::min(nearest,dx*dx+dy*dy+dz*dz);
                }
        return 1-std::sqrt(nearest);
    }
};

class Tile
{
    // The original fills the seven grids in order from a single random stream.
    uint32_t state=773134;
    const Lattice bands[4]={{4,1,state},{8,1,state},{16,1,state},{32,1,state}};
    const Lattice worley[3]={{5,3,state},{11,3,state},{23,3,state}};

    static uint8_t pack(double x)
    {
        return uint8_t(std::nearbyint(std::clamp(x,0.,1.)*255.));
    }

public:
    void bakeSlice(uint8_t* out,int z) const
    {
        const double w=(z+.5)/Size;
        for(int y=0;y<Size;++y)
        {
            const double v=(y+.5)/Size;
            for(int x=0;x<Size;++x)
            {
                const double u=(x+.5)/Size;
                *out++=pack(.58*bands[0].value(u,v,w)+.25*bands[1].value(u,v,w)+
                            .12*bands[2].value(u,v,w)+.05*bands[3].value(u,v,w));
                for(const auto& layer:worley) *out++=pack(layer.cells(u,v,w));
            }
        }
    }
};
}
