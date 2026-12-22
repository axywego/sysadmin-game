#include "assets3d.hpp"
#include "flex_cable.hpp"
#include "render.hpp"
#include <rlgl.h>
#include <array>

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
        case FlexCableKind::AC:return .007f;
        case FlexCableKind::HDMI:return .0055f;
        case FlexCableKind::Ethernet:return .0045f;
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
        auto soft=[](int v){return (unsigned char)(34+v*.45f);};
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
std::vector<Vector3> buildFlexCablePath(Vector3 a,Vector3 na,Vector3 b,Vector3 nb,
                                       FlexCableKind kind,float supportY,bool plugs) {
    const float r=radius(kind);
    const float distance=vlen(vsub(b,a));
    if(distance<.002f)return {};
    na=unit(na,unit(vsub(b,a)));
    nb=unit(nb,unit(vsub(a,b)));
    const float length=plugs?plugLength(kind):0.f;
    const Vector3 start=vadd(a,vmul(na,length)),finish=vadd(b,vmul(nb,length));
    std::vector<Vector3> control;
    control.reserve(15);
    push(control,start);
    // The departure always follows the exact socket normal; clearance helps
    // external leads route over the edge rather than back into the chassis.
    const bool internal=kind==FlexCableKind::Internal;
    const bool floorRun=kind==FlexCableKind::AC || (kind==FlexCableKind::Ethernet&&distance>2.2f);
    const float depart=internal ? .025f : std::min(.15f,std::max(.04f,distance*.15f));
    const Vector3 s1=vadd(start,vmul(na,depart)),e1=vadd(finish,vmul(nb,depart));
    push(control,s1);
    float minY=supportY+r+.002f;
    if(floorRun) {
        Vector3 horizontal=unit({finish.x-start.x,0,finish.z-start.z},{1,0,0});
        Vector3 side{-horizontal.z,0,horizontal.x};
        auto clear=[&](Vector3 p,Vector3 n,Vector3 toward) {
            Vector3 flat{n.x,0,n.z};
            if(vlen(flat)>.45f) {
                // Approximate normal clearance beyond nearby tabletop/face.
                const float extra=p.y>.55f?.36f:.10f;
                return vadd(p,vmul(unit(flat),extra));
            }
            return vadd(p,vmul(toward,.20f));
        };
        const Vector3 s2=clear(s1,na,horizontal),e2=clear(e1,nb,vmul(horizontal,-1));
        push(control,s2);
        // Keep the entire sleeve above its supporting surface.
        Vector3 floorA{s2.x,minY,s2.z},floorB{e2.x,minY,e2.z};
        push(control,floorA);
        const float flatDistance=vlen(vsub(floorB,floorA));
        if(flatDistance>.20f) {
            const float slack=std::min(.14f,std::max(.027f,flatDistance*.04f));
            push(control,vadd(lerp3(floorA,floorB,.33f),vmul(side,slack)));
            push(control,vadd(lerp3(floorA,floorB,.68f),vmul(side,slack*.40f)));
        }
        push(control,floorB);
        push(control,e2);
    } else {
        const Vector3 middle=vmul(vadd(s1,e1),.5f);
        Vector3 sag=middle;
        if(internal) {
            // Short harnesses have both connector elbows above board surface;
            // gravity is small at this scale, leave soft mounting clearance.
            sag.y=std::max(minY,middle.y-.013f);
            Vector3 d=unit(vsub(e1,s1));Vector3 side=unit(cross({0,1,0},d),{1,0,0});
            sag=vadd(sag,vmul(side,std::min(.025f,distance*.08f)));
        } else {
            // A short HDMI / patch lead bows down, but rests on a desktop
            // rather than visually penetrating it when both contacts are high.
            const float table=std::min(a.y,b.y)>.80f?std::min(a.y,b.y)-.24f:minY;
            sag.y=std::max(std::max(minY,table),middle.y-std::min(.24f,distance*.17f));
        }
        push(control,sag);
    }
    push(control,e1);
    push(control,finish);
    // End positions are intentionally preserved even when an inlet is lower
    // than supportY; normal path minimum is always at/below either tail.
    minY=std::min(minY,std::min(start.y,finish.y));
    return roundPath(control,internal?.028f:.13f,minY);
}
void drawFlexCable(Vector3 a,Vector3 na,Vector3 b,Vector3 nb,FlexCableKind kind,Color id,
                   float supportY,bool plugs) {
    const auto path=buildFlexCablePath(a,na,b,nb,kind,supportY,plugs);
    if(path.size()<2)return;
    const float r=radius(kind);
    const Color col=material(kind,id);
    constexpr int sides=6;
    constexpr float cosines[sides]={1,.5f,-.5f,-1,-.5f,.5f};
    constexpr float sines[sides]={0,.8660254f,.8660254f,0,-.8660254f,-.8660254f};
    // Consecutive rings share a transported orthogonal frame. Unlike a series
    // of cylinders this has no cap seams, exploding intersections or gaps.
    struct Ring { std::array<Vector3,sides> pos,normal; };
    std::vector<Ring> rings(path.size());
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
    ++gRenderWork.cables;
    gRenderWork.baselineTriangles+=18*8*4;
    gRenderWork.submittedTriangles+=2*sides*(rings.size()-1);
    rlCheckRenderBatchLimit((int)((rings.size()-1)*sides*6));
    rlSetTexture(0);rlBegin(RL_TRIANGLES);
    auto vertex=[&](size_t i,int j) {
        const auto v=rings[i].pos[j],n=rings[i].normal[j];
        const float light=.76f+.24f*std::max(0.f,vdot(n,unit({-.35f,.85f,.25f})));
        const Color shaded=Shade(col,light);
        rlColor4ub(shaded.r,shaded.g,shaded.b,shaded.a);
        rlNormal3f(n.x,n.y,n.z);rlVertex3f(v.x,v.y,v.z);
    };
    for(size_t i=0;i+1<rings.size();++i)
        for(int j=0;j<sides;++j) {
            const int k=(j+1)%sides;
            vertex(i,j);vertex(i,k);vertex(i+1,k);
            vertex(i,j);vertex(i+1,k);vertex(i+1,j);
        }
    rlEnd();
    if(plugs){plug(a,na,kind,col);plug(b,nb,kind,col,kind==FlexCableKind::AC);}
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
    const Vector3 a{0,1.2f,0},b{2,1.1f,0};
    const Vector3 na{0,0,1},nb{0,0,-1};
    const auto hdmi=buildFlexCablePath(a,na,b,nb,FlexCableKind::HDMI);
    check(safe(hdmi,.75f),"short desktop lead stays above tabletop");
    check(hdmi.size()>3&&along(vsub(hdmi[1],hdmi[0]),na)&&along(vsub(hdmi[hdmi.size()-2],hdmi.back()),nb),
          "both plug tails depart outward along actual normals");
    check(hdmi.size()>2&&vlen(vsub(hdmi.front(),vadd(a,vmul(na,.062f))))<.001f&&
          vlen(vsub(hdmi.back(),vadd(b,vmul(nb,.062f))))<.001f,"sleeve meets molded plug tails");
    const auto ac=buildFlexCablePath({0,1.0f,0},{0,0,1},{.8f,.14f,-1},{0,1,0},FlexCableKind::AC);
    check(safe(ac,.008f)&&std::any_of(ac.begin(),ac.end(),[](Vector3 p){return p.y<.03f;}),
          "power cord hangs down then rests above floor");
    const auto eth=buildFlexCablePath({-6,1.4f,0},{1,0,0},{6,1.2f,.4f},{-1,0,0},FlexCableKind::Ethernet);
    check(safe(eth,.006f)&&eth.size()<=42,"long patch cable remains bounded and avoids floor penetration");
    const auto small=buildFlexCablePath({0,.91f,0},{0,1,0},{.4f,.91f,.1f},{0,1,0},
                                       FlexCableKind::Internal,.86f,false);
    check(safe(small,.864f)&&small.size()<20,"internal harness stays on motherboard side with small slack");
    check(buildFlexCablePath(a,na,a,nb,FlexCableKind::HDMI).empty(),"degenerate cable skipped");
    return errors;
}
