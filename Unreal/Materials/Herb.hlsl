// Per-vertex colour for individual sepals, ray florets, pods and fronds.
float f=Family.x;
float role=Part.x;
float t=Part.y;
float spring=saturate(1-Year);
float fall=saturate(1-abs(Year-2));
float snow=saturate(Year-2);
float3 c=lerp(float3(.027,.092,.021),float3(.153,.251,.039),Leaf.x)*(.83+.31*t);
if(f==20) c*=float3(.37,.64,.64)*(.67+.48*t);
if(f==19) c=lerp(c,float3(.287,.197,.063),.35+.41*fall+.24*snow);
if(role<1.5) c=lerp(c,float3(.225,.146,.046),fall*.59+snow*.88);
if(role>1.5 && role<2.5)
{
    float3 petal=float3(.86,.83,.68);
    if(f==13) petal=float3(.68,.024,.009);
    if(f==14) petal=lerp(float3(.076,.048,.291),float3(.314,.204,.59),Seed);
    if(f==15) petal=float3(.95,.536,.012);
    if(f==16) petal=float3(.81,.741,.544);
    if(f==17) petal=float3(.578,.048,.194);
    if(f==18) petal=float3(.151,.128,.54);
    if(f==21) petal=float3(.49,.18,.32);
    if(f==13) petal=lerp(float3(.047,.012,.011),petal,smoothstep(.11,.42,t));
    if(f==14 || f==21) petal=lerp(petal,float3(.85,.78,.61),smoothstep(1.02,1.38,Leaf.x));
    petal*=.42+.79*saturate(Leaf.x);
    c=lerp(petal*.41,petal,smoothstep(.0,.84,t));
    c=lerp(c,float3(.238,.122,.036),fall*(f==21?.07:.81));
}
if(role>2.5 && role<3.5) c=(f==13 ? float3(.028,.011,.009) : float3(.77,.363,.016))*(.41+.83*Leaf.x);
if(role>3.5 && role<4.5) c=lerp(float3(.066,.024,.007),float3(.195,.075,.021),t);
if(role>4.5) c=float3(.256,.271,.098);
c=lerp(c,float3(.56,.62,.68),snow*smoothstep(.56,.86,Leaf.x)*step(1,role));
return c*(.43+.65*Leaf.y)*(.75+.37*Seed)*(1+spring*.1);
