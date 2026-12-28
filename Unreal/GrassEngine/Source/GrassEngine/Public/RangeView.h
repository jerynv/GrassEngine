#pragma once
#include <cmath>
#include <iterator>

namespace Valley::Mountain
{
struct Lookout
{
    double x,y;
    float heading;
    static constexpr float Eye=12.f,Pitch=-8.f;
};

// Metres and degrees. A fixed bearing can point straight into a neighbouring
// buttress. Try both sides of the spur before moving farther along it.
// Called only when the player requests the upper slope.
template<class Height>
Lookout shoulder(double peakX,double peakY,Height height)
{
    constexpr double Rad=.017453292519943295;
    const double axis=std::atan2(peakY,peakX);
    const double sight=std::tan(Lookout::Pitch*Rad);
    constexpr double Steps[]={10.,26.,58.,120.,250.,500.,900.,1400.,2200.,3500.,5500.};
    Lookout best{peakX*.87,peakY*.87,float(axis/Rad+109)};
    int bestScore=-1;
    for(double fraction:{.87,.905,.83,.94,.78,.96})
    {
        const double x=peakX*fraction,y=peakY*fraction;
        float ground;
        if(!height(x,y,ground)) continue;
        for(int turn:{109,-109,142,-142,180,78,-78})
        {
            const double yaw=axis+turn*Rad;
            int score=0;
            // Test the sight line and two flanks. Beyond the foreground
            // look just above horizontal for a break in the skyline.
            for(int side:{0,-21,21})
            {
                const double dx=std::cos(yaw+side*Rad),dy=std::sin(yaw+side*Rad);
                for(double distance:Steps)
                {
                    float z;
                    const double slope=distance>900 ? .045 : (side==0 ? sight : -.09);
                    if(!height(x+dx*distance,y+dy*distance,z) ||
                       z>=ground+Lookout::Eye+distance*slope) break;
                    score+=side==0?3:1;
                }
            }
            if(score>bestScore)
            {
                best={x,y,float(yaw/Rad)};
                bestScore=score;
                if(score==5*int(std::size(Steps))) return best;
            }
        }
    }
    return best;
}
}
