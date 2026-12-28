#pragma once
#include "MountainModel.h"

namespace Valley::Mountain
{
// A separate tree line, well beyond the simulated individuals. Both the
// shadow on the mountain and the projected crowns follow this stand density.
inline float timber(const Course& river,float x,float y,float z,float bank,float nz)
{
    const float patch=noise(.0062f*x,.0062f*y,river.seed+1019);
    const float gap=noise(.021f*x,.021f*y,river.seed+1020);
    const float rainfall=std::clamp(river.climate.forest,.28f,1.f);
    const float height=river.region==Gorge?345.f:river.region==Alpine?293.f:375.f;
    const float vigour=rainfall+.12f+1.16f*(patch-.5f)+.54f*(gap-.5f);
    return ramp(.3f,.95f,vigour)*ramp(.47f,.78f,nz)*ramp(4.f,23.f,bank)*
           ramp(height,83.f,z-130*(patch-.5f));
}

struct Crown
{
    Vec p,normal;
    float u,v,tint,light;
};

template<class AddVertex,class AddTriangle>
void forest(const World& world,int sector,AddVertex emit,AddTriangle tri)
{
    const auto& river=world.river;
    int index=0;
    for(int layer=0;layer<69;++layer)
    {
        const float t=layer/68.f;
        const float distance=199+710*t+990*t*t;
        const float width=48+84*t;
        const int stands=std::max(3,int(GrassModel::Tau*distance/(8*.81f*width)));
        for(int k=0;k<stands;++k)
        {
            const uint32_t key=address(layer,k,river.seed+1001*sector+39);
            auto rnd=[key](int lane){return random01(key,lane);};
            const float angle=(sector+(k+rnd(0))/stands)*(GrassModel::Tau/8);
            const float r=distance+(13+34*t)*(rnd(1)-.5f);
            const float cs=std::cos(angle),sn=std::sin(angle);
            const float x=cs*r,y=sn*r;
            const auto centre=world.site(x,y);
            const float cover=timber(river,x,y,centre.land,centre.bank,centre.normal.z);
            if(cover<.04f || rnd(2)>cover*1.28f) continue;
            // A little depth between consecutive crowns. They stay upright
            // on sloping ground and keep their silhouette as the eye moves.
            const float offset=(rnd(3)-.5f)*.74f;
            const float dx=width*(-sn+cs*offset),dy=width*(cs+sn*offset);
            const int species=int(8*rnd(4));
            const float size=(9.f+9.5f*rnd(5))*(1.f-.33f*t);
            const float tint=rnd(6);
            const float start=rnd(7);
            const float span=width/(size*8.45f);
            const int steps=6;
            bool previous=false;
            for(int i=0;i<=steps;++i)
            {
                const float f=float(i)/steps;
                const float px=x+(f-.5f)*dx,py=y+(f-.5f)*dy;
                const auto s=world.site(px,py);
                const float weight=ramp(5,17,s.bank)*ramp(.53f,.76f,s.normal.z)*ramp(177,225,length(px,py));
                const float top=size*weight*(.84f+.28f*rnd(11+i));
                const int a=index;
                const Vec normal=(s.normal+Vec{-.51f*cs,-.51f*sn,.17f}).unit();
                emit(Crown{{px,py,s.land+top},normal,start+span*f,(species+.025f)*.125f,tint,1});
                emit(Crown{{px,py,s.land-3.75f},normal,start+span*f,(species+.97f)*.125f,tint,0});
                if(i>0 && (previous || weight>.05f))
                {
                    tri(a-2,a,a-1);
                    tri(a-1,a,a+1);
                }
                previous=weight>.05f;
                index+=2;
            }
        }
    }
}
}
