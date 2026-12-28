#pragma once
#include "ValleyCover.h"

// Each loose stone belongs to a single cell but its shadow may extend
// into the next one. Repaint those edges on both arrival and departure.
namespace Valley
{
struct StoneContacts
{
    using Grid=SwardWindow;
    static constexpr int Side=256,Width=Grid::Width*Side;
    static constexpr float Metres=Grid::Width*Grid::Step,Scale=Side/Grid::Step;
    // The material fades out by sqrt(.70) of the draw range. Its guard
    // against wrapping starts at sqrt(.12) of the texture period.
    static constexpr float Recenter=5.f;
    static_assert((.84f*Grid::FadeEnd+Recenter)*(.84f*Grid::FadeEnd+Recenter)<.12f*Metres*Metres);

    struct Rect
    {
        int x0=Side,y0=Side,x1=0,y1=0; // right and bottom are exclusive
        bool empty() const { return x1<=x0 || y1<=y0; }
        int width() const { return x1-x0; }
        int height() const { return y1-y0; }
        void include(Rect r)
        {
            if(r.empty()) return;
            x0=std::min(x0,r.x0); y0=std::min(y0,r.y0);
            x1=std::max(x1,r.x1); y1=std::max(y1,r.y1);
        }
    };
    static constexpr Rect full(){return {0,0,Side,Side};}
    using Regions=std::array<Rect,Grid::Cells>;
    struct Mark
    {
        float x,y,radius,strength;
        Rect extent(int i,int j) const
        {
            const float u=Scale*(x-i*Grid::Step)-.5f,v=Scale*(y-j*Grid::Step)-.5f;
            const float r=Scale*radius;
            return {std::max(0,int(u-r)),std::max(0,int(v-r)),
                    std::min(Side,int(u+r)+1),std::min(Side,int(v+r)+1)};
        }
    };
    struct Patch
    {
        Grid::Tile owner;
        Regions bounds{};
        std::vector<Mark> marks;
    };
    std::array<Patch,Grid::Cells> patches;

    // Staggered rows can leave a long stretch without a tile change.
    // Keep the wrap guard outside the fade even on that stretch.
    float centerX=0,centerY=0;
    bool positioned=false;
    bool follow(float x,float y)
    {
        if(positioned && sqr(x-centerX)+sqr(y-centerY)<=sqr(Recenter)) return false;
        centerX=x; centerY=y;
        positioned=true;
        return true;
    }

    void invalidate(int slot,const Grid& grid,Regions& dirty) const
    {
        const auto& p=patches[slot];
        // A wrapped neighbour can be five cells away in the world. A mark
        // cannot reach beyond the eight cells surrounding its source.
        for(const auto& t:grid.tiles)
            if(t.slot>=0 && std::abs(t.i-p.owner.i)<=1 && std::abs(t.j-p.owner.j)<=1)
                dirty[t.slot].include(p.bounds[t.slot]);
    }

    void clear(Grid::Tile tile)
    {
        auto& p=patches[tile.slot];
        p.owner=tile;
        p.bounds={};
        p.bounds[tile.slot]=full();
        p.marks.clear();
    }

    void add(int slot,const Fragment& stone)
    {
        const float size=std::max(stone.scale.x,stone.scale.y);
        if(size<.052f) return;
        const float x=stone.root.x,y=stone.root.y;
        const float r=std::min(5.f,.09f+1.33f*size);
        auto& p=patches[slot];
        const Mark m{x,y,r,ramp(.052f,.25f,size)};
        p.marks.push_back(m);
        auto cell=[](float a){return int(std::floor(a/Grid::Step));};
        for(int j=cell(y-r);j<=cell(y+r);++j)
            for(int i=cell(x-r);i<=cell(x+r);++i)
            {
                const int neighbor=Grid::wrap(j)*Grid::Width+Grid::wrap(i);
                if(neighbor!=slot) p.bounds[neighbor].include(m.extent(i,j));
            }
    }

    // Recompose from all sources, including overlapping shadows that stayed
    // in place. Only the changed rectangle needs a buffer on the render thread.
    void paint(Grid::Tile tile,Rect rect,uint8_t* pixels) const
    {
        const int stride=rect.width();
        std::fill_n(pixels,stride*rect.height(),uint8_t(0));
        for(const Patch& p:patches)
        {
            const Rect& box=p.bounds[tile.slot];
            if(box.x1<=rect.x0 || box.x0>=rect.x1 || box.y1<=rect.y0 || box.y0>=rect.y1) continue;
            for(const auto& m:p.marks)
            {
                const float x=Scale*(m.x-tile.i*Grid::Step)-.5f,y=Scale*(m.y-tile.j*Grid::Step)-.5f;
                const float r=m.radius*Scale;
                if(x+r<rect.x0 || y+r<rect.y0 || x-r>=rect.x1 || y-r>=rect.y1) continue;
                const int x0=std::max(rect.x0,int(x-r)),x1=std::min(rect.x1,int(x+r)+1);
                const int y0=std::max(rect.y0,int(y-r)),y1=std::min(rect.y1,int(y+r)+1);
                const float inv=1.f/(r*r);
                for(int j=y0;j<y1;++j) for(int i=x0;i<x1;++i)
                {
                    const float weight=1.f-(sqr(i-x)+sqr(j-y))*inv;
                    uint8_t& dst=pixels[(j-rect.y0)*stride+i-rect.x0];
                    dst=std::max(dst,uint8_t(255.f*m.strength*smooth(weight)+.5f));
                }
            }
        }
    }
};
}
