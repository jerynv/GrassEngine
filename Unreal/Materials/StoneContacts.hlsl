// Local metres repeat once around the 5 x 5 window. Limit the footprint
// to the three inner tile widths plus the stagger margin. Use eye distance
// for the fade so a tile change cannot move a visible ring of shadow.
float2 delta = (LocalXY - Area.xy)*Period;
float r2 = dot(delta,delta);
[branch] if (Area.z > 0 && r2 < .13)
{
    float q = dot(Eye-Pos,Eye-Pos)*.0001/(Area.z*Area.z);
    float contact = Texture2DSampleLevel(Shade,ShadeSampler,LocalXY*Period,0).r;
    return Base*(1-.63*contact*(1-smoothstep(.21,.70,q))*(1-smoothstep(.12,.13,r2)));
}
return Base;
