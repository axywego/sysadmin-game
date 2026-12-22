#include "flex_cable.hpp"
#include "assets3d.hpp"
#include "cabling.hpp"
#include "world.hpp"
#include "workshop.hpp"
#include "pc_carry.hpp"
#include "network.hpp"
#include "servicebench.hpp"
#include "server_move.hpp"
#include <raymath.h>
#include <algorithm>
#include <limits>
#include <set>
#include <string>

namespace {
using K=CableJackKind;
struct Scores{int checked=0;int failed=0;float biggest=0;};
void surface(Scores& s,const char* stage,const char* label,Vector3 p,Vector3 n,const char* asset,Vector3 c,Vector3 size,float yaw,float radius,float limit){
    // Probe the mating plane and three mounting screw/collar positions in each
    // direction. The middle of a female socket may intentionally be hollow;
    // at least one nearby point must meet a real triangle of the *host*, not
    // the added jack or a logical bounding-volume marker.
    n=vmul(n,1.f/std::max(.00001f,vlen(n)));
    Vector3 across=std::fabs(n.y)>.9f?Vector3{1,0,0}:Vector3{n.z,0,-n.x};
    Vector3 up={n.y*across.z-n.z*across.y,n.z*across.x-n.x*across.z,n.x*across.y-n.y*across.x};
    float best=9999.f;
    for(float a:{-1.f,0.f,1.f})for(float b:{-1.f,0.f,1.f}){
        auto sample=vadd(p,vadd(vmul(across,radius*a),vmul(up,radius*b)));
        auto d=asset3DSurfaceRay(asset,c,size,yaw,{vadd(sample,vmul(n,.10f)),vmul(n,-1.f)});
        if(d>0.f)best=std::min(best,std::fabs(d-.10f));
    }
    s.checked++;s.biggest=std::max(s.biggest,best);
    if(best>limit){
        std::printf("FAIL physical substrate [%s] %s on %s: nearest surface %.1f mm, limit %.1f mm at %.3f %.3f %.3f\n",stage,label,asset,best*1000.f,limit*1000.f,p.x,p.y,p.z);s.failed++;
    }
}
void verifyVisibleRoutes(Scores& s,const char* stage,const std::vector<CableJack>& jack){
    std::vector<CableSupport> top;std::vector<CableObstacle> obstacle;
    worldCableSupports(top);worldCableObstacles(obstacle);
    int routes=0;float unsupported=0, deepest=0;int reliefSamples=0;
    auto supported=[&](Vector3 q){
        if(q.y>=-.002f && q.y<.024f)return true;
        for(auto t:top)if(std::abs(q.y-t.topY)<=.035f && q.x>=t.bounds.x0-.04f&&q.x<=t.bounds.x1+.04f&&q.z>=t.bounds.z0-.04f&&q.z<=t.bounds.z1+.04f)return true;
        return false;
    };
    auto test=[&](Vector3 a,Vector3 na,Vector3 b,Vector3 nb,FlexCableKind k,const char* label){
        ++routes;
        const auto pts=planFlexCablePath(a,na,b,nb,k,top,obstacle);
        if(pts.size()<3){std::printf("FAIL [%s] invisible connected cable %s\n",stage,label);++s.failed;return;}
        const float radius=flexCableRadius(k);
        const auto repeated=planFlexCablePath(a,na,b,nb,k,top,obstacle);
        bool stable=pts.size()==repeated.size();
        for(size_t i=0;stable&&i<pts.size();++i)stable=vlen(vsub(pts[i],repeated[i]))<.00001f;
        if(!stable){std::printf("FAIL [%s] non-deterministic cable %s\n",stage,label);++s.failed;}
        for(size_t i=1;i<pts.size();++i){
            // Dense physical samples: the lowest sleeve surface, not only
            // centerline, must clear the true raised runner / desk mat.
            const float length=vlen(vsub(pts[i],pts[i-1]));
            const int samples=std::max(2,(int)std::ceil(length/.012f));
            for(int j=0;j<=samples;++j){
                const auto p=vadd(pts[i-1],vmul(vsub(pts[i],pts[i-1]),j/(float)samples));
                deepest=std::max(deepest,radius-p.y);
                for(const auto& layer:top)if(layer.overlay&&p.x>=layer.bounds.x0&&p.x<=layer.bounds.x1&&
                    p.z>=layer.bounds.z0&&p.z<=layer.bounds.z1&&p.y>layer.topY-.05f&&p.y<layer.topY+.05f){
                    ++reliefSamples; deepest=std::max(deepest,layer.topY+radius-p.y);
                }
            }
            auto delta=vsub(pts[i],pts[i-1]);float horiz=sqrtf(delta.x*delta.x+delta.z*delta.z);
            if(horiz<.10f || std::abs(delta.y)>horiz*.25f)continue;
            for(float q:{.15f,.5f,.85f})if(!supported(vadd(pts[i-1],vmul(delta,q)))){unsupported=std::max(unsupported,horiz);}
        }
    };
    for(const auto& j:jack)if((j.kind==K::Outlet||j.kind==K::PCVideo)&&j.linkedKind!=K::None){
        auto it=std::find_if(jack.begin(),jack.end(),[&](const CableJack& x){return x.kind==j.linkedKind&&x.id==j.linkedId;});
        if(it==jack.end()){++s.failed;std::printf("FAIL [%s] unmatched connected endpoint\n",stage);continue;}
        test(j.pos,j.normal,it->pos,it->normal,j.kind==K::Outlet?FlexCableKind::AC:FlexCableKind::HDMI,j.label.c_str());
    }
    for(int i=0;i<static_cast<int>(gPorts.size());++i){
        auto& p=gPorts[i]; if(p.link<=i||p.link>=(int)gPorts.size()||p.parent>=0)continue;
        auto& other=gPorts[p.link];test(p.pos,p.normal,other.pos,other.normal,FlexCableKind::Ethernet,p.name.c_str());
    }
    if(!routes||unsupported>.10f){std::printf("FAIL [%s] unsupported flat cable %.3f m among %d routes\n",stage,unsupported,routes);++s.failed;}
    if(deepest>.001f){std::printf("FAIL [%s] cable sleeve buried %.2f mm in physical support\n",stage,deepest*1000.f);++s.failed;}
    std::printf("WIRE scene=%s routes=%d unsupported_long_horizontal_m=%.3f raised_layer_samples=%d deepest_sleeve_penetration_mm=%.2f\n",stage,routes,unsupported,reliefSamples,deepest*1000.f);
}
void inspect(Scores& s,const char* stage){
    std::vector<CableJack> jacks;workshopCableJacks(jacks);
    verifyVisibleRoutes(s,stage,jacks);
    for(const auto& j:jacks){
        if(j.kind!=K::DeviceAC && j.kind!=K::MonitorAC && j.kind!=K::PCVideo && j.kind!=K::MonitorVideo)continue;
        const char* key=nullptr;Vector3 c{},sz{};float yaw=0;
        if(!workshopConnectorHost(j,key,c,sz,yaw) || !key){std::printf("FAIL missing mesh host [%s] for %s\n",stage,j.label.c_str());++s.failed;continue;}
        surface(s,stage,j.label.c_str(),j.pos,j.normal,key,c,sz,yaw,.015f,.018f);
        if(j.kind!=K::DeviceAC||j.id<0||j.id>=(int)gDevs.size())continue;
        for(auto index:gDevs[j.id].ports){
            if(index<0||index>=(int)gPorts.size()||gPorts[index].parent>=0)continue;
            const auto& port=gPorts[index];auto label=gDevs[j.id].id+":"+port.name;
            if(gDevs[j.id].id=="srv1"){
                // Inverse-transform the ray to the actual integral chassis panel mesh.
                // This checks the same local box for the original and the relocated assembly.
                const float inv=-serverMoveRotation()*PI*.5f;
                const auto eye=Vector3RotateByAxisAngle(vsub(vadd(port.pos,vmul(port.normal,.07f)),serverMoveCenter()),{0,1,0},inv);
                const auto direction=Vector3RotateByAxisAngle(vmul(port.normal,-1.f),{0,1,0},inv);
                auto hit=GetRayCollisionBox({eye,direction},{{-.475f,.200f,-.400f},{.475f,.290f,-.280f}});
                ++s.checked;
                if(!hit.hit||std::fabs(hit.distance-.07f)>.012f){
                    std::printf("FAIL [%s] Ethernet not seated in actual rack patch board\n",stage);++s.failed;
                }
            }else surface(s,stage,label.c_str(),port.pos,port.normal,key,c,sz,yaw,.014f,.018f);
        }
    }
}
}
int runCableContactQA(){
    Scores sc;buildScene();inspect(sc,"initial");
    auto internal=serviceMountProbes();
    if(internal.size()!=10){std::puts("FAIL internal face count");++sc.failed;}
    for(const auto& p:internal){const auto name=fmt("SKU%d plug %d",p.sku,p.end);surface(sc,"case",name.c_str(),p.contact,p.normal,p.asset,p.center,p.size,p.yaw,.007f,.018f);}

    workshopRead("workshop_object 14 -9.7 1.15 1 -1");workshopRead("workshop_object 15 9.7 1.1 2 -1");
    workshopRead("workshop_object 12 -9.7 .57 1 0");workshopRead("workshop_object 13 -9.7 1.73 1 0");
    workshopRead("workshop_object 16 9.7 1.1 2 1");
    if(findDevice("pc8")<0||findDevice("sw9")<0){std::puts("FAIL QA rotated equipment fixture");++sc.failed;}
    int d=findDevice("pc1"),eth=findPort("pc1","eth0");std::string why;
    workshopRead(fmt("workshop_machine %d -1 0 0 1 1 1 1 1 1 1 1 1 1 1 1",d));workshopRead("workshop_monitor 0 7 -1 1");
    if(eth>=0)disconnectPort(eth);
    if(!pcCarryBegin(d,&why)||!pcCarryPlace(PcDeskService,{.60f,0,-4.25f},3,&why)){std::printf("FAIL QA moved PC fixture: %s\n",why.c_str());++sc.failed;}
    if(!workshopCableConnect(K::Outlet,100000,K::DeviceAC,d)||
       !workshopCableConnect(K::PCVideo,d,K::MonitorVideo,-2)){std::puts("FAIL QA rebuilt physical test bench circuit");++sc.failed;}
    // Mount the functioning original server in the freshly placed rack, reconnect
    // both power and the physical network before checking each rendered contact.
    const int sd=findDevice("srv1");
    workshopRead(fmt("workshop_machine %d -1 0 0 1 1 1 1 1 1 1 1 1 1 1 1",sd));
    for(auto pi:gDevs[sd].ports)if(pi>=0&&gPorts[pi].parent<0&&gPorts[pi].link>=0)disconnectPort(pi);
    if(!serverMoveBegin(&why)||!serverMovePlace(1,{9.7f,0,1.1f},0,&why)){
        std::printf("FAIL QA transferred original SRV-1 to rotated rack: %s\n",why.c_str());++sc.failed;
    }else{
        std::vector<CableJack> ends;workshopCableJacks(ends);
        std::sort(ends.begin(),ends.end(),[&](const CableJack& a,const CableJack& b) {
            return vlen(vsub(a.pos,serverMoveCenter()))<vlen(vsub(b.pos,serverMoveCenter()));
        });
        bool ac=false;
        for(const auto& e:ends)if(e.kind==K::Outlet&&e.linkedKind==K::None&&workshopCableConnect(K::Outlet,e.id,K::DeviceAC,sd)){ac=true;break;}
        const bool net=connectByName("srv1","eth0","sw9","p1");
        if(!ac||!net){std::printf("FAIL QA restored moved server leads: ac=%d net=%d\n",ac,net);++sc.failed;}
    }
    inspect(sc,"rotated + moved");
    std::printf("MOUNT measured=%d failed=%d max_nearest_substrate_mm=%.2f\n",sc.checked,sc.failed,sc.biggest*1000.f);
    buildScene();return sc.failed;
}
