#pragma once
#include "ValleyModel.h"

// A transient raster of the accepted instances. No new draws or unique terrain
// textures: the resulting one-byte coverage rides in each ground vertex's alpha.
namespace Valley
{
struct MeadowCover
{
    const World& grid;
    std::vector<float> mass;
    explicit MeadowCover(const World& source):grid(source),mass(source.terrain.size(),0.f) {}

    void add(float x,float y,float spread,float height)
    {
        const auto& a=grid.axis;
        if(x<a.front()||x>a.back()||y<a.front()||y>a.back())return;
        const int i=grid.index(x),j=grid.index(y),n=grid.n,k=j*n+i;
        const float u=GrassModel::sat((x-a[i])/(a[i+1]-a[i]));
        const float v=GrassModel::sat((y-a[j])/(a[j+1]-a[j]));
        // A tall tuft has more visible area at grazing incidence. Broad
        // clumps also cover more ground viewed from above.
        const float w=spread*(.58f*height+.42f*spread)*ramp(.035f,.40f,height);
        mass[k]     +=w*(1-u)*(1-v);
        mass[k+1]   +=w*u*(1-v);
        mass[k+n]   +=w*(1-u)*v;
        mass[k+n+1] +=w*u*v;
    }

    uint8_t sample(int x,int y) const
    {
        const int n=grid.n,k=y*n+x;
        if(mass[k]<=0 || x<=0 || y<=0 || x>=n-1 || y>=n-1)return 0;
        const auto& site=grid.terrain[k];
        if(site.land<=site.water||site.bank<=0||site.normal.z<.68f)return 0;
        const auto& a=grid.axis;
        // Divide by the support area of this vertex on the nonuniform grid.
        // Otherwise the finer river basin would acquire a rectangular edge.
        const float area=.25f*(a[x+1]-a[x-1])*(a[y+1]-a[y-1]);
        return uint8_t(255.f*(mass[k]/(mass[k]+1.69f*area))+.5f);
    }
};
}
