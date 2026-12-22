#include "plug_visibility.hpp"
#include "flex_cable.hpp"
#include <limits>
namespace {
std::vector<CableObstacle> opaque;
double refreshed=-10000.0;
bool facesBlock(Vector3 from,Vector3 to,float tolerance,const std::vector<CableObstacle>& boxes){
    const Vector3 delta=vsub(to,from);const float distance=vlen(delta);
    if(distance<=tolerance)return false;
    const Ray ray{from,vmul(delta,1.f/distance)};
    for(const auto& o:boxes){
        const auto& b=o.bounds;
        if(std::max(from.x,to.x)<b.x0||std::min(from.x,to.x)>b.x1||
           std::max(from.z,to.z)<b.z0||std::min(from.z,to.z)>b.z1||
           std::max(from.y,to.y)<o.bottomY||std::min(from.y,to.y)>o.topY)continue;
        const auto hit=GetRayCollisionBox(ray,{{b.x0,o.bottomY,b.z0},{b.x1,o.topY,b.z1}});
        if(hit.hit&&hit.distance>0.f && hit.distance<distance-tolerance)return true;
    }
    return false;
}
}
void resetPlugVisibility(){refreshed=-10000.;opaque.clear();}
bool plugSightBlocked(Vector3 eye,Vector3 contact,float tolerance){
    if(refreshed!=gTime){
        worldCableObstacles(opaque);
        std::vector<CableSupport> top;worldCableSupports(top);
        // A tabletop is a thin board, not the entire empty volume beneath it.
        for(const auto& s:top)if(s.topY>.25f)opaque.push_back({s.bounds,s.topY-.025f,s.topY});
        refreshed=gTime;
    }
    return facesBlock(eye,contact,tolerance,opaque);
}
int plugVisibilityTests(){
    int errs=0;auto check=[&](bool ok,const char* s){std::printf("%s plug visibility: %s\n",ok?"PASS":"FAIL",s);if(!ok)++errs;};
    std::vector<CableObstacle> b={{{-1,-1,1,1},.75f,.79f}};
    check(facesBlock({0,1.65f,0},{.4f,.12f,0},.027f,b),"socket under opaque tabletop is not clickable through its top");
    check(!facesBlock({1.8f,.42f,0},{.4f,.12f,0},.027f,b),"view from the side can see the same undesk socket");
    b={{{-.13f,-.245f,.13f,.245f},.80f,1.32f}};
    check(facesBlock({0,1.1f,-1},{0,1.12f,.24f},.027f,b),"through-case ray to rear connector is blocked");
    check(!facesBlock({0,1.1f,1},{0,1.12f,.24f},.027f,b),"seated recessed jack remains reachable on its visible side");
    return errs;
}
