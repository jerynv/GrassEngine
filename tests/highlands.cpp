#include "FellHabitat.h"
#include "ValleyCover.h"
#include "StoneContacts.h"

#include <cassert>
#include <cstdio>
#include <limits>

using namespace Valley;

static void window()
{
    // No reassignment until the trailing cells have passed the cull radius,
    // even walking diagonally through negative metre coordinates.
    SwardWindow w;
    auto step=[&](float x,float y)
    {
        int changed=0;
        w.move(x,y,[&](auto now){ ++changed; assert(now.slot>=0 && now.slot<SwardWindow::Cells); });
        for(int j=0;j<SwardWindow::Cells;++j)
        {
            const auto tile=w.tiles[j];
            assert(tile.slot==j && tile.slot==SwardWindow::wrap(tile.i)+SwardWindow::wrap(tile.j)*SwardWindow::Width);
        }
        // Compare with an independent intersection test on the entire
        // visible square, including its corners and a guard for overhang.
        constexpr float reach=SwardWindow::FadeEnd+1.5f;
        auto cell=[](float u){return int(std::floor(u/SwardWindow::Step));};
        for(int j=cell(y-reach);j<=cell(y+reach);++j)
            for(int i=cell(x-reach);i<=cell(x+reach);++i)
            {
                const auto tile=w.tiles[SwardWindow::wrap(i)+SwardWindow::wrap(j)*SwardWindow::Width];
                assert(tile.i==i && tile.j==j);
            }
        return changed;
    };
    assert(step(-.1f,-.1f)==25);
    assert(step(-.1f,-.1f)==0);
    assert(step(674.1f,842)==25);
    assert(step(-512,-512)==25);
    for(int i=1;i<=8192;++i)
    {
        const float t=-512+i*.125f;
        assert(step(t,t)<=2);
    }
    step(-512,-7);
    SwardWindow middle;
    middle.moveTussocks(-512,-7,[](auto){});
    int changes=0,coarse=0;
    for(int i=1;i<=4096;++i)
    {
        const float u=-512+i*.25f;
        const int count=step(u,-7);
        int entering=0;
        middle.moveTussocks(u,-7,[&](auto){++entering;});
        assert(count+entering<=1);
        for(float side:{-1.f,1.f})
        {
            const int x=int(std::floor((u+side*2*SwardWindow::FadeEnd-1)/(2*SwardWindow::Step)));
            const auto tile=middle.tiles[SwardWindow::wrap(x)+SwardWindow::wrap(-1)*SwardWindow::Width];
            assert(tile.i==x && tile.j==-1);
        }
        changes+=count;
        coarse+=entering;
    }
    assert(changes==32*SwardWindow::Width && coarse==16*SwardWindow::Width);
    // An out-and-back trip recovers the exact same addresses.
    const auto expected=w.tiles;
    assert(step(8591,3248)==25);
    assert(step(512,-7)==25);
    for(int i=0;i<SwardWindow::Cells;++i)
        assert(w.tiles[i].i==expected[i].i && w.tiles[i].j==expected[i].j);
}

static void contacts()
{
    using Map=StoneContacts;
    Map map;
    std::array<uint8_t,Map::Side*Map::Side> pixels;
    const int width=SwardWindow::Width;
    const int last=SwardWindow::Cells-1;
    const SwardWindow::Tile tiles[]={{-1,-1,last},{0,-1,last-width+1},{-1,0,width-1},{0,0,0}};
    map.clear(tiles[0]);
    map.add(last,{{-.001f,-.001f,100},{0,0,1},{.67f,.76f,.65f},0});
    SwardWindow grid;
    for(auto t:tiles) grid.tiles[t.slot]=t;
    Map::Regions damage{};
    map.invalidate(last,grid,damage);
    int changed=0;
    for(auto r:damage) if(!r.empty()) ++changed;
    assert(changed==4 && damage[0].width()<11 && damage[0].height()<11);
    int lo=255,hi=0;
    for(auto tile:tiles)
    {
        map.paint(tile,Map::full(),pixels.data());
        const int x=tile.i?Map::Side-1:0,y=tile.j?Map::Side-1:0;
        const int value=pixels[y*Map::Side+x];
        lo=std::min(lo,value);
        hi=std::max(hi,value);
        assert(pixels[(Map::Side-1-y)*Map::Side+Map::Side-1-x]==0);
    }
    assert(lo>249 && hi-lo<=1);
    // Same buffer slots one period away must not wrap a footprint onto
    // the wrong hillside. A removed stone also invalidates its neighbours.
    map.paint({width-1,width-1,last},Map::full(),pixels.data());
    assert(*std::max_element(pixels.begin(),pixels.end())==0);
    map.clear(tiles[0]);
    for(auto tile:tiles)
    {
        map.paint(tile,Map::full(),pixels.data());
        assert(*std::max_element(pixels.begin(),pixels.end())==0);
    }
}

// Replay an entire walk. Apply only the rectangular uploads to a simulated
// texture and compare every texel to a fresh raster after each cell change.
static void movingShadows(const World& w,const Fell::Shape& hill,uint32_t seed)
{
    using Map=StoneContacts;
    using Grid=SwardWindow;
    using Pixels=std::array<uint8_t,Map::Side*Map::Side>;
    Map map;
    Grid grid;
    std::vector<Pixels> cache(Grid::Cells);
    Pixels update,reference;
    int64_t bytes=0,whole=0;
    int steps=0;
    auto move=[&](float x,float y)
    {
        map.follow(x,y);
        const float gap=length(x-map.centerX,y-map.centerY);
        assert(gap+Grid::FadeEnd*std::sqrt(.70f)<std::sqrt(.12f)*Map::Metres);
        std::vector<Grid::Tile> entering;
        grid.move(x,y,[&](auto t){ entering.push_back(t); });
        if(entering.empty()) return;
        Map::Regions dirty{};
        for(auto t:entering)
        {
            map.invalidate(t.slot,grid,dirty);
            map.clear(t);
            plantTile(t,seed,&hill,64,
                [&](float u,float v,Site& s){ s=w.site(u,v,SurfaceNormal::Geometric);return true; },
                [](const Clump&){},[&](const Fragment& f){ map.add(t.slot,f); });
            map.invalidate(t.slot,grid,dirty);
        }
        ++steps;
        for(auto t:grid.tiles)
        {
            const auto box=dirty[t.slot];
            if(!box.empty())
            {
                assert(box.x0>=0 && box.x1<=Map::Side && box.y0>=0 && box.y1<=Map::Side);
                map.paint(t,box,update.data());
                for(int row=0;row<box.height();++row)
                    std::copy_n(update.data()+row*box.width(),box.width(),
                                cache[t.slot].data()+(box.y0+row)*Map::Side+box.x0);
                bytes+=box.width()*box.height();
                whole+=update.size();
            }
            map.paint(t,Map::full(),reference.data());
            assert(cache[t.slot]==reference);
        }
    };
    for(int frame=0;frame<=1200;++frame)
    {
        const float x=21.f+774.f*frame/1200;
        move(x,hill.pathY(x));
    }
    assert(steps>200 && bytes*2<whole);
    std::printf("stone contacts %u | %d changes, %lld bytes vs %lld for whole tiles\n",
                seed,steps,(long long)bytes,(long long)whole);
    // Cross the origin, jump a texture period, then return over old footprints.
    for(float x:{-159.5f,-.1f,.1f,3.99f,4.01f,27.99f,28.01f,160.1f,.1f,-159.5f})
        move(x,-.5f*x);
}

static void ledges()
{
    // Same deposit arriving on a shelf and a cliff. Only the shelf
    // should support pieces of loose stone.
    auto count=[](float nz)
    {
        int pieces=0;
        plantTile(SwardWindow::Tile{12,2,0},1337,nullptr,64,
            [&](float,float,Site& s)
            {
                s={};
                s.land=580;
                s.bank=10;
                s.normal={std::sqrt(1-nz*nz),0,nz};
                return true;
            },[](const Clump&){},[&](const Fragment&){++pieces;});
        return pieces;
    };
    assert(count(.33f)==0 && count(.47f)==0);
    assert(count(.58f)<count(.81f) && count(.81f)>150);
    auto shelf=[](float nz,float z)
    {
        int growing=0;
        plantTile(SwardWindow::Tile{16,4,0},1337,nullptr,64,
            [&](float,float,Site& s)
            {
                s={};
                s.land=z;
                s.bank=521;
                s.ledge=true;
                s.normal={std::sqrt(1-nz*nz),0,nz};
                return true;
            },[&](const Clump& c)
            {
                assert(std::abs(c.root.z-(z-.029f))<.0001f && c.normal.z==nz);
                assert(c.height>0 && c.height<1 && c.width<1 && c.dry>.55f);
                ++growing;
            },[](const Fragment&){ assert(false); });
        return growing;
    };
    assert(shelf(.72f,145)==0 && shelf(1,515)==0);
    assert(shelf(.92f,145)>600 && shelf(.92f,145)<3900);
    assert(shelf(.92f,145)>shelf(.81f,145));
}

static void checkBearings(const Fell::Shape& hill)
{
    for(float x=21;x<795;x+=.25f)
    {
        const float aim=hill.trailHeading(x);
        const float ahead=std::atan2(hill.pathY(x+6)-hill.pathY(x),6.f)*(360.f/GrassModel::Tau);
        // Keep the trail in view, with no more than 3 degrees of yaw per metre.
        assert(std::abs(aim-ahead)<10.f);
        const float step=length(.25f,hill.pathY(x+.25f)-hill.pathY(x));
        assert(std::abs(hill.trailHeading(x+.25f)-aim)<3.f*step);
    }
}

static void basin(uint32_t seed)
{
    World w;
    w.prepare(seed,true);
    w.compactStrips=true;
    const Fell::Shape hill(w.river);
    checkBearings(hill);
    for(int j=0;j<w.n;++j)
    {
        const auto row=hill.section(w.axis[j]);
        for(int i=0;i<w.n;++i)
        {
            const Cell p=hill.ground(w.axis[i],w.axis[j],row);
            assert(std::isfinite(p.land) && p.water==0 && p.wet>=0 && p.wet<=1);
            assert((p.land>0)==(p.bank>0));
            w.terrain[j*w.n+i]=p;
        }
    }
    hill.erode(w);
    for(int j=0;j<w.n;++j) w.normalRow(j);
    for(int j=-1400;j<=1400;j+=4)
    {
        const auto row=hill.section(j);
        assert(w.site(.5f*(row.east+row.west),j).land< -20);
    }
    auto path=[&](float x){return w.site(x,hill.pathY(x)).land;};
    float grade=0;
    for(int i=42;i<800;++i)
    {
        const float z=path(i);
        const float dist=length(1,hill.pathY(i+1)-hill.pathY(i));
        grade=std::max(grade,std::abs(path(i+1)-z)/dist);
        assert(z>0 && std::isfinite(z));
    }
    assert(path(792)>250 && path(51)<18 && grade<1.4f);
    for(float x=-20;x<950;x+=.57f)
    {
        for(float d=-55;d<56;d+=1.17f)
        {
            const float y=hill.pathY(x)+d;
            const float exact=hill.trail(x,y),fast=hill.plantingTrail(x,y);
            assert(fast==exact || (std::abs(exact)>2.3f && std::abs(fast)>2.3f));
            if(std::abs(x-555.f-.079f*y)>=126.f) assert(std::abs(hill.bed(x,y))>55.f);
        }
    }
    for(int field=0;field<3;++field)
        for(int j=1;j<10;++j)
        {
            const float u=.5f*(hill.Borders[field]+hill.Borders[field+1]);
            const float y=hill.fieldY(u,hill.Ends[j]);
            for(float side:{-.05f,.05f})
            {
                const float v=y+side;
                const auto h=hill.habitat(hill.fieldX(u,v),v,20,30,1);
                const int row=j+int(side>0);
                if(row==10) { assert(!h.pasture); continue; }
                assert(h.pasture==1 && !h.cliff && !h.bracken);
                const float hay=.12f+random01(address(field,row,hill.key+85),1)*.88f;
                assert(std::abs(hay-h.hay)<1.e-6f);
            }
        }
    Fell::groves(w,hill);
    if(seed==1337 || seed==0xffffffffu) movingShadows(w,hill,seed);
    size_t woody=0;
    for(const auto& p:w.plants)
    {
        auto s=w.site(p.root.x,p.root.y);
        assert(p.slot>=0 && p.slot<MeshSlots && familyOf(p.slot)==p.family);
        if(p.family!=Stone) assert(std::abs(p.root.z-s.land)<.001f);
        if(tree(p.family))
        {
            assert(std::abs(hill.trail(p.root.x,p.root.y))>=3.6f);
            ++woody;
        }
    }
    assert(woody>300 && w.count[Fern]>100 && w.count[Stone]>100);
    std::array<int,12> counts{};
    auto place=[&](const Fell::Block& b)
    {
        assert(b.slot>=0 && b.slot<12);
        assert(std::isfinite(b.root.z) && b.scale.x>0 && b.scale.y>0 && b.scale.z>0);
        assert(std::abs(hill.trail(b.root.x,b.root.y))>1.6f);
        ++counts[b.slot];
    };
    Fell::enclosures(w,hill,place);
    Fell::outcrops(w,&hill,place);
    for(auto count:counts) assert(count>0);
    auto sample=[&](float x,float y,Site& s){ s=w.site(x,y,SurfaceNormal::Geometric); return true; };
    int blades=0,fragments=0;
    for(auto tile:{SwardWindow::Tile{2,-4,1},SwardWindow::Tile{9,7,2},SwardWindow::Tile{17,16,4}})
    {
        std::vector<Clump> planted;
        std::vector<Fragment> loose;
        plantTile(tile,seed,&hill,64,sample,[&](const Clump& p){planted.push_back(p);},
                  [&](const Fragment& p){loose.push_back(p);});
        assert(!planted.empty());
        size_t n=0,m=0;
        tile.slot+=7;
        plantTile(tile,seed,&hill,64,sample,[&](const Clump& p){
            const auto& a=planted.at(n++);
            assert(a.root.x==p.root.x && a.root.y==p.root.y && a.root.z==p.root.z);
            assert(p.width==a.width && p.height==a.height && p.dry==a.dry && p.yaw==a.yaw);
            const auto s=w.site(p.root.x,p.root.y,SurfaceNormal::Geometric);
            assert(std::abs(s.land-.021f-p.root.z)<.0001f && p.root.z>0.f);
            assert(s.bank>.65f && p.normal.z>.61f);
            ++blades;
        },[&](const Fragment& p){
            const auto& a=loose.at(m++);
            assert(a.root.x==p.root.x && a.root.y==p.root.y && a.root.z==p.root.z);
            assert(a.scale.x==p.scale.x && a.scale.y==p.scale.y && a.scale.z==p.scale.z && a.yaw==p.yaw);
            assert(p.scale.x>0 && p.scale.x<4 && p.scale.y>0 && p.scale.z>0 && p.normal.z>.47f);
            const Vec hit=p.root+p.normal*(.23f*p.scale.x);
            const Site s=w.site(hit.x,hit.y);
            assert(std::abs(hit.z-s.land)<.001f && s.bank>=0);
            ++fragments;
        });
        assert(n==planted.size() && m==loose.size());
        size_t bare=0;
        plantTile(tile,seed,&hill,64,sample,[&](const Clump& p){
            const auto& a=planted.at(bare++);
            assert(p.root.x==a.root.x && p.root.y==a.root.y && p.yaw==a.yaw);
        });
        assert(bare==planted.size());
        plantTile(tile,seed,&hill,48,sample,[&](const Clump& p){
            const float span=2*SwardWindow::Step;
            const float x=p.root.x-span*tile.i-1,y=p.root.y-span*tile.j-1;
            assert(x>0 && x<span && y>0 && y<span && p.height>0);
            assert(std::abs(w.site(p.root.x,p.root.y).land-p.root.z-.021f)<.0001f);
        },[](const Fragment&){assert(false);},true);
    }
    assert(fragments>0);
    std::printf("seed %u | %.1f m climb, %.2f max grade | %zu trees, %d patches, %d fragments\n",
                seed,path(792)-path(51),grade,woody,blades,fragments);
}

int main()
{
    window();
    contacts();
    ledges();
    for(uint32_t seed=0;seed<1024;++seed) checkBearings(Fell::Shape(Course(seed)));
    for(uint32_t seed:{1337u,0u,9000u,206u,12u,0x7fffffffu,0x80000000u,0xffffffffu}) basin(seed);
}
