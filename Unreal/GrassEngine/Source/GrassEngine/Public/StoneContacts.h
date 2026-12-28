#pragma once
#include "ValleyCover.h"

// A small, wrapping contact shadow for loose stones. Repaint a cell and
// any neighbours crossed by its old or new footprints when it is reused.
namespace Valley
{
struct StoneContacts
{
    using Grid=SwardWindow;
    static constexpr int Side=256,Width=Grid::Width*Side;
    static constexpr float Metres=Grid::Width*Grid::Step;
    static_assert(Grid::Cells<=32);
    using Pixels=std::array<uint8_t,Side*Side>;
    struct Mark { float x,y,radius,strength; };
    struct Patch
    {
        uint32_t touches=0;
        std::vector<Mark> marks;
    };
    std::array<Patch,Grid::Cells> patches;

    uint32_t clear(int slot)
    {
        auto& p=patches[slot];
        const uint32_t old=p.touches;
        p.touches=1u<<slot;
        p.marks.clear();
        return old;
    }

    void add(int slot,const Fragment& stone)
    {
        const float size=std::max(stone.scale.x,stone.scale.y);
        if(size<.052f) return;
        const float x=stone.root.x,y=stone.root.y;
        const float r=std::min(5.f,.09f+1.33f*size);
        auto& p=patches[slot];
        p.marks.push_back({x,y,r,ramp(.052f,.25f,size)});
        auto cell=[](float a){return int(std::floor(a/Grid::Step));};
        for(int j=cell(y-r);j<=cell(y+r);++j)
            for(int i=cell(x-r);i<=cell(x+r);++i)
                p.touches|=1u<<(Grid::wrap(j)*Grid::Width+Grid::wrap(i));
    }

    void paint(Grid::Tile tile,Pixels& pixels) const
    {
        pixels.fill(0);
        constexpr float scale=Side/Grid::Step;
        for(const Patch& p:patches)
        {
            if(!(p.touches&(1u<<tile.slot))) continue;
            for(const auto& m:p.marks)
            {
                const float x=scale*(m.x-tile.i*Grid::Step)-.5f,y=scale*(m.y-tile.j*Grid::Step)-.5f;
                const float r=m.radius*scale;
                if(x+r<0 || y+r<0 || x-r>=Side || y-r>=Side) continue;
                const int x0=std::max(0,int(x-r)),x1=std::min(Side-1,int(x+r));
                const int y0=std::max(0,int(y-r)),y1=std::min(Side-1,int(y+r));
                const float inv=1.f/(r*r);
                for(int j=y0;j<=y1;++j) for(int i=x0;i<=x1;++i)
                {
                    const float weight=1.f-(sqr(i-x)+sqr(j-y))*inv;
                    uint8_t& dst=pixels[j*Side+i];
                    dst=std::max(dst,uint8_t(255.f*m.strength*smooth(weight)+.5f));
                }
            }
        }
    }
};
}
