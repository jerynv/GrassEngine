#pragma once
#include "FloraAtlas.h"

namespace Flora
{
// A form is an architectural habit. Stage changes its probability, so
// neighbouring trees of the same age can still have different silhouettes.
enum class Form : uint8_t { Full, Upright, Weathered };
struct Vertex
{
    GrassModel::Vec p,normal,tangent;
    float u,v,tint,ambient,sway,drop;
};

namespace Detail
{
using GrassModel::Vec;
using GrassModel::Up;
using GrassModel::cross;

inline Vec azimuth(float angle) { return {std::cos(angle),std::sin(angle),0}; }
inline float length(Vec v) { return std::sqrt(v.dot(v)); }
inline float jitter(uint32_t key,uint32_t channel) { return 2*random01(key,channel)-1; }
inline Vec transverse(Vec v)
{
    return cross(v,std::abs(v.z)<.96f ? Up : Vec{1,0,0}).unit();
}

// A child is attached to the parent's actual rendered chord even when the
// intervening internodes have been removed at a coarser level of detail.
struct Axis
{
    int count=0;
    Vec p[24]{};
    float r[24]{};

    void add(Vec point,float radius) { p[count]=point; r[count++]=radius; }
    Vec at(float t) const
    {
        const float index=sat(t)*(count-1);
        const int i=std::min(int(index),count-2);
        return p[i]+(p[i+1]-p[i])*(index-i);
    }
};

inline Axis branch(Vec a,Vec b,Vec bow,int steps,float radius,float tip,uint32_t key)
{
    Axis path;
    const Vec across=transverse((b-a).unit());
    const float kink=length(b-a)*.042f;
    for (int i=0;i<=steps;++i)
    {
        const float t=float(i)/steps;
        const Vec bend=bow+across*(kink*jitter(key,61+i));
        path.add(a+(b-a)*t+bend*(4*t*(1-t)),mix(radius,tip,t)*(1-.16f*t*(1-t)));
    }
    return path;
}

// Trunk and scaffold dimensions are fractions of the mature height. Zeroes
// in the lateral columns denote the tiered conifers with their own whorls.
// Shrubs use the tier count for the number of independent basal shoots.
struct Habit
{
    float height;
    int tiers;
    float radius,first,last,lean,bend;
    float span,lower,rise,arch;
    float forkLength,sprayLength,lift;
};
constexpr Habit Habits[SpeciesCount]={
    // cm  tiers    bole     leader span    lean   bend   reach  base rise   bow   fork   spray  lift
    {1100,12, .031f,.206f,.750f,.091f,.69f, .32f,.33f,.44f,-.125f, 147,119,.78f}, // Oak
    {1300,15, .011f,.243f,.884f,.078f,.54f, .16f,.38f,.53f, .090f, 102, 93,.60f}, // Birch
    {1800,15, .014f,.149f,.940f,.021f,.13f, 0,0,0,0,0,0,0},                        // Fir
    { 900,12, .041f,.194f,.640f,.091f,.69f, .41f,.54f,.31f, .190f, 147,145,.40f}, // Willow
    { 170, 7, .017f,0,0,0,0,                .42f,.44f,.235f,.014f, .173f,.192f,.78f}, // Hazel
    { 110, 8, .017f,0,0,0,0,                .81f,.30f,.34f, .014f, .245f,.257f,.41f}, // Juniper
    {1600,12, .020f,.520f,.778f,.122f,.51f, .30f,.683f,.140f,.11f, 170,164,.71f}, // Pine
    {1200,12, .023f,.172f,.758f,.048f,.39f, .27f,.296f,.50f,-.05f, 130,119,.91f}, // Maple
    {1700,16, .012f,.206f,.936f,.041f,.191f,0,0,0,0,0,0,0},                       // Larch
    { 800,10, .017f,.217f,.754f,.107f,.63f, .235f,.382f,.423f,.09f,  93, 83,.63f}, // Rowan
    { 150, 8, .016f,0,0,0,0,                .65f,.405f,.323f,.112f, .225f,.225f,.37f}, // Dogwood
    { 230, 7, .015f,0,0,0,0,                .46f,.527f,.142f,.184f, .217f,.190f,.69f}  // Elder
};

// Stable keys belong to forks and buds, never to a mutable random stream.
// Branch order controls apical dominance, curvature, taper and leaf habit.
// The model uses a fixed growth budget, with no per-frame growth simulation.
template<class AddVertex,class Face>
struct Plant
{
    Species type;
    uint32_t seed;
    int lod;
    bool dead;
    AddVertex& vertex;
    Face& face;
    float height;
    Form form;
    bool slender() const { return form==Form::Upright && !shrub(); }
    bool old() const { return form==Form::Weathered && !shrub(); }
    bool birch() const { return type==Species::Birch; }
    bool willow() const { return type==Species::Willow; }
    const Habit& habit() const { return Habits[int(type)]; }
    bool shrub() const { return habit().first==0; }
    bool larch() const { return type==Species::Larch; }
    bool tiered() const { return type==Species::Fir || larch(); }
    bool pine() const { return type==Species::Pine; }
    bool maple() const { return type==Species::Maple; }
    bool rowan() const { return type==Species::Rowan; }
    bool dogwood() const { return type==Species::Dogwood; }
    int detail(int full,int middle,int farCount) const
    {
        return lod==0 ? full : lod==1 ? middle : farCount;
    }
    float wind(Vec p) const
    {
        if (dead) return 0;
        const float h=sat(p.z/height);
        return h*h*(birch()?.62f:shrub()?.40f:.33f)*(slender()?1.28f:old()?.84f:1.f);
    }

    // Parallel transport keeps the bark seam stationary around curved limbs.
    // Bark has continuous v in metres and u in metres around each section.
    void tube(const Axis& path,int sides,uint32_t key,bool broken=false,bool capBase=false)
    {
        Vec frame=transverse((path.p[1]-path.p[0]).unit());
        float distance=0;
        int ring[2][13],cap[13];
        for (int i=0;i<path.count;++i)
        {
            const int lo=std::max(0,i-1),hi=std::min(path.count-1,i+1);
            const Vec axis=(path.p[hi]-path.p[lo]).unit();
            frame=(frame-axis*axis.dot(frame)).unit();
            const Vec right=cross(axis,frame);
            const float slope=(path.r[lo]-path.r[hi])/length(path.p[hi]-path.p[lo]);
            if (i) distance+=length(path.p[i]-path.p[lo]);
            const bool end=broken && i+1==path.count;
            const bool cut=end || (capBase && !i);
            const float h=sat(path.p[i].z/height);
            const float ao=.39f+.41f*std::sqrt(h);
            const float tone=.33f+.34f*random01(key,13);
            for (int j=0;j<=sides;++j)
            {
                const int index=j%sides;
                const float angle=Tau*index/sides;
                const Vec radial=frame*std::cos(angle)+right*std::sin(angle);
                const Vec direction=(radial+axis*slope).unit();
                const float rib=jitter(key,index+22);
                const float tooth=end ? path.r[i]*(.12f+1.64f*std::pow(random01(key,index+38),1.87f)) : 0;
                const Vec p=path.p[i]+radial*(path.r[i]*(1+.072f*rib))+axis*tooth;
                ring[i&1][j]=vertex({p,direction,cross(axis,radial),
                    .01f*Tau*path.r[i]*j/sides,.01f*(distance+tooth),
                    tone+.11f*rib,ao,wind(path.p[i]),0});
                if (cut)
                {
                    const Vec d=(p-path.p[i])*.01f;
                    cap[j]=vertex({p,end?axis:axis*-1.f,frame,d.dot(frame),d.dot(right),
                                   .81f+.08f*rib,ao,0,0});
                }
                if (i && j)
                {
                    const int* prev=ring[(i-1)&1];
                    const int* row=ring[i&1];
                    face(prev[j-1],row[j-1],row[j],false);
                    face(prev[j-1],row[j],prev[j],false);
                }
            }
            if (cut)
            {
                const int core=vertex({path.p[i],end?axis:axis*-1.f,frame,0,0,.93f,ao,0,0});
                for (int j=0;j<sides;++j)
                    face(core,cap[end?j+1:j],cap[end?j:j+1],false);
            }
        }
    }

    // The atlas rachis starts at the branch contact. The centre ridge and
    // pitched sides give the spray thickness without a second crossed quad.
    void spray(Vec start,Vec end,float width,float roll,uint32_t key)
    {
        // Low shoots turn away from the ground, retaining the attachment
        // point. Limit roll on flat, spreading growth to clear the soil.
        const float clearance=std::min(start.z,end.z);
        if (clearance<.65f*width)
        {
            end.z=std::max(end.z,.21f*width);
            roll*=sat(clearance/(.65f*width));
        }
        const Vec span=end-start;
        const Vec along=span.unit(),across=transverse(along);
        const Vec side=across*std::cos(roll)+cross(across,along)*std::sin(roll);
        const Vec normal=cross(side,along);
        const int tile=sprayTile(type,lod,key);
        const float flip=random01(key,32)<.5f?-1.f:1.f;
        const float tone=.18f+.64f*random01(key,33);
        const float drop=random01(key,34);
        const float light=.39f+.35f*sat(start.z/height);
        const float flex=wind(start);
        const float twist=.13f*jitter(key,35)*sat(clearance/(.65f*width));
        auto point=[&](float x,float t,float crease=0.f)
        {
            const Vec p=start+span*t+(side*(.5f*x)+normal*(crease+x*t*twist))*width;
            // Wrap the lighting across the foliage instead of exposing flat cards.
            const Vec n=(normal+side*(.38f*x)+Up*.41f+along*(.42f*(t-.36f))).unit();
            const Vec tangent=(side-n*n.dot(side)).unit()*flip;
            const float u=(Cell*(tile%Columns+.5f)+x*flip*(Cell*.5f-Inset))/AtlasSize;
            const float v=(Cell*(tile/Columns+1)-Inset-.5f-t*(Cell-2*Inset-1))/AtlasSize;
            return vertex({p,n,tangent,u,v,sat(tone+.21f*(t-.5f)),light+.20f*t,
                           mix(flex,.86f+.14f*random01(key,36),t),drop});
        };
        if (lod==2)
        {
            const int a=point(-1,0),b=point(1,0),c=point(-1,1),d=point(1,1);
            face(a,c,b,true);
            face(b,c,d,true);
            return;
        }
        const int root=point(0,0),l=point(-1,.165f),r=point(1,.165f);
        const int a=point(-1,.86f),b=point(1,.86f),tip=point(0,1);
        if (lod==1)
        {
            face(root,l,r,true);
            face(l,a,r,true);
            face(r,a,b,true);
            face(a,tip,b,true);
            return;
        }
        const int ridge=point(0,.48f,.13f);
        face(root,l,ridge,true);
        face(root,ridge,r,true);
        face(l,a,ridge,true);
        face(r,ridge,b,true);
        face(a,tip,ridge,true);
        face(b,ridge,tip,true);
    }

    void roots(float radius)
    {
        if (lod==2) return;
        const int count=detail(7,5,0);
        for (int i=0;i<count;++i)
        {
            const uint32_t key=hash(seed+1093+i);
            const Vec out=azimuth((Tau*i+1.1f*jitter(key,0))/count);
            const Vec dir=cross(Up,out);
            Axis root;
            root.add((out*.38f+Up*1.21f)*radius,radius*.58f);
            root.add((out*1.22f+Up*.25f)*radius,radius*.46f);
            if (!lod) root.add((out*1.81f+dir*(.35f*jitter(key,2)))*radius,radius*.28f);
            root.add((out*(2.45f+random01(key,1))-Up*.40f)*radius,radius*.08f);
            tube(root,detail(6,4,3),key);
        }
    }

    void fork(Vec origin,Vec outward,float vigor,float sign,uint32_t key)
    {
        const bool bush=shrub();
        const bool creeping=type==Species::Juniper;
        const Vec side=cross(Up,outward);
        // For bushes both lengths scale with the current stem height.
        const float unit=bush?height:slender()?.81f:1.f;
        const float reach=unit*habit().forkLength*vigor*(1+.30f*jitter(key,1));
        const float lift=habit().lift+.50f*jitter(key,2)+(slender()?.37f:old()?-.09f:0.f);
        const Vec lateral=(outward*(.73f+.28f*jitter(key,3))+side*sign).unit();
        const Vec tip=origin+(lateral+Up*lift).unit()*reach;
        const float size=unit*habit().sprayLength*(.87f+.13f*vigor);
        const float radius=reach*(bush?.021f:.026f);
        if (lod==2)
        {
            // The same lateral buds anchor the coarse approximation.
            for (int j=0;j<2;++j)
            {
                const uint32_t k=hash(key+200+j);
                Vec aim=tip+(lateral+side*(j?.87f:-.84f)+Up*(.43f+jitter(k,1))).unit()*(1.28f*size);
                if (willow())
                {
                    if (j) aim=origin+lateral*size*.64f-Up*std::min(origin.z*.88f,size*2.15f);
                    else aim=tip+(lateral+Up*.24f)*size*1.29f;
                }
                else if (birch()) aim=aim-Up*(size*.57f);
                else if (pine()) aim.z=mix(tip.z,aim.z,.64f)+size*.28f;
                else if (dogwood() || rowan()) aim.z=mix(tip.z,aim.z,.73f);
                const float width=willow() && j?1.42f:rowan()?2.52f:dogwood()?2.04f:2.21f;
                spray(origin,aim,width*size,1.39f*jitter(k,3),k);
            }
            return;
        }

        const Vec bend=Up*((willow()?.24f:birch()?.11f:-.09f)*reach)
                      +side*(.14f*reach*jitter(key,8));
        const Axis forkAxis=branch(origin,tip,bend,detail(3,2,1),radius,radius*.22f,key);
        tube(forkAxis,detail(4,3,3),key);
        const int count=bush?2:3;
        for (int j=0;j<count;++j)
        {
            const uint32_t k=hash(key+200+j);
            const Vec root=forkAxis.at((j+1.f)/count);
            const float angle=(j&1?1.f:-1.f)*(.63f+.78f*random01(k,5))*sign;
            const Vec dir=(lateral+cross(Up,lateral)*angle).unit();
            const float arch=creeping?.38f:willow()?-.94f:birch()?-.35f+.86f*jitter(k,6):
                dogwood()?.16f+.32f*jitter(k,6):rowan()?.22f+.59f*jitter(k,6):.49f+.66f*jitter(k,6);
            const Vec limb=root+(dir+Up*arch).unit()*(size*(willow()?.91f:.45f+.31f*random01(k,7)));
            const Axis twig=branch(root,limb,Up*(size*(willow()?.29f:.08f)),2,
                                   radius*.36f,radius*.077f,k);
            if (!lod) tube(twig,3,k);
            const int buds=lod ? 2 : bush ? 3 : 4;
            for (int n=0;n<buds;++n)
            {
                const uint32_t bud=hash(k+39+n);
                const float t=float(n+1)/buds;
                const float swing=(n&1?1.f:-1.f)*(.42f+1.05f*random01(bud,1));
                const Vec heading=(dir+cross(Up,dir)*swing).unit();
                const float rise=pine()?.54f+.52f*jitter(bud,2):dogwood()?.13f+.67f*jitter(bud,2):
                    rowan()?.05f+.99f*jitter(bud,2):(creeping?.53f:birch()?-.36f:.39f)+1.30f*jitter(bud,2);
                const float span=size*(1+.27f*jitter(bud,3));
                const Vec base=lod?root:twig.at(t);
                Vec end=(lod?limb:base)+(heading+Up*rise).unit()*span;
                float width=span*(1.05f+.19f*jitter(bud,4));
                if (willow())
                {
                    if (!n)
                        end=base+(heading+Up*.35f)*(.81f*span);
                    else
                    {
                        const float fall=std::min(base.z*.89f,span*((lod?2.41f:1.65f)+.63f*jitter(bud,5)));
                        end=base+heading*span*.32f-Up*fall;
                        width=span*(lod?.88f:.63f);
                    }
                }
                const float scale=lod?(dogwood()?1.15f:1.38f):(creeping?1.25f:1.f);
                spray(base,end,width*scale,1.50f*jitter(bud,6),bud);
            }
        }
    }

    void limb(Vec start,Vec out,float rank,float radius,uint32_t key)
    {
        const bool bush=shrub();
        const Vec side=cross(Up,out);
        const float vigor=(1+.19f*jitter(key,1))*(1-.24f*rank);
        float reach=height*habit().span*vigor*std::sqrt(1-.90f*rank*rank);
        reach*=slender()?.68f:old()?1.084f:1.f;
        if (maple()) reach*=.61f+.60f*std::sin(.5f*Tau*rank);
        const float elevation=habit().lower+habit().rise*rank;
        const float scatter=bush?.084f:pine()?.026f:.047f;
        float z=height*(elevation+scatter*jitter(key,2));
        // One of the first lateral shoots of rowan becomes a second leader.
        if (rowan() && rank>.10f && rank<.16f) z=height*.76f;
        const Vec end=start+out*reach+Up*(z-start.z);
        const Vec bow=(Up*habit().arch+side*(.17f*jitter(key,3)))*reach;
        if (dead || (old() && rank<.84f && random01(key,419)<.21f))
        {
            const float fraction=.12f+.59f*random01(key,4);
            const Axis stub=branch(start,start+(end-start)*fraction,bow*fraction,
                                  detail(4,2,1),radius,radius*(1-.87f*fraction),key);
            tube(stub,detail(7,4,3),key,true);
            if(!lod && fraction>.31f && !bush)
            {
                // A lateral spur and a torn end remain on a long branch scar.
                const Vec stop=stub.at(.58f);
                const Vec drift=(out*.37f+side*(jitter(key,427)<0?-.67f:.67f)+Up*.37f)*(.31f*reach);
                tube(branch(stop,stop+drift,Up*(.22f*radius),3,radius*.33f,radius*.19f,key+5),5,key+13,true);
            }
            return;
        }
        const Axis main=branch(start,end,bow,bush?detail(4,2,1):detail(6,3,2),
                               radius,radius*.105f,key);
        tube(main,bush?detail(5,3,3):detail(7,4,3),key);
        const int count=bush?4:birch() || rowan()?5:6;
        for (int n=0;n<count;++n)
        {
            const uint32_t k=hash(key+31+n);
            const float from=bush?.19f:pine()?.45f:rowan()?.238f:.097f;
            const float t=from+(1-from)*(n+.58f+.40f*random01(k,0))/count;
            const float turn=.34f*jitter(k,3);
            fork(main.at(t),(out+side*turn).unit(),vigor,n&1?-1.f:1.f,k);
        }
    }

    // Fir spreads in dense whorls. Larch has fewer limbs on each tier,
    // upward tips and pendulous branchlets bearing the needle rosettes.
    void bough(Vec start,Vec out,float rank,uint32_t key)
    {
        const Vec side=cross(Up,out);
        const float taper=larch()?.016f+.159f*std::pow(1-rank,.62f):.018f+.197f*std::pow(1-rank,.76f);
        const float reach=height*taper*(1+.20f*jitter(key,0))*(slender()?.78f:1.f);
        const float slope=larch()?.032f+.25f*rank+.16f*jitter(key,1):-.13f+.48f*rank+.26f*jitter(key,1);
        const float rise=std::max(reach*slope,.42f*reach-start.z);
        const Vec tip=start+out*reach+Up*rise;
        const Vec bow=(side*(.085f*jitter(key,2))-Up*(larch()?.183f:.13f))*reach;
        const float radius=reach*.016f;
        if (dead || (old() && rank<.67f && random01(key,419)<.21f))
        {
            const float fraction=.21f+.57f*random01(key,3);
            const Axis stub=branch(start,start+(tip-start)*fraction,bow*fraction,
                                  detail(3,2,1),radius,radius*.38f,key);
            tube(stub,detail(4,3,3),key,true);
            return;
        }
        if (lod==2)
        {
            // Deciduous larch retains the larger woody limbs in winter.
            if (larch() && rank<.54f)
                tube(branch(start,tip,bow,1,radius,radius*.10f,key),3,key);
            for (int i=0;i<(larch()?2:3);++i)
            {
                const uint32_t k=hash(key+307+i);
                const float offset=larch()?(i?.73f:-.73f):float(i-1);
                const Vec delta=side*(offset*reach*.19f)+Up*reach*(larch()?(i?.012f:-.25f):i==1?.09f:-.11f);
                spray(start,tip+out*(reach*.28f)+delta,(larch()?.56f:.66f)*reach,
                      offset*.92f+.21f*jitter(k,3),k);
            }
            return;
        }
        const Axis axis=branch(start,tip,bow,detail(4,2,1),radius,radius*.12f,key);
        tube(axis,detail(4,3,3),key);
        for (int j=0;j<6;++j)
        {
            const uint32_t k=hash(key+j+307);
            const float t=(j+.65f+.24f*random01(k,1))/7.f;
            const Vec base=axis.at(t);
            const Vec dir=(out*(.91f+.26f*jitter(k,2))+side*(j&1?1.f:-1.f)).unit();
            const float spread=reach*(larch()?.337f-.104f*t:.42f-.135f*t)*(1+.24f*jitter(k,3));
            const float drop=larch()?.19f*rank-.56f:.35f*rank-.23f;
            const Vec end=base+(dir+Up*(drop+.34f*jitter(k,4)))*spread;
            if (lod)
                spray(base,end+(dir+Up*.19f)*spread*.94f,spread*(larch()?1.47f:1.32f),1.06f*jitter(k,3),k);
            else
            {
                const Axis twig=branch(base,end,Up*(-.14f*spread),2,radius*.40f,radius*.067f,k);
                tube(twig,3,k);
                spray(twig.at(.26f),end+(out-Up*.42f)*(spread*.69f),spread*1.25f,
                      1.18f*jitter(k,3),k);
                spray(end,end+(dir+Up*(.23f+.27f*jitter(k,5)))*spread*1.03f,
                      spread*.99f,1.40f*jitter(k,6),hash(k));
            }
        }
        spray(axis.at(.76f),tip+(out+Up*.63f)*reach*.22f,
              reach*.32f,.49f*jitter(key,7),hash(key+711));
    }

    // Reiteration at the crown closes the skylight above the main leader.
    // Shrubs have new upright shoots within the older spreading stems.
    void crown(Vec base,Vec tip,float radius,uint32_t key)
    {
        const Axis leader=branch(base,tip,azimuth(random01(key,1)*Tau)*radius,
                                 detail(4,2,1),radius,radius*.15f,key);
        tube(leader,detail(6,4,3),key);
        for (int j=0;j<detail(14,8,5);++j)
        {
            const uint32_t k=hash(key+238+j);
            const float span=height*(shrub()?.27f:birch()?.076f:pine()?.102f:.132f);
            const Vec aim=azimuth(Tau*random01(key,3)+2.39996323f*j);
            const Vec origin=leader.at(.58f+.42f*random01(k,3));
            const float width=span*(lod==0?1.13f:1.51f);
            spray(origin,tip+(aim+Up*(.42f+.37f*jitter(k,4)))*span,
                  width,1.07f*jitter(k,1),k);
        }
        for (int n=0;n<5;++n)
        {
            const uint32_t k=hash(key+80+n);
            const Vec out=azimuth(2.39996323f*n+Tau*random01(key,3));
            fork(leader.at(.24f+.19f*n),out,.69f+.18f*random01(k,3),n&1?-1.f:1.f,k);
        }
    }

    void grow()
    {
        constexpr float golden=2.39996323f;
        const float phase=Tau*random01(seed,3);
        if (shrub())
        {
            const int stems=habit().tiers;
            for (int i=0;i<stems;++i)
            {
                const uint32_t key=hash(seed+i+1);
                const Vec out=azimuth(phase+i*golden+.26f*jitter(key,7));
                const Vec base=out*(height*.045f*random01(key,8))-Up*(height*.064f);
                limb(base,out,float(i)/stems,height*habit().radius,key);
            }
            if (!dead)
            {
                for (int j=0;j<2;++j)
                {
                    const float apex=dogwood()?.726f:.69f;
                    const Vec tip=(azimuth(phase+j*2.91f)*.066f+Up*(apex-.088f*j))*height;
                    crown(Up*(-.055f*height),tip,height*.014f,hash(seed+801+j));
                }
            }
            return;
        }

        const int count=slender()?std::max(6,int(.61f*habit().tiers)):habit().tiers;
        const float radius=height*habit().radius*(slender()?.61f:old()?1.27f:1.f);
        const Vec lean=azimuth(phase+1.71f)*(height*habit().lean*(slender()?.37f:old()?1.43f:1.f));
        const float drift=radius*habit().bend;
        Axis trunk;
        trunk.add(Up*(-1.24f*radius),radius*1.62f);
        trunk.add(Up*(.14f*radius),radius*1.43f);
        trunk.add(Up*(1.43f*radius),radius*1.08f);
        // A mature umbrella pine retains a few scars below its high crown.
        if (pine())
        {
            for (int j=1;j<=4;++j)
            {
                const float h=j*.112f;
                const Vec out=azimuth(phase+j*golden);
                const Vec node=Up*(height*h)+lean*(h*h)+out*(.49f*drift);
                const uint32_t k=hash(seed+952+j);
                trunk.add(node,radius*(1.04f-.23f*h));
                if (lod<2)
                {
                    const Vec stub=node+(out+Up*.4f)*radius*(1.62f+random01(k,4));
                    tube(branch(node,stub,Up*radius*.12f,detail(2,1,1),.27f*radius,.17f*radius,k),
                         detail(6,4,3),k,true);
                }
            }
        }
        const int firstBranch=trunk.count;
        const int active=dead?int(count*(.42f+.48f*random01(seed,7))):count;
        for (int i=0;i<active;++i)
        {
            const uint32_t key=hash(seed+i+493);
            const float t=float(i)/(count-1);
            const float h=mix(habit().first,habit().last,t);
            const Vec bend=azimuth(phase+5.5f*t)*drift+azimuth(Tau*random01(key,9))*drift*.52f;
            const float r=radius*std::pow(1-.91f*t,.65f);
            trunk.add(Up*(height*h)+lean*(h*h)+bend,r);
        }
        roots(radius);
        tube(trunk,detail(12,7,4),seed,dead,dead);

        float angle=phase;
        for (int i=0;i<active;++i)
        {
            const uint32_t key=hash(seed+i+493);
            const float rank=float(i)/(count-1);
            const Vec start=trunk.p[firstBranch+i];
            // Maple leaves and lateral buds grow in opposite pairs.
            angle+=(maple()?(i%2?.50f:.25f)*Tau:golden)+(maple()?.16f:.38f)*jitter(key,1);
            if (tiered())
            {
                const int order=(larch()?3:4)+int(2*random01(key,7));
                for (int n=0;n<order;++n)
                {
                    const uint32_t k=hash(key+41+n);
                    const Vec out=azimuth(angle+(n+.21f*jitter(k,9))*Tau/order);
                    const float t=.04f+(i?.50f:.14f)*random01(k,10);
                    const Vec node=start+(trunk.p[firstBranch+i-1]-start)*t;
                    bough(node,out,rank,k);
                }
                if (!dead)
                {
                    const int shoots=larch()?detail(2,2,1):detail(5,4,2);
                    for (int n=0;n<shoots;++n)
                    {
                        const uint32_t k=hash(key+118+n);
                        const Vec out=azimuth(angle+(n+.30f*jitter(k,1))*Tau/shoots);
                        const Vec end=start+(out*(.067f-.036f*rank)+Up*(.056f+.02f*jitter(k,2)))*height;
                        spray(start,end,(lod==2?.067f:.052f)*height,1.16f*jitter(k,3),k);
                    }
                }
            }
            else
            {
                const Vec out=azimuth(angle);
                const float r=trunk.r[firstBranch+i]*(.44f+.075f*jitter(key,6));
                limb(start,out,rank,r,key);
            }
        }
        if (!dead && !tiered())
        {
            const Vec top=trunk.p[trunk.count-1];
            const Vec spire=top+azimuth(angle)*radius+Up*(height*(willow()?.184f:birch()?.038f:.055f));
            crown(top,spire,radius*.20f,hash(seed+701));
        }
        if (!dead && tiered())
        {
            const Vec top=trunk.p[trunk.count-1];
            const Axis spike=branch(top,top+Up*(height*.052f),{},2,radius*.16f,radius*.028f,seed);
            tube(spike,detail(5,3,3),seed);
            for (int i=0;i<detail(13,7,3);++i)
            {
                const Vec base=spike.at(.71f*i/detail(13,7,3));
                spray(base,base+(azimuth(angle+i*golden)*.42f+Up*.90f)*(height*.042f),
                      height*.024f,1.21f*std::sin(i+.19f),hash(seed+609+i));
            }
        }
    }
};

template<class AddVertex,class Face>
void create(Species type,uint32_t seed,int level,bool dead,AddVertex& vertex,Face& face,Form form)
{
    const float height=Habits[int(type)].height*(1+.052f*jitter(seed,916));
    Plant<AddVertex,Face>{type,seed,std::clamp(level,0,2),dead,vertex,face,height,form}.grow();
}
}

template<class AddVertex,class Face>
void build(Species species,uint32_t seed,int level,AddVertex&& vertex,Face&& face,Form form=Form::Full)
{
    Detail::create(species,seed,level,false,vertex,face,form);
}

template<class AddVertex,class Face>
void buildDead(Species species,uint32_t seed,int level,AddVertex&& vertex,Face&& face,Form form=Form::Full)
{
    Detail::create(species,seed,level,true,vertex,face,form);
}
}
