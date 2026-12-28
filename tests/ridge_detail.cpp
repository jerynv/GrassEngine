#include "RangeRefinement.h"
#include "RangeView.h"
#include "FellHabitat.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <map>
#include <tuple>

using namespace Valley;
using namespace Valley::Mountain;

struct Node
{
    double x,y;
    float z;
    Vec n;
};
struct Mesh
{
    std::vector<Node> nodes;
    std::vector<int> faces;
};
using PointKey=std::tuple<double,double,float>;
using Edge=std::pair<PointKey,PointKey>;

// Reconstruct the exact mesh in centimetres. Sample every new face and
// check the welds independently, including on the boundary between sectors.
static void exercise(uint32_t seed,bool forceBorder)
{
    World w;
    w.prepare(seed,forceBorder);
    for(int j=0;j<w.n;++j) w.sampleRow(j);
    for(int j=0;j<w.n;++j) w.normalRow(j);
    Range r(w);
    r.traverse=true;
    for(int k=0;k<Columns;++k) r.sample(w,k);
    std::vector<Column> filtered(Columns);
    for(int i=0;i<Columns;++i) r.filter(i,filtered[i]);
    r.profiles.swap(filtered);
    Crests plan(r,seed,1.f);
    if(forceBorder)
        plan.peak[plan.highest]=direction(0)*r.radius[Depth/2];
    Surface ground(r);
    Mesh meshes[Sectors];
    int added=0,divided=0;
    double elapsed=0;
    for(int k=0;k<Sectors;++k)
    {
        std::vector<int> ids;
        auto& tile=ground.sectors[k];
        auto& mesh=meshes[k];
        auto& nodes=mesh.nodes;
        r.mesh(w,k,false,[&](Sample s){
            nodes.push_back({s.p.x*100.f,s.p.y*100.f,s.p.z*100.f,s.normal});
            tile.vertex(s);
        },[&](int a,int b,int c){
            tile.triangle(a,b,c);
            ids.insert(ids.end(),{a,b,c});
        });
        const auto before=nodes.size();
        const auto start=std::chrono::steady_clock::now();
        Crags crags(plan,tile);
        crags.build(ids.data(),int(ids.size()/3),[&](int id){
            const Node& p=nodes[id];
            return Vec{float(p.x*.01),float(p.y*.01),tile.points[id].height};
        },[&](int i,int j,float h,Vec n){
            const Node a=nodes[i],b=nodes[j];
            nodes.push_back({.5*(a.x+b.x),.5*(a.y+b.y),100.f*h,n});
        },[&](int a,int b,int c){
            if(size_t(std::max({a,b,c}))>=before) mesh.faces.insert(mesh.faces.end(),{a,b,c});
        });
        elapsed+=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        added+=int(nodes.size()-before);
        divided+=int(tile.splits.size());
        assert(nodes.size()==tile.points.size());
        assert(mesh.faces.size()/3==tile.splits.size()+tile.roots.size());
    }
    assert(added>5000 && divided>2*added-500 && divided<175000);
    std::map<Edge,int> edges;
    int hits=0;
    double error=0;
    for(int k=0;k<Sectors;++k)
    {
        const Mesh& mesh=meshes[k];
        const auto& tile=ground.sectors[k];
        const int before=int(mesh.nodes.size())-int(std::count_if(tile.points.begin()+tile.border,tile.points.end(),
            [](auto p){return p.coordinate==0.f;}));
        for(size_t i=0;i<mesh.faces.size();i+=3)
        {
            for(int side=0;side<3;++side)
            {
                const int p=mesh.faces[i+side],q=mesh.faces[i+(side+1)%3];
                const Node a=mesh.nodes[p],b=mesh.nodes[q],c=mesh.nodes[mesh.faces[i+(side+2)%3]];
                const double area=(b.y-a.y)*(c.x-a.x)-(b.x-a.x)*(c.y-a.y);
                assert(area>.001);
                if(std::max(p,q)>=before)
                {
                    PointKey from{a.x,a.y,a.z},to{b.x,b.y,b.z};
                    ++edges[{std::min(from,to),std::max(from,to)}];
                }
                for(double t:{0.,.19})
                {
                    const double x=a.x*.39+b.x*(.61-t)+c.x*t,y=a.y*.39+b.y*(.61-t)+c.y*t;
                    const double z=a.z*.39+b.z*(.61-t)+c.z*t;
                    float height=0;
                    Vec normal{};
                    assert(ground.sampleCentimetres(x,y,height,normal));
                    error=std::max(error,std::abs(height-z));
                    assert(error<.04);
                    const auto diff=(a.n*.39f+b.n*float(.61-t)+c.n*float(t)).unit()-normal;
                    assert(normal.z>0 && diff.dot(diff)<2.e-7f);
                    if(t>0)
                    {
                        Vec contact{};
                        float floor=0;
                        assert(ground.sampleCentimetres(x,y,floor,contact,SurfaceNormal::Geometric));
                        assert(floor==height && contact.z>0);
                        for(auto end:{b,c})
                        {
                            const Vec edge{float(end.x-a.x),float(end.y-a.y),end.z-a.z};
                            assert(std::abs(contact.dot(edge.unit()))<.0001f);
                        }
                    }
                    ++hits;
                }
            }
        }
    }
    for(const auto& edge:edges)
    {
        const auto& a=edge.first.first;
        const auto& b=edge.first.second;
        if(std::abs(std::get<0>(a))==Outer*100 && std::get<0>(a)==std::get<0>(b)) continue;
        if(std::abs(std::get<1>(a))==Outer*100 && std::get<1>(a)==std::get<1>(b)) continue;
        assert(edge.second==2);
    }
    if(!forceBorder)
    {
        Node crest{};
        for(const Mesh& mesh:meshes)
            for(const Node& p:mesh.nodes) if(p.z>crest.z) crest=p;
        auto height=[&](double x,double y,float& z)
        {
            Vec n;
            if(!ground.sampleCentimetres(x*100,y*100,z,n)) return false;
            z*=.01f;
            return true;
        };
        // The old second End stop faced a wall 18 m away on seed INT32_MIN.
        // Check the actual triangles every metre between the selection probes.
        const auto view=shoulder(crest.x*.01,crest.y*.01,height);
        float floor;
        assert(height(view.x,view.y,floor));
        for(int side:{-15,0,15})
        {
            const double yaw=(view.heading+side)*GrassModel::Tau/360.;
            const double slope=std::tan(Lookout::Pitch*GrassModel::Tau/360.);
            for(int d=1;d<=200;++d)
            {
                float z;
                assert(height(view.x+d*std::cos(yaw),view.y+d*std::sin(yaw),z));
                assert(z<floor+Lookout::Eye+slope*d);
            }
        }
        std::printf("upper slope %u | %.1f m, view clear for 200 m\n",seed,floor);
    }
    // Each outcrop takes its own footing from the refined surface, even
    // on the far side of sector boundaries. The seed must replay exactly.
    auto sample=[&](float x,float y,float& z,Vec& n)
    {
        if(!ground.sampleCentimetres(100.*x,100.*y,z,n,SurfaceNormal::Geometric)) return false;
        z*=.01f;
        return true;
    };
    auto beds=[&]()
    {
        std::vector<std::tuple<float,float,float,float,float,float,float,int>> result;
        for(const Vec& p:plan.peak)
            Fell::summitBeds(seed,p,sample,[&](const Fell::Block& b)
            {
                float h;
                Vec n;
                assert(sample(b.root.x,b.root.y,h,n) && n.z>=.34f);
                assert(b.root.z<h && h-b.root.z<1.54f*b.scale.z);
                assert(b.slot>=0 && b.slot<5 && b.scale.x>0 && b.scale.y>0 && b.scale.z>0);
                result.emplace_back(b.root.x,b.root.y,b.root.z,b.scale.x,b.scale.y,b.scale.z,b.yaw,b.slot);
            });
        return result;
    };
    const auto outcrops=beds();
    assert(outcrops.size()>200 && outcrops.size()<6000 && outcrops==beds());
    std::printf("summit beds %u | %zu attached blocks\n",seed,outcrops.size());
    std::printf("ridge %u | %d new points, %d extra faces, %d hits, %.4f mm max, %.2f ms serial\n",
                seed,added,divided,hits,error*10,elapsed*1000);
}

int main()
{
    exercise(1337,false);
    exercise(9000,true);
    exercise(0x80000000u,false);
}
