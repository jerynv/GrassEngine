#include "FloraModel.h"
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace
{
using Flora::AtlasSize;
using Flora::Species;
using Flora::Vertex;
using GrassModel::Vec;
using GrassModel::cross;
using GrassModel::Up;
using GrassModel::hash;

constexpr float Size[]={1100,1300,1800,900,170,110,1600,1200,1700,800,150,230};
constexpr const char* Name[]={"Oak","Birch","Fir","Willow","Hazel","Juniper",
                              "Pine","Maple","Larch","Rowan","Dogwood","Elder"};
constexpr bool shrub(Species s)
{
    return s==Species::Hazel || s==Species::Juniper || s==Species::Dogwood || s==Species::Elder;
}
static_assert(Flora::SpeciesCount==12 && int(Species::Elder)==11);
constexpr float Alpha=.42f*255.f;
using Texture=std::vector<uint8_t>;

Texture makeTexture()
{
    Texture atlas(4*AtlasSize*AtlasSize),repeat(atlas.size(),213);
    Flora::makeAtlas(atlas.data());
    Flora::makeAtlas(repeat.data());
    assert(atlas==repeat);
    constexpr int tile=AtlasSize/8;
    for (int i=0;i<64;++i)
    {
        int pixels=0,wood=0,mip=0,accent=0;
        float brightness=0,pigment=0;
        const int x0=(i%8)*tile,y0=(i/8)*tile;
        for (int y=0;y<tile;y+=8)
        for (int x=0;x<tile;x+=8)
        {
            int alpha=0;
            for (int h=y;h<y+8;++h)
            for (int w=x;w<x+8;++w)
            {
                const uint8_t* p=&atlas[4*((y0+h)*AtlasSize+x0+w)];
                alpha+=p[3];
                if (h<4 || w<4 || h>=tile-4 || w>=tile-4) assert(p[3]==0);
                if (p[3]<Alpha) continue;
                ++pixels;
                wood+=p[1]>192;
                accent+=p[2]>=238;
                if (p[2]==255) assert(std::abs(p[1]-127.5f)<=.5f && p[0]>=152);
                brightness+=p[0]/255.f;
                pigment+=p[2]/255.f;
            }
            if (alpha>=64*Alpha) mip+=64;
        }
        // The masked rachis must actually meet the first vertex on the twig.
        assert(atlas[4*((y0+tile-5)*AtlasSize+x0+tile/2)+3]>=Alpha);
        assert(wood>200 && wood<pixels/3);
        const int style=i/Flora::SpeciesCount;
        const bool decorated=i%Flora::SpeciesCount>=9 && (style==2 || style==4);
        if (decorated) assert(accent>.05f*pixels && accent<.25f*pixels);
        else assert(!accent);
        assert(pixels>.26f*tile*tile && pixels<.63f*tile*tile);
        assert(mip>.84f*pixels && mip<1.24f*pixels);
        assert(brightness/pixels>.57f && brightness/pixels<.73f);
        assert(pigment/pixels>.34f && pigment/pixels<.68f);
    }
    return atlas;
}

struct Face { int a,b,c; bool leaf; };

struct Mesh
{
    std::vector<Vertex> vertices;
    std::vector<Face> triangles;
    float top=0;
    uint32_t signature=0;

    Mesh(Species family,uint32_t seed,int lod,bool dead,Flora::Form form=Flora::Form::Full)
    {
        auto append=[&](const Vertex& v)
        {
            assert(std::isfinite(v.p.dot(v.p)) && std::isfinite(v.u) && std::isfinite(v.v));
            assert(std::abs(v.normal.dot(v.normal)-1)<1.e-4f);
            assert(std::abs(v.tangent.dot(v.tangent)-1)<1.e-4f);
            assert(std::abs(v.normal.dot(v.tangent))<1.e-4f);
            for (float x:{v.tint,v.ambient,v.sway,v.drop}) assert(x>=0 && x<=1);
            if (dead) assert(v.sway==0 && v.drop==0);
            top=std::max(top,v.p.z);
            for (float x:{v.p.x,v.p.y,v.p.z,v.normal.x,v.normal.y,v.normal.z,
                          v.tangent.x,v.tangent.y,v.tangent.z,v.u,v.v,v.tint,v.ambient,v.sway,v.drop})
            {
                uint32_t bits;
                std::memcpy(&bits,&x,sizeof(bits));
                signature=hash(signature^bits);
            }
            vertices.push_back(v);
            return int(vertices.size()-1);
        };
        int crown=0,shed=0,accent=0;
        auto face=[&](int a,int b,int c,bool leaf)
        {
            const Vertex &v=vertices.at(a),&w=vertices.at(b),&u=vertices.at(c);
            const Vec normal=cross(u.p-v.p,w.p-v.p);
            assert(normal.dot(normal)>1.e-6f);
            assert(normal.dot(v.normal+w.normal+u.normal)>0);
            assert(v.drop==w.drop && v.drop==u.drop);
            if (leaf)
            {
                ++crown;
                shed+=v.drop<.5f;
                const int tile=int(v.u*8)+8*int(v.v*8);
                assert(tile%Flora::SpeciesCount==int(family));
                const int style=tile/Flora::SpeciesCount;
                if (family>=Species::Rowan && (style==2 || style==4)) ++accent;
                for (const auto* p:{&v,&w,&u})
                {
                    assert(p->u>0 && p->v>0 && p->u<1 && p->v<1);
                    assert(int(p->u*8)+8*int(p->v*8)==tile);
                }
            }
            else assert(v.drop==0);
            signature=hash(signature^hash(uint32_t(a))^uint32_t(31*b+73*c+leaf));
            triangles.push_back({a,b,c,leaf});
        };
        if (dead) Flora::buildDead(family,seed,lod,append,face,form);
        else Flora::build(family,seed,lod,append,face,form);
        assert(!vertices.empty() && !triangles.empty());
        if (dead) assert(!crown);
        else
        {
            assert(crown>0 && int(triangles.size())>crown);
            assert(shed>.20f*crown && shed<.80f*crown);
            if (family>=Species::Rowan) assert(accent>.11f*crown && accent<.80f*crown);
            const bool bush=shrub(family);
            constexpr int treeBudget[]={16000,4000,700},bushBudget[]={4500,1500,320};
            assert(int(triangles.size())<=(bush?bushBudget:treeBudget)[lod]);
            assert(top>.77f*Size[int(family)] && top<1.39f*Size[int(family)]);
        }
    }
};

// Orthographic cutout coverage measures actual crown persistence, including
// occlusion and atlas holes. Triangle area alone misses changes in silhouette.
int coverage(const Mesh& mesh,const Texture& atlas,int species,Vec view)
{
    constexpr int n=144;
    std::array<bool,n*n> covered{};
    const Vec right=cross(std::abs(view.z)<.99f ? Up : Vec{1,0,0},view).unit();
    const Vec above=cross(view,right).unit();
    const float extent=Size[species]*(species==5?3.5f:species==10?2.85f:species>=3?2.1f:1.62f);
    std::vector<Vec> points;
    for (const auto& v:mesh.vertices)
    {
        const Vec d=(v.p-Up*(.5f*Size[species]))*(n/extent);
        points.push_back({d.dot(right)+n*.5f,d.dot(above)+n*.5f,0});
    }
    for (auto f:mesh.triangles)
    {
        if (!f.leaf) continue;
        const Vec a=points[f.a],b=points[f.b],c=points[f.c];
        const float area=cross(b-a,c-a).z;
        if (std::abs(area)<1.e-7f) continue;
        const int x0=std::max(0,int(std::min({a.x,b.x,c.x})));
        const int x1=std::min(n-1,int(std::max({a.x,b.x,c.x})));
        const int y0=std::max(0,int(std::min({a.y,b.y,c.y})));
        const int y1=std::min(n-1,int(std::max({a.y,b.y,c.y})));
        for (int y=y0;y<=y1;++y)
        for (int x=x0;x<=x1;++x)
        {
            if (covered[y*n+x]) continue;
            const Vec d=Vec{x+.5f,y+.5f,0}-a;
            const float v=cross(d,c-a).z/area,w=cross(b-a,d).z/area,u=1-v-w;
            if (u<0 || v<0 || w<0) continue;
            const auto &A=mesh.vertices[f.a],&B=mesh.vertices[f.b],&C=mesh.vertices[f.c];
            const int i=int(AtlasSize*(u*A.u+v*B.u+w*C.u));
            const int j=int(AtlasSize*(u*A.v+v*B.v+w*C.v));
            covered[y*n+x]=atlas.at(4*(j*AtlasSize+i)+3)>=Alpha;
        }
    }
    return int(std::count(covered.begin(),covered.end(),true));
}
}

int main()
{
    const auto atlas=makeTexture();
    const Vec views[]={{0,-1,0},Vec{.48f,.65f,.59f}.unit(),Up};
    for (int s=0;s<Flora::SpeciesCount;++s)
    {
        const Species family=Species(s);
        if(!shrub(family))
        {
            for(uint32_t variant:{1u,2u})
            {
                const auto form=Flora::Form(variant);
                const auto key=hash(7717u+3u*uint32_t(s)+variant);
                size_t last=16001;
                for(int lod=0;lod<3;++lod)
                {
                    const Mesh special(family,key,lod,false,form),ordinary(family,key,lod,false);
                    assert(special.signature!=ordinary.signature && special.triangles.size()<last);
                    if(variant==1) assert(special.triangles.size()<ordinary.triangles.size());
                    last=special.triangles.size();
                }
            }
        }
        int counts[3]={},area[3][3]={};
        float height=0;
        uint32_t previous[3]={};
        for (uint32_t seed:{0u,1u,17u,42u,1337u,0x7fffffffu,0x80000000u,0xffffffffu})
        {
            size_t last=16001;
            for (int lod=0;lod<3;++lod)
            {
                const Mesh mesh(family,seed,lod,false),dead(family,seed,lod,true);
                assert(mesh.triangles.size()<last && dead.top<mesh.top);
                assert(mesh.signature!=previous[lod] && mesh.signature!=dead.signature);
                if (!shrub(family))
                {
                    const Vec rootOffset=mesh.vertices.front().p-dead.vertices.front().p;
                    assert(rootOffset.dot(rootOffset)<1.e-6f);
                }
                if (!seed)
                {
                    assert(mesh.signature==Mesh(family,seed,lod,false).signature);
                    assert(dead.signature==Mesh(family,seed,lod,true).signature);
                }
                previous[lod]=mesh.signature;
                last=mesh.triangles.size();
                counts[lod]=std::max(counts[lod],int(last));
                for (int v=0;v<3;++v) area[lod][v]+=coverage(mesh,atlas,s,views[v]);
                if (!lod) height+=mesh.top/8.f;
            }
        }
        std::printf("%-8s %.2fm  maximum triangles %5d / %4d / %3d  masked area vs L0",
                    Name[s],height*.01f,counts[0],counts[1],counts[2]);
        assert(height>.89f*Size[s] && height<1.12f*Size[s]);
        for (int lod=1;lod<3;++lod)
        {
            std::printf("   L%d",lod);
            for (int i=0;i<3;++i)
            {
                const float relative=float(area[lod][i])/area[0][i];
                std::printf(" %.2f",relative);
                std::fflush(stdout);
                assert(relative>.80f && relative<1.20f);
            }
        }
        std::puts("");
    }
    std::puts("PASS atlas, berry and floret masks, normals, winding, cut ends, seed replay, shedding, side/oblique/top coverage");
}
