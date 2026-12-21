#pragma once
#include <cmath>
#include <algorithm>
namespace ChristmasSnowMath {
inline float SnowLife(float age) { return std::clamp(1.f-(age-20.f)/25.f,0.f,1.f); }
inline bool TriangleHeight(float x,float y,float ax,float ay,float az,float bx,float by,float bz,float cx,float cy,float cz,float& z) {
 const float den=(by-cy)*(ax-cx)+(cx-bx)*(ay-cy);
 if(std::fabs(den)<.001f) return false;
 const float u=((by-cy)*(x-cx)+(cx-bx)*(y-cy))/den;
 const float v=((cy-ay)*(x-cx)+(ax-cx)*(y-cy))/den;
 if(u<-.0001f || v<-.0001f || u+v>1.0001f) return false;
 z=u*az+v*bz+(1-u-v)*cz; return true;
}
inline float EdgeFade(float distance,float noise) {
 float t=std::clamp((distance-(1.5f+noise*1.2f))/5.f,0.f,1.f);
 return t*t*(3-2*t);
}
inline float SurfaceClearance(float inwardDepth) { return std::max(0.f,inwardDepth)+.3f; }
inline void TriangleWeights(float u,float v,float& a,float& b,float& c) { float r=std::sqrt(std::clamp(u,0.f,1.f)); a=1-r; b=r*(1-v); c=r*v; }
inline float Height(float density,float cap) { return cap*(1.f-std::exp(-std::max(0.f,density)*.38f)); }
inline float Deposit(float x,float y,float seed) {
 const float a=seed*2.39996f,c=std::cos(a),s=std::sin(a);
 const float u=x*c-y*s,v=x*s+y*c;
 auto lobe=[](float px,float py,float sx,float sy) { float r=1-px*px/(sx*sx)-py*py/(sy*sy); return r>0?r*r:0.f; };
 return lobe(u+.13f,v,.8f,.58f)+.65f*lobe(u-.35f,v-.2f,.55f,.6f)+.55f*lobe(u+.2f,v+.35f,.5f,.45f);
}
inline float LightPower(float litAt,float now,float delay) {
 if(litAt<0 || now<=litAt+delay) return 0;
 const float fade=std::min(1.f,(now-litAt-delay)/.65f);
 return fade*(.82f+.18f*std::sin(now*2.4f-delay*3));
}
}
