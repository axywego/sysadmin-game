#include "assets3d.hpp"
#include "flex_cable.hpp"
#include "render.hpp"
#include <rlgl.h>
#include <array>
#include <unordered_map>
#include <limits>

namespace {
Vector3 cross(Vector3 a,Vector3 b) {
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
Vector3 unit(Vector3 a,Vector3 fallback={0,0,1}) {
    const float l=vlen(a);
    return l>1e-6f?vmul(a,1.f/l):fallback;
}
float radius(FlexCableKind kind) {
    switch(kind) {
        case FlexCableKind::AC:return .009f;
        case FlexCableKind::HDMI:return .007f;
        case FlexCableKind::Ethernet:return .007f;
        default:return .004f;
    }
}
float plugLength(FlexCableKind kind) {
    switch(kind) {
        case FlexCableKind::AC:return .080f;
        case FlexCableKind::HDMI:return .062f;
        case FlexCableKind::Ethernet:return .048f;
        default:return .022f;
    }
}
void push(std::vector<Vector3>& points,Vector3 v) {
    if(points.empty()||vlen(vsub(v,points.back()))>.001f)points.push_back(v);
}
Vector3 lerp3(Vector3 a,Vector3 b,float t) { return vadd(vmul(a,1-t),vmul(b,t)); }
// Rounded corners with bounded convex interpolation (Catmull-Rom overshoot
// can send sleeves through hardware or below a surface).
std::vector<Vector3> roundPath(const std::vector<Vector3>& p,float bend,float minY) {
    std::vector<Vector3> result;
    result.reserve(p.size()*4);
    if(p.size()<2)return p;
    auto emit=[&](Vector3 q) { q.y=std::max(minY,q.y);push(result,q); };
    emit(p.front());
    for(size_t i=1;i+1<p.size();++i) {
        Vector3 va=vsub(p[i-1],p[i]),vb=vsub(p[i+1],p[i]);
        const float la=vlen(va),lb=vlen(vb);
        if(la<.002f||lb<.002f)continue;
        float r=std::min(bend,std::min(la,lb)*.36f);
        const Vector3 pre=vadd(p[i],vmul(va,r/la)),post=vadd(p[i],vmul(vb,r/lb));
        emit(pre);
        for(int k=1;k<=3;++k) {
            const float t=k/3.f,u=1-t;
            emit(vadd(vadd(vmul(pre,u*u),vmul(p[i],2*u*t)),vmul(post,t*t)));
        }
    }
    emit(p.back());
    return result;
}
Color material(FlexCableKind kind,Color id) {
    if(kind==FlexCableKind::AC)return {43,42,42,255};
    if(kind==FlexCableKind::HDMI)return {34,37,43,255};
    if(kind==FlexCableKind::Ethernet) {
        auto soft=[](int v){return (unsigned char)(20+v*.39f);};
        return {soft(id.r),soft(id.g),soft(id.b),255};
    }
    auto soft=[](int v){return (unsigned char)(20+v*.59f);};
    return {soft(id.r),soft(id.g),soft(id.b),255};
}
void plug(Vector3 center,Vector3 normal,FlexCableKind kind,Color col,bool applianceEnd=false) {
    normal=unit(normal);
    float width=.046f,height=.026f,len=plugLength(kind);
    if(kind==FlexCableKind::AC){width=.056f;height=.039f;}
    if(kind==FlexCableKind::Ethernet){width=.022f;height=.024f;}
    if(kind==FlexCableKind::Internal){width=.025f;height=.016f;}
    const float angle=acosf(clampf(normal.z,-1,1))*180.f/PI;
    Vector3 axis=cross({0,0,1},normal);
    if(vlen(axis)<1e-5f)axis={0,1,0};else axis=unit(axis);
    rlPushMatrix();
    rlTranslatef(center.x,center.y,center.z);
    if(angle>.001f)rlRotatef(angle,axis.x,axis.y,axis.z);
    if(kind!=FlexCableKind::Internal) {
        const char* asset=kind==FlexCableKind::AC?(applianceEnd?"plug_iec":"plug_ac"):kind==FlexCableKind::HDMI?"plug_hdmi":"plug_eth";
        // Authored contacts face -Z. Recess the metal mating face into the
        // physical jack; the rubber tail reaches exactly the start of the sleeve.
        float depth=len*1.30f;
        if(drawAsset3D(asset,{0,0,len-depth*.5f},{width,height,depth})){
            rlPopMatrix();return;
        }
    }
    // Metallic inset only at mating edge; molded dark body, narrower neck,
    // restrained triangular-light highlight and ribbed strain relief.
    const Color metal{116,120,125,255};
    const Color shell=kind==FlexCableKind::Ethernet ? col : Color{49,51,54,255};
    DrawCube({0,0,len*.11f},width*.80f,height*.62f,len*.22f,metal);
    DrawCube({0,0,len*.38f},width,height,len*.45f,shell);
    DrawCube({0,0,len*.65f},width*.77f,height*.77f,len*.18f,Shade(shell,.84f));
    DrawCylinderEx({0,0,len*.70f},{0,0,len*.96f},height*.31f,radius(kind)*1.15f,6,Shade(shell,.65f));
    if(kind==FlexCableKind::Ethernet)
        DrawCube({0,height*.55f,len*.33f},width*.60f,.004f,len*.30f,Shade(shell,1.30f));
    rlPopMatrix();
}
}
namespace {
constexpr float clearance=.018f;
constexpr float surfaceSkin=.003f;
float flatDist(Vector3 a,Vector3 b) {
    return sqrtf((a.x-b.x)*(a.x-b.x)+(a.z-b.z)*(a.z-b.z));
}
bool inside(Vector3 p,const AABB2& b,float eps=0.f) {
    return p.x>=b.x0-eps&&p.x<=b.x1+eps&&p.z>=b.z0-eps&&p.z<=b.z1+eps;
}
Vector3 boundPoint(Vector3 p,const AABB2& b,float margin=0.f) {
    const float xlo=b.x0+margin,xhi=b.x1-margin,zlo=b.z0+margin,zhi=b.z1-margin;
    p.x=xlo>xhi?(b.x0+b.x1)*.5f:clampf(p.x,xlo,xhi);
    p.z=zlo>zhi?(b.z0+b.z1)*.5f:clampf(p.z,zlo,zhi);
    return p;
}
AABB2 expand(AABB2 b,float d) { return {b.x0-d,b.z0-d,b.x1+d,b.z1+d}; }
bool proper(AABB2 b) {return b.x1-b.x0>.015f&&b.z1-b.z0>.015f;}
bool overlaps(AABB2 a,AABB2 b) {
    return a.x0<b.x1&&a.x1>b.x0&&a.z0<b.z1&&a.z1>b.z0;
}
// Strict interior clipping; paths may touch expanded obstacle corner nodes.
bool crossesInterior(Vector3 a,Vector3 b,AABB2 box) {
    const float e=.0007f;
    box=expand(box,-e);
    if(!proper(box))return false;
    float t0=0.f,t1=1.f;
    auto clip=[&](float origin,float delta,float lo,float hi) {
        if(fabsf(delta)<1e-8f)return origin>lo&&origin<hi;
        float p=(lo-origin)/delta,q=(hi-origin)/delta;
        if(p>q)std::swap(p,q);
        t0=std::max(t0,p);t1=std::min(t1,q);
        return t0<t1;
    };
    return clip(a.x,b.x-a.x,box.x0,box.x1)&&clip(a.z,b.z-a.z,box.z0,box.z1)&&t1-t0>.0001f;
}
std::vector<AABB2> obstaclesOn(float y,const AABB2& area,float r,
                               const std::vector<CableObstacle>& obstacles) {
    std::vector<AABB2> result;
    for(const auto& item:obstacles) {
        if(item.bottomY>y+r+.004f||item.topY<=y-r+.002f)continue;
        const auto box=expand(item.bounds,r+clearance);
        if(proper(box)&&overlaps(box,area))result.push_back(box);
    }
    return result;
}
bool clearSegment(Vector3 a,Vector3 b,const std::vector<AABB2>& obstacles) {
    for(const auto& q:obstacles)if(crossesInterior(a,b,q))return false;
    return true;
}
bool insideAny(Vector3 p,const std::vector<AABB2>& bs) {
    for(auto b:bs)if(inside(p,expand(b,-.001f)))return true;
    return false;
}
Vector3 outsideObstacle(Vector3 p,const AABB2& area,const std::vector<AABB2>& blocks) {
    // Landing point at/inside an equipment footprint must be pushed just
    // outside its nearest edge; the lead remains short because the physical
    // jack belongs on the appliance face.
    for(int pass=0;pass<4;++pass) {
        bool changed=false;
        for(auto b:blocks)if(inside(p,expand(b,-.001f))) {
            const Vector3 options[]={{b.x0-.002f,p.y,p.z},{b.x1+.002f,p.y,p.z},
                                     {p.x,p.y,b.z0-.002f},{p.x,p.y,b.z1+.002f}};
            Vector3 best=p;float dist=1e9f;
            for(auto q:options)if(inside(q,area)&&flatDist(p,q)<dist&&!insideAny(q,blocks)) {
                best=q;dist=flatDist(p,q);
            }
            if(dist<1e8f){p=best;changed=true;}
        }
        if(!changed)break;
    }
    return p;
}
// Shortest visible polygonal path around the actual equipment footprint
// corners. Every edge stays on the same support plane; no sag arc.
std::vector<Vector3> onSurface(Vector3 a,Vector3 b,float y,const AABB2& area,
                              const std::vector<AABB2>& fullBlocks) {
    a.y=b.y=y;
    if(flatDist(a,b)<.001f)return {a};
    if(clearSegment(a,b,fullBlocks))return {a,b};
    // Limit expensive corner graph to the obstacles nearest the intended
    // segment. The complete obstacle list is still used for edge validation.
    std::vector<AABB2> graphBlocks=fullBlocks;
    std::stable_sort(graphBlocks.begin(),graphBlocks.end(),[&](AABB2 x,AABB2 z){
        auto score=[&](AABB2 q) {
            Vector3 p{(q.x0+q.x1)*.5f,y,(q.z0+q.z1)*.5f};
            return flatDist(a,p)+flatDist(p,b);
        };
        return score(x)<score(z);
    });
    if(graphBlocks.size()>28)graphBlocks.resize(28);
    std::vector<Vector3> points{a,b};
    for(auto q:graphBlocks) {
        for(float x:{q.x0,q.x1})for(float z:{q.z0,q.z1}) {
            Vector3 p{x,y,z};
            if(inside(p,area)&&!insideAny(p,fullBlocks))push(points,p);
        }
    }
    const size_t n=points.size();
    std::vector<float> dist(n,1e9f);
    std::vector<int> prev(n,-1);
    std::vector<bool> used(n,false);dist[0]=0;
    for(size_t step=0;step<n;++step) {
        size_t u=n;float best=1e9f;
        for(size_t i=0;i<n;++i)if(!used[i]&&dist[i]<best){u=i;best=dist[i];}
        if(u==n||u==1)break;
        used[u]=true;
        for(size_t v=0;v<n;++v)if(!used[v]&&v!=u) {
            const float d=best+flatDist(points[u],points[v]);
            if(d+1e-5f<dist[v]&&clearSegment(points[u],points[v],fullBlocks)) {
                dist[v]=d;prev[v]=(int)u;
            }
        }
    }
    if(prev[1]<0)return {}; // physically blocked, don't invent a floating connection
    std::vector<Vector3> path;
    for(int i=1;i>=0;i=prev[i]) {path.push_back(points[i]);if(i==0)break;}
    std::reverse(path.begin(),path.end());
    return path;
}
void append(std::vector<Vector3>& dst,const std::vector<Vector3>& src) {
    for(auto p:src)push(dst,p);
}
struct Landing {
    Vector3 tail{},lead{},drop{};
    int surface=-1;
    float surfaceY=0;
};
Landing landing(Vector3 socket,Vector3 normal,Vector3 other,float plug,float r,float floorY,
                const std::vector<CableSupport>& supports,const std::vector<CableObstacle>& obstacles) {
    Landing l;
    l.tail=vadd(socket,vmul(normal,plug));
    l.lead=vadd(l.tail,vmul(normal,.030f));
    // Up-facing floor outlets need a small side offset to leave the plug
    // without folding back through it as the cable descends.
    if(normal.y>.65f) {
        Vector3 flat=unit({other.x-l.lead.x,0,other.z-l.lead.z},{1,0,0});
        l.lead=vadd(l.lead,vmul(flat,.040f));
    }
    float highest=floorY-.001f;
    for(int i=0;i<(int)supports.size();++i) {
        const auto& s=supports[i];
        if(s.overlay||!proper(s.bounds)||s.topY>l.lead.y-.004f||s.topY<highest||s.topY<=floorY+.001f)continue;
        // Exact lead footprint chooses the support actually under the socket;
        // a lead just over a tabletop edge may still land on its lip.
        if(!inside(l.lead,s.bounds,.075f)||!inside(socket,s.bounds,.12f)||
            l.lead.y-s.topY>1.0f) continue;
        highest=s.topY;l.surface=i;
    }
    AABB2 area=l.surface>=0?supports[l.surface].bounds:AABB2{-ROOM_HX+.02f,-ROOM_HZ+.02f,ROOM_HX-.02f,ROOM_HZ-.02f};
    l.surfaceY=(l.surface>=0?supports[l.surface].topY:floorY)+r+.003f;
    l.drop=boundPoint({l.lead.x,l.surfaceY,l.lead.z},area,r+.005f);
    auto blocks=obstaclesOn(l.surfaceY,area,r,obstacles);
    l.drop=outsideObstacle(l.drop,area,blocks);
    return l;
}
struct Egress { bool ok=false; std::vector<Vector3> top; Vector3 floor{}; };
Egress descend(const Landing& l,Vector3 dest,float floorY,float r,
               const std::vector<CableSupport>& supports,const std::vector<CableObstacle>& obstacles) {
    if(l.surface<0)return {true,{l.drop},l.drop};
    const auto& support=supports[l.surface];
    const AABB2 box=support.bounds;
    const auto blocks=obstaclesOn(l.surfaceY,box,r,obstacles);
    // Evaluate the four actual edges. Shortest feasible top run plus a small
    // preference for the side facing destination, never a generic projection.
    const float z=clampf(l.drop.z,box.z0+.02f,box.z1-.02f);
    const float x=clampf(l.drop.x,box.x0+.02f,box.x1-.02f);
    struct Choice {Vector3 lip,out;};
    const float pad=r+.025f;
    const Choice edges[]={
        {{box.x0,l.surfaceY,z},{box.x0-pad,l.surfaceY,z}},
        {{box.x1,l.surfaceY,z},{box.x1+pad,l.surfaceY,z}},
        {{x,l.surfaceY,box.z0},{x,l.surfaceY,box.z0-pad}},
        {{x,l.surfaceY,box.z1},{x,l.surfaceY,box.z1+pad}}
    };
    Egress best;float cost=1e9f;
    const AABB2 room{-ROOM_HX+.012f,-ROOM_HZ+.012f,ROOM_HX-.012f,ROOM_HZ-.012f};
    const auto floorBlocks=obstaclesOn(floorY+r+.003f,room,r,obstacles);
    for(const auto& edge:edges) {
        if(!inside(edge.out,room)||insideAny(edge.out,floorBlocks))continue;
        auto path=onSurface(l.drop,edge.lip,l.surfaceY,box,blocks);
        if(path.empty()||insideAny(edge.lip,blocks))continue;
        float c=0;for(size_t i=1;i<path.size();++i)c+=flatDist(path[i-1],path[i]);
        c+=.09f*flatDist(edge.out,dest);
        if(c>=cost)continue;
        cost=c;best.ok=true;best.top=std::move(path);
        push(best.top,edge.out);
        best.floor={edge.out.x,floorY+r+.003f,edge.out.z};
        push(best.top,best.floor);
    }
    if(!best.ok) {
        // If a fully packed desktop provides no clear access, keep the cord
        // attached and on the surface rather than hiding a live connection.
        // Clipping into a crowded footprint is possible only in this fallback.
        float nearest=1e9f;
        for(const auto& edge:edges)if(inside(edge.out,room)) {
            const float c=flatDist(l.drop,edge.lip);
            if(c<nearest){nearest=c;best.ok=true;best.top={l.drop,edge.lip,edge.out};
                best.floor={edge.out.x,floorY+r+.003f,edge.out.z};push(best.top,best.floor);}
        }
    }
    return best;
}
// A textile runner/mat is a measured thin raised layer on a support, not
// a separate island. Add bounded physical ramps before its edge and run
// flush across the actual textile surface rather than hiding inside it.
bool segmentInterval(Vector3 a,Vector3 b,AABB2 box,float& lo,float& hi) {
    lo=0;hi=1;
    auto axis=[&](float v,float d,float mn,float mx) {
        if(fabsf(d)<1e-8f)return v>=mn&&v<=mx;
        float x=(mn-v)/d,y=(mx-v)/d;if(x>y)std::swap(x,y);
        lo=std::max(lo,x);hi=std::min(hi,y);return lo<=hi;
    };
    return axis(a.x,b.x-a.x,box.x0,box.x1)&&axis(a.z,b.z-a.z,box.z0,box.z1);
}
std::vector<Vector3> applyRaisedLayers(const std::vector<Vector3>& path,float r,const std::vector<CableSupport>& supports) {
    if(path.size()<2)return path;
    std::vector<CableSupport> layers;
    for(const auto& support:supports)if(support.overlay)layers.push_back(support);
    if(layers.empty())return path;
    constexpr float ramp=.027f;
    const float plateauPad=r+.017f; // plateau extends beyond lip, rounding cannot hit fabric
    auto lift=[&](Vector3 p) {
        const float initialY=p.y;
        for(const auto& layer:layers) {
            const float top=layer.topY+r+surfaceSkin;
            if(initialY>=top||top-initialY>.055f)continue;
            const AABB2 box=expand(layer.bounds,plateauPad);
            const float dx=std::max({box.x0-p.x,0.f,p.x-box.x1});
            const float dz=std::max({box.z0-p.z,0.f,p.z-box.z1});
            const float weight=clampf(1.f-std::max(dx,dz)/ramp,0,1);
            p.y=std::max(p.y,initialY+(top-initialY)*weight);
        }
        return p;
    };
    std::vector<Vector3> out;out.reserve(path.size()+layers.size()*6);
    push(out,path.front());
    for(size_t i=1;i<path.size();++i) {
        const Vector3 a=path[i-1],b=path[i];
        std::vector<float> stations{1.f};
        if(flatDist(a,b)>.001f) {
            for(const auto& layer:layers) {
                const float top=layer.topY+r+surfaceSkin;
                // Horizontal surface runs crossing raised relief only. For a
                // vertical drop the landing point is lifted below, too.
                if(std::min(a.y,b.y)>top||std::max(a.y,b.y)<top-.055f)continue;
                for(float pad:{plateauPad+ramp,plateauPad}) {
                    float lo=0,hi=0;
                    if(segmentInterval(a,b,expand(layer.bounds,pad),lo,hi)) {
                        if(lo>0&&lo<1)stations.push_back(lo);
                        if(hi>0&&hi<1)stations.push_back(hi);
                    }
                }
            }
        }
        std::sort(stations.begin(),stations.end());
        for(float t:stations) {
            Vector3 p=vadd(a,vmul(vsub(b,a),t));
            if(i+1!=path.size()||t<.99999f) p=lift(p);
            push(out,p);
        }
    }
    return out;
}
struct SceneGeometry {
    double frame=-1;
    std::vector<CableSupport> supports;
    std::vector<CableObstacle> obstacles;
};
SceneGeometry geometry;
using RouteKey=std::array<int,16>;
struct RouteHash {
    size_t operator()(const RouteKey& a) const {
        size_t h=1469598103934665603ull;
        for(int x:a){h^=static_cast<unsigned>(x);h*=1099511628211ull;}
        return h;
    }
};
std::unordered_map<RouteKey,std::vector<Vector3>,RouteHash> cache;
bool equalBounds(AABB2 a,AABB2 b) {
    return a.x0==b.x0&&a.x1==b.x1&&a.z0==b.z0&&a.z1==b.z1;
}
void refreshGeometry() {
    if(geometry.frame==gTime && !geometry.supports.empty())return;
    std::vector<CableSupport> s;std::vector<CableObstacle> o;
    worldCableSupports(s);worldCableObstacles(o);
    bool different=s.size()!=geometry.supports.size()||o.size()!=geometry.obstacles.size();
    for(size_t i=0;!different&&i<s.size();++i)
        different=s[i].topY!=geometry.supports[i].topY||s[i].overlay!=geometry.supports[i].overlay||!equalBounds(s[i].bounds,geometry.supports[i].bounds);
    for(size_t i=0;!different&&i<o.size();++i)
        different=o[i].bottomY!=geometry.obstacles[i].bottomY||o[i].topY!=geometry.obstacles[i].topY||
                  !equalBounds(o[i].bounds,geometry.obstacles[i].bounds);
    if(different){geometry.supports=std::move(s);geometry.obstacles=std::move(o);cache.clear();}
    geometry.frame=gTime;
}
RouteKey routeKey(Vector3 a,Vector3 na,Vector3 b,Vector3 nb,FlexCableKind kind,float supportY,bool plugs) {
    auto q=[](float v){return (int)std::lround(v*10000.f);};
    return {q(a.x),q(a.y),q(a.z),q(na.x),q(na.y),q(na.z),q(b.x),q(b.y),q(b.z),q(nb.x),q(nb.y),q(nb.z),
            static_cast<int>(kind),q(supportY),plugs?1:0,0};
}
}
std::vector<Vector3> planFlexCablePath(Vector3 a,Vector3 na,Vector3 b,Vector3 nb,
                                      FlexCableKind kind,const std::vector<CableSupport>& supports,
                                      const std::vector<CableObstacle>& obstacles,float supportY,bool plugs) {
    const float r=radius(kind),distance=vlen(vsub(b,a));
    if(distance<.002f)return {};
    na=unit(na,unit(vsub(b,a)));nb=unit(nb,unit(vsub(a,b)));
    const float plug=plugs?plugLength(kind):0.f;
    if(kind==FlexCableKind::Internal) {
        const Vector3 tailA=vadd(a,vmul(na,plug)),tailB=vadd(b,vmul(nb,plug));
        const Vector3 leadA=vadd(tailA,vmul(na,.020f)),leadB=vadd(tailB,vmul(nb,.020f));
        Vector3 mid=vmul(vadd(leadA,leadB),.5f);
        mid.y=std::max(supportY+r+.002f,mid.y-.013f);
        return roundPath({tailA,leadA,mid,leadB,tailB},.021f,std::min(supportY+r+.002f,std::min(tailA.y,tailB.y)));
    }
    const Landing l=landing(a,na,b,plug,r,supportY,supports,obstacles);
    const Landing m=landing(b,nb,a,plug,r,supportY,supports,obstacles);
    std::vector<Vector3> control;
    control.reserve(32);
    // Preserve the exact inserted plug-tail position and short outward lead;
    // a floor-facing cable may bend sideways only after departing its normal.
    push(control,l.tail);push(control,vadd(l.tail,vmul(na,.030f)));push(control,l.lead);push(control,l.drop);
    bool same=false;
    if(l.surface==m.surface) {
        const AABB2 area=l.surface>=0?supports[l.surface].bounds:AABB2{-ROOM_HX+.02f,-ROOM_HZ+.02f,ROOM_HX-.02f,ROOM_HZ-.02f};
        const auto path=onSurface(l.drop,m.drop,l.surfaceY,area,obstaclesOn(l.surfaceY,area,r,obstacles));
        if(!path.empty()){append(control,path);same=true;}
    }
    if(!same) {
        const auto e=descend(l,m.drop,supportY,r,supports,obstacles);
        const auto f=descend(m,l.drop,supportY,r,supports,obstacles);
        // A physically connected line must remain visible even if a densely
        // packed support has no graph egress. Fall back to the nearest
        // actual support lip (never an aerial shortcut).
        auto escape=[&](const Landing& land,const Egress& existing) {
            if(existing.ok)return existing;
            Egress result;
            if(land.surface<0)return Egress{true,{land.drop},land.drop};
            const auto box=supports[land.surface].bounds;
            const Vector3 choices[]={{box.x0,land.surfaceY,land.drop.z},{box.x1,land.surfaceY,land.drop.z},
                                     {land.drop.x,land.surfaceY,box.z0},{land.drop.x,land.surfaceY,box.z1}};
            float cost=1e9f;
            for(auto lip:choices){
                const float d=flatDist(lip,land.drop);
                if(d<cost){cost=d;result.ok=true;result.top={land.drop,lip};
                    result.floor={lip.x,supportY+r+surfaceSkin,lip.z};push(result.top,result.floor);}
            }
            return result;
        };
        const Egress ea=escape(l,e),fb=escape(m,f);
        const AABB2 room{-ROOM_HX+.012f,-ROOM_HZ+.012f,ROOM_HX-.012f,ROOM_HZ-.012f};
        const float y=supportY+r+.003f;
        auto blocks=obstaclesOn(y,room,r,obstacles);
        auto floorPath=onSurface(ea.floor,fb.floor,y,room,blocks);
        if(floorPath.empty())floorPath={ea.floor,fb.floor}; // packed floor: retain grounded visible connection
        append(control,ea.top);append(control,floorPath);
        auto reverse=fb.top;std::reverse(reverse.begin(),reverse.end());append(control,reverse);
    }
    push(control,m.drop);push(control,m.lead);push(control,vadd(m.tail,vmul(nb,.030f)));push(control,m.tail);
    // Millimetre cable bend, preserving support edges and horizontal route
    // elevations. Convex rounded corners cannot arc through thick supports.
    return roundPath(applyRaisedLayers(control,r,supports),.014f,
                     std::min(supportY+r+.002f,std::min(l.tail.y,m.tail.y)));
}
std::vector<Vector3> buildFlexCablePath(Vector3 a,Vector3 na,Vector3 b,Vector3 nb,
                                       FlexCableKind kind,float supportY,bool plugs) {
    if(kind==FlexCableKind::Internal)
        return planFlexCablePath(a,na,b,nb,kind,{}, {},supportY,plugs);
    refreshGeometry();
    return planFlexCablePath(a,na,b,nb,kind,geometry.supports,geometry.obstacles,supportY,plugs);
}
namespace {
constexpr int tubeSides=8;
struct TubeRing { std::array<Vector3,tubeSides> pos,normal; };
std::vector<TubeRing> makeRings(const std::vector<Vector3>& path,float r) {
    constexpr int sides=tubeSides;
    constexpr float h=.707106781f;
    constexpr float cosines[sides]={1,h,0,-h,-1,-h,0,h};
    constexpr float sines[sides]={0,h,1,h,0,-h,-1,-h};
    // Consecutive rings share a transported orthogonal frame. Unlike a series
    // of cylinders this has no cap seams, exploding intersections or gaps.
    std::vector<TubeRing> rings(path.size());
    Vector3 prior{};
    for(size_t i=0;i<path.size();++i) {
        const Vector3 t=unit(vsub(path[std::min(i+1,path.size()-1)],path[i?i-1:0]));
        Vector3 x=i? vsub(prior,vmul(t,vdot(prior,t))) : cross(t,{0,1,0});
        if(vlen(x)<1e-5f)x=cross(t,{1,0,0});
        x=unit(x,{0,0,1});prior=x;
        const Vector3 y=unit(cross(t,x));
        for(int j=0;j<sides;++j) {
            rings[i].normal[j]=vadd(vmul(x,cosines[j]),vmul(y,sines[j]));
            rings[i].pos[j]=vadd(path[i],vmul(rings[i].normal[j],r));
        }
    }
    return rings;
}
template<class F> void visitTubeFaces(size_t base,size_t end,F&& face) {
    for(size_t i=base;i<end;++i)
        for(int j=0;j<tubeSides;++j) {
            const int k=(j+1)%tubeSides;
            face(i,j,i,k,i+1,k);
            face(i,j,i+1,k,i+1,j);
        }
}
void drawTube(const std::vector<Vector3>& path,FlexCableKind kind,Color id) {
    if(path.size()<2)return;
    const Color col=material(kind,id);
    const auto rings=makeRings(path,radius(kind));
    constexpr int sides=tubeSides;
    ++gRenderWork.cables;
    gRenderWork.baselineTriangles+=18*8*4;
    gRenderWork.submittedTriangles+=2*sides*(rings.size()-1);
    auto vertex=[&](size_t i,int j) {
        const auto v=rings[i].pos[j],n=rings[i].normal[j];
        const float light=.76f+.24f*std::max(0.f,vdot(n,unit({-.35f,.85f,.25f})));
        const Color shaded=Shade(col,light);
        rlColor4ub(shaded.r,shaded.g,shaded.b,shaded.a);
        rlNormal3f(n.x,n.y,n.z);rlVertex3f(v.x,v.y,v.z);
    };
    for(size_t base=0;base+1<rings.size();base+=64) {
        const size_t end=std::min(base+64,rings.size()-1);
        rlCheckRenderBatchLimit((int)((end-base)*sides*6));
        rlSetTexture(0);rlBegin(RL_TRIANGLES);
        visitTubeFaces(base,end,[&](size_t i,int j,size_t k,int l,size_t m,int n){
            vertex(i,j);vertex(k,l);vertex(m,n);
        });
        rlEnd();
    }
}
}
float flexCableRadius(FlexCableKind kind) { return radius(kind); }
void drawFlexCableWaypoints(const std::vector<Vector3>& waypoints,FlexCableKind kind,Color col,float supportY) {
    if(waypoints.size()<2)return;
    const float minY=std::min(supportY+radius(kind)+.002f,std::min(waypoints.front().y,waypoints.back().y));
    drawTube(roundPath(waypoints,.014f,minY),kind,col);
}

void drawFlexCable(Vector3 a,Vector3 na,Vector3 b,Vector3 nb,FlexCableKind kind,Color id,
                   float supportY,bool plugs) {
    std::vector<Vector3> temporary;
    const std::vector<Vector3>* cached=nullptr;
    if(kind==FlexCableKind::Internal) {
        temporary=planFlexCablePath(a,na,b,nb,kind,{}, {},supportY,plugs);
        cached=&temporary;
    } else {
        refreshGeometry();
        if(cache.size()>1200)cache.clear();
        const auto key=routeKey(a,na,b,nb,kind,supportY,plugs);
        auto it=cache.find(key);
        if(it==cache.end())it=cache.emplace(key,planFlexCablePath(a,na,b,nb,kind,geometry.supports,geometry.obstacles,supportY,plugs)).first;
        cached=&it->second;
    }
    const auto& path=*cached;
    if(path.size()<2)return;
    drawTube(path,kind,id);
    if(plugs){const auto col=material(kind,id);plug(a,na,kind,col);plug(b,nb,kind,col,kind==FlexCableKind::AC);}
}
int flexCableTests() {
    int errors=0;
    auto check=[&](bool ok,const char* text) {
        printf("%s flex cable: %s\n",ok?"PASS":"FAIL",text);
        if(!ok)++errors;
    };
    auto safe=[](const std::vector<Vector3>& p,float y) {
        return p.size()>2&&std::all_of(p.begin(),p.end(),[&](Vector3 q){
            return std::isfinite(q.x)&&std::isfinite(q.y)&&std::isfinite(q.z)&&q.y>=y;
        });
    };
    auto along=[](Vector3 d,Vector3 n){return vdot(unit(d),unit(n))>.98f;};
    auto noFloating=[](const std::vector<Vector3>& p,const std::vector<float>& levels) {
        for(size_t i=1;i<p.size();++i) {
            // Long horizontal spans must be supported. Plug tails and
            // centimetre bend transitions do not count as hanging mains.
            if(flatDist(p[i-1],p[i])<.060f)continue;
            bool ok=false;
            for(float y:levels)if(fabsf(p[i-1].y-y)<.018f&&fabsf(p[i].y-y)<.018f)ok=true;
            if(!ok)return false;
        }
        return p.size()>2;
    };
    const Vector3 a{0,1.2f,0},b{2,1.1f,0};
    const Vector3 na{0,0,1},nb{0,0,-1};
    const std::vector<CableSupport> desk={{{-1,-.60f,3,.60f},.80f}};
    const auto hdmi=planFlexCablePath(a,na,b,nb,FlexCableKind::HDMI,desk,{});
    check(safe(hdmi,.80f)&&noFloating(hdmi,{.8085f}),"same tabletop HDMI is supported rather than suspended");
    check(hdmi.size()>3&&along(vsub(hdmi[1],hdmi[0]),na)&&along(vsub(hdmi[hdmi.size()-2],hdmi.back()),nb),
          "both plug tails depart outward along actual normals");
    check(hdmi.size()>2&&vlen(vsub(hdmi.front(),vadd(a,vmul(na,.062f))))<.001f&&
          vlen(vsub(hdmi.back(),vadd(b,vmul(nb,.062f))))<.001f,"sleeve meets molded plug tails");
    const std::vector<CableObstacle> obstacle={{{.80f,-.22f,1.20f,.22f},.80f,1.45f}};
    const auto routed=planFlexCablePath(a,na,b,nb,FlexCableKind::HDMI,desk,obstacle);
    bool clear=safe(routed,.8f);
    for(size_t i=1;i<routed.size();++i)
        clear=clear&&!crossesInterior(routed[i-1],routed[i],obstacle[0].bounds);
    check(clear&&noFloating(routed,{.8085f})&&routed.size()>hdmi.size(),
          "desktop lead detours around equipment footprint at tabletop height");
    const std::vector<CableSupport> two={{{-3,-1,-1,1},.80f},{{1,-1,3,1},.95f}};
    const auto crossDesk=planFlexCablePath({-2,1.08f,0},na,{2,1.18f,0},nb,FlexCableKind::Ethernet,two,{});
    check(safe(crossDesk,.007f)&&noFloating(crossDesk,{.0075f,.8075f,.9575f})&&
          std::any_of(crossDesk.begin(),crossDesk.end(),[](Vector3 p){return p.y<.025f;}),
          "different desks descend to floor and climb to the real destination support");
    int edgeDrops=0;
    for(size_t i=1;i<crossDesk.size();++i) {
        if(fabsf(crossDesk[i].y-crossDesk[i-1].y)<.42f||flatDist(crossDesk[i],crossDesk[i-1])>.015f)continue;
        for(const auto& s:two) {
            const Vector3 p=crossDesk[i];
            const float edge=std::min({fabsf(p.x-s.bounds.x0),fabsf(p.x-s.bounds.x1),fabsf(p.z-s.bounds.z0),fabsf(p.z-s.bounds.z1)});
            if(edge<.055f) {++edgeDrops;break;}
        }
    }
    check(edgeDrops>=2,"vertical drops follow real support edge rather than hovering away");
    const auto ac=planFlexCablePath({0,1.0f,0},na,{.8f,.14f,-1},{0,1,0},FlexCableKind::AC,desk,{});
    check(safe(ac,.009f)&&noFloating(ac,{.010f,.810f})&&
          std::any_of(ac.begin(),ac.end(),[](Vector3 p){return p.y<.029f;}),
          "power cord drops from desk and rests flush above floor");
    // Rotated narrow desk footprint; obstacle is the actual rotated host's AABB.
    const std::vector<CableSupport> turned={{{4.45f,-1.30f,5.55f,1.30f},.84f}};
    const std::vector<CableObstacle> turnedBox={{{4.83f,-.20f,5.17f,.20f},.84f,1.4f}};
    const auto rotated=planFlexCablePath({5.0f,1.08f,-.85f},{1,0,0},{5.0f,1.10f,.85f},{-1,0,0},
                                         FlexCableKind::HDMI,turned,turnedBox);
    bool rotationClear=safe(rotated,.84f);
    for(size_t i=1;i<rotated.size();++i)
        rotationClear=rotationClear&&inside(rotated[i],turned[0].bounds,.02f)&&
                      !crossesInterior(rotated[i-1],rotated[i],turnedBox[0].bounds);
    check(rotationClear&&noFloating(rotated,{.8485f}),"positioned rotated desk keeps cable on support around rotated host");
    // Wall rack patch cable without a tabletop: vertical leads short at the
    // faces, remaining span rests on floor rather than in empty room.
    const auto wall=planFlexCablePath({0,1.43f,-5.70f},na,{2,1.43f,-5.70f},na,
                                      FlexCableKind::Ethernet,{},{});
    check(safe(wall,.007f)&&noFloating(wall,{.0075f}),"wall patch leads descend without long unsupported shoulder-height arcs");
    const auto small=planFlexCablePath({0,.91f,0},{0,1,0},{.4f,.91f,.1f},{0,1,0},
                                        FlexCableKind::Internal,{}, {},.86f,false);
    check(safe(small,.864f)&&small.size()<20,"internal harness remains above board surface");
    const std::vector<CableSupport> runner={{{-1.93f,-.29f,1.93f,2.09f},.0155f,true}};
    const auto crossing=planFlexCablePath({-3,.12f,.9f},{0,1,0},{3,.12f,.9f},{0,1,0},
                                         FlexCableKind::Ethernet,runner,{});
    const float cableR=radius(FlexCableKind::Ethernet);
    bool reliefClear=safe(crossing,cableR);
    bool onRunner=false,onBare=false;
    for(size_t i=1;i<crossing.size();++i)for(int j=0;j<=32;++j) {
        const auto p=vadd(crossing[i-1],vmul(vsub(crossing[i],crossing[i-1]),j/32.f));
        if(inside(p,runner[0].bounds)) {
            reliefClear=reliefClear&&p.y-cableR>=runner[0].topY-.0005f;
            if(fabsf(p.y-(runner[0].topY+cableR+surfaceSkin))<.003f)onRunner=true;
        } else if(p.x<-2.08f||p.x>2.08f) {
            if(fabsf(p.y-(cableR+surfaceSkin))<.003f)onBare=true;
        }
    }
    check(reliefClear&&onRunner&&onBare,"runner-crossing cable follows actual raised textile top without burying or floating");
    const std::vector<CableSupport> mat={{{-1,-1,3,1},.8f},{{.4f,-.7f,1.6f,.7f},.818f,true}};
    const auto tablet=planFlexCablePath(a,na,b,nb,FlexCableKind::HDMI,mat,{});
    bool matClear=safe(tablet,.80f);
    for(size_t i=1;i<tablet.size();++i)for(int j=0;j<=16;++j){
        const auto p=vadd(tablet[i-1],vmul(vsub(tablet[i],tablet[i-1]),j/16.f));
        if(inside(p,mat[1].bounds))matClear=matClear&&p.y-radius(FlexCableKind::HDMI)>=mat[1].topY-.0005f;
    }
    check(matClear,"desk lead climbs over measured ESD mat rather than sinking into it");
    const auto straightRings=makeRings({{0,.023f,0},{1,.023f,0},{1.4f,.08f,0}},.007f);
    bool outward=true;int faces=0;
    visitTubeFaces(0,straightRings.size()-1,[&](size_t i,int j,size_t k,int l,size_t m,int n){
        const auto p=straightRings[i].pos[j],q=straightRings[k].pos[l],r=straightRings[m].pos[n];
        const auto normal=vadd(vadd(straightRings[i].normal[j],straightRings[k].normal[l]),straightRings[m].normal[n]);
        outward=outward&&vdot(cross(vsub(q,p),vsub(r,p)),normal)>0; ++faces;
    });
    check(outward&&faces==32,"actual tube face winding is outward for floor span and raised transition");
    check(planFlexCablePath(a,na,a,nb,FlexCableKind::HDMI,desk,{}).empty(),"degenerate cable skipped");
    return errors;
}
