#pragma once
#include "ValleyModel.h"
#include "Highlands.h"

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

// Each entering strip replaces the strip behind the viewer, beyond the
// fade-out distance. World coordinates own each tuft's random stream.
struct SwardWindow
{
    static constexpr int Width=5, Cells=Width*Width;
    static constexpr float Step=32.f, FadeEnd=58.f;
    // Offset the handoff for neighbouring rows and columns. A walker
    // usually pays for one tile at a time, with two metres left between
    // the largest possible fade radius and either edge of the window.
    static constexpr float Stagger=2.f;
    static_assert(FadeEnd+2<=(Step-Stagger)*(Width/2));
    static_assert(int(Step/Stagger)*Stagger==Step);
    struct Tile { int i=0,j=0,slot=-1; };
    std::array<Tile,Cells> tiles{};
    int x=0,y=0;
    bool filled=false;
    static int wrap(int i){return (i%Width+Width)%Width;}

    // One metre out of phase with the inner window. A walk costs one
    // layer change per crossing, even where the two pitches would coincide.
    template<class Visit>
    void moveTussocks(float u,float v,Visit visit)
    {
        move((u-1.f)*.5f,(v-1.f)*.5f,visit);
    }

    template<class Visit>
    void move(float u,float v,Visit visit)
    {
        const int a=int(std::floor(u/Stagger)),b=int(std::floor(v/Stagger));
        if(filled && a==x && b==y) return;
        x=a;y=b;
        constexpr int radius=Width/2;
        for(int id=0;id<Cells;++id)
        {
            const int col=id%Width,row=id/Width;
            const int lowX=int(std::floor((u+Stagger*(row-radius))/Step))-radius;
            const int lowY=int(std::floor((v+Stagger*(col-radius))/Step))-radius;
            const int i=lowX+wrap(col-lowX),j=lowY+wrap(row-lowY);
            Tile& tile=tiles[id];
            if(tile.slot<0 || i!=tile.i || j!=tile.j)
            {
                tile=Tile{i,j,id};
                visit(tile);
            }
        }
        filled=true;
    }
};

struct Clump
{
    Vec root,normal;
    float yaw,width,height,dry;
};

struct Fragment
{
    Vec root,normal,scale;
    float yaw;
};

// Reuse the ground query for scree and vegetation. The two random
// streams are independent so removing a stone never rearranges the grass.
template<class Sample,class Place,class Scatter>
void plantTile(const SwardWindow::Tile& tile,uint32_t seed,const Fell::Shape* fell,int rows,
               Sample sample,Place place,Scatter scatter,bool tussocks=false)
{
    const uint32_t key=address(tile.i,tile.j,seed+(tussocks?4201:4195));
    const float span=tussocks?2*SwardWindow::Step:SwardWindow::Step;
    const float step=span/rows;
    const float x0=span*tile.i+(tussocks?1.f:0.f),y0=span*tile.j+(tussocks?1.f:0.f);
    for(int j=0;j<rows;++j) for(int i=0;i<rows;++i)
    {
        const uint32_t id=address(i,j,key);
        auto r=[id](int lane){return random01(id,lane);};
        const float x=x0+step*(i+.06f+.88f*r(0));
        const float y=y0+step*(j+.06f+.88f*r(1));
        const float radius=std::max(std::abs(x),std::abs(y));
        if(!fell && radius<159.f) continue;
        Site s;
        if(!sample(x,y,s) || s.bank<0 || s.land<s.water) continue;
        if(s.ledge)
        {
            // Wind-pruned tufts only take root on broad, upward facing
            // stone. The vertical faces and loose scree stay bare.
            if(tussocks || s.normal.z<=.73f) continue;
            const float mat=noise(x*.29f,y*.29f,seed+461);
            const float turf=ramp(.73f,.96f,s.normal.z)*ramp(.23f,.66f,mat)*ramp(510,286,s.land);
            if(r(2)<turf)
                place(Clump{{x,y,s.land-.029f},s.normal,GrassModel::Tau*r(5),.68f+.29f*r(3),
                             (.29f+.43f*mat)*(.69f+.52f*r(4)),.56f+.41f*r(6)});
            continue;
        }
        const float track=fell?fell->plantingTrail(x,y):1000.f;
        const float beach=fell && !tussocks?ramp(10,3,s.bank):0;
        if(!tussocks && s.normal.z>.47f && r(21)<.24f+.62f*beach)
        {
            const float scree=ramp(.99f,.65f,s.normal.z);
            const float high=ramp(97,490,s.land);
            const float trail=ramp(1.97f,.9f,std::abs(track));
            const float deposit=noise(.152f*x,.173f*y,seed+2011);
            const float patch=ramp(.23f,.83f,deposit+.23f*(r(22)-.5f));
            // Talus collects on shelves below the cliff. On a near-vertical
            // face only the fixed bedrock outcrops should remain.
            const float shelf=ramp(.47f,.79f,s.normal.z);
            const float density=((.42f+.85f*patch)*beach+.48f*trail+(.083f+.73f*scree+.38f*high)*patch)*shelf;
            if(r(23)<density)
            {
                const float spike=sqr(sqr(r(24)));
                const float size=(.043f+.31f*sqr(r(25))+.42f*spike+1.08f*spike*scree*shelf)*(.66f+.72f*high);
                const float h=mix(size,.024f+.154f*sqr(r(26)),std::max(trail,beach));
                const Vec root=Vec{x,y,s.land}-s.normal*(.23f*h);
                scatter(Fragment{root,s.normal,{h,h*(.56f+.63f*r(27)),h*(.63f+.58f*r(28))},GrassModel::Tau*r(29)});
                // Shingle collects in small bars. Keep each chip on its own
                // triangle where the bank breaks away at the waterline.
                if(r(30)<beach*patch+.32f*trail)
                    for(int k=0;k<2;++k)
                    {
                        const int lane=31+4*k;
                        const float u=x+.58f*(r(lane)-.5f),v=y+.58f*(r(lane+1)-.5f);
                        if(u<x0 || v<y0 || u>x0+span || v>y0+span)continue;
                        Site chip;
                        if(!sample(u,v,chip) || chip.ledge || chip.land<chip.water || chip.bank<0 || chip.normal.z<.62f)continue;
                        const float sizeM=.023f+.066f*sqr(r(lane+2));
                        const Vec p=Vec{u,v,chip.land}-chip.normal*(.23f*sizeM);
                        scatter(Fragment{p,chip.normal,{sizeM,sizeM*.83f,sizeM*.64f},GrassModel::Tau*r(lane+3)});
                    }
            }
        }
        if(s.bank<.67f || s.land<s.water+.06f || s.normal.z<.62f) continue;
        const float hummock=noise(x*.16f,y*.16f,seed+121);
        const float fine=noise(x*.64f,y*.64f,seed+142);
        const float bar=fell && s.bank<12?4.f*noise(.039f*y,1,fell->key+173):0;
        const float gravel=ramp(1.03f,5.48f,s.bank-bar-(fell?.61f:0.f)+5.4f*(hummock-.5f)+2.71f*(fine-.5f));
        float amount=gravel*ramp(.62f,.84f,s.normal.z)*(1-.85f*s.cover)*(1-.83f*s.shade);
        if(amount<.02f || r(2)>amount*1.37f)continue;
        float dryness=.25f+.77f*(1-s.wet)+.31f*(hummock-.5f)+.27f*(fine-.5f);
        float growth=1.06f;
        if(fell)
        {
            const auto h=fell->habitatAt(x,y,s.bank,s.land,s.normal.z,track);
            amount*=(1-.88f*h.cliff)*ramp(542,321,s.land);
            const float path=ramp(.44f,1.24f,std::abs(h.path)+.37f*(fine-.5f)+.28f*(hummock-.5f));
            amount*=path;
            growth*=mix(.36f,1.f,path)*mix(1.f,.51f+.24f*h.hay,h.pasture);
            growth*=mix(.58f,.92f,ramp(13.f,63.f,s.bank))*(1.f-.14f*h.bracken);
            dryness=mix(dryness+.127f*h.bracken+.211f*ramp(18,88,s.land),.145f+.35f*h.hay,h.pasture);
            dryness*=.4f+.6f*ramp(9,45,s.bank);
        }
        else
        {
            amount*=ramp(159,173,radius)*ramp(1080,571,s.land);
            growth*=ramp(1491,590,s.land);
        }
        if(amount<.02f || r(2)>amount*1.37f)continue;
        const float width=(1.06f+.26f*r(3))*(.58f+.42f*ramp(.06f,.59f,amount));
        const float height=(.65f+.52f*hummock+.22f*fine)*(.75f+.54f*r(4))*growth*mix(.39f,1.f,gravel);
        place(Clump{{x,y,s.land-.021f},s.normal,r(5)*GrassModel::Tau,width,height,sat(dryness+.31f*(r(6)-.5f))});
    }
}

template<class Sample,class Place>
void plantTile(const SwardWindow::Tile& tile,uint32_t seed,const Fell::Shape* fell,int rows,Sample sample,Place place)
{
    plantTile(tile,seed,fell,rows,sample,place,[](const Fragment&){});
}
}
