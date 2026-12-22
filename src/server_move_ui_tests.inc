// Actual first-person SRV-1 movement through the same normal input path as the player.
{
    closePanel();buildScene();frame();
    const int srv=serverMoveDev(),ep=findPort("srv1","eth0"),ep1=findPort("srv1","eth1");
    const auto oldIp=ep>=0?gPorts[ep].ip:0u;const std::string oldMac=ep>=0?gPorts[ep].mac:"";
    auto aimServer=[&](){Vector3 p=serverMoveCenter(),f=gPorts[ep].normal;
        playerSetPose(p.x+f.x*1.4f,p.z+f.z*1.4f,p.x,p.y,p.z);frame();};
    check(srv>=0&&ep>=0&&ep1>=0&&serverMoveIsOriginal(),"functional SRV-1 starts in original upper rack slot");
    if(srv>=0&&ep>=0&&ep1>=0){
        aimServer();key(KEY_G);check(!serverMoveActive(),"G refuses to lift connected and powered original server");
        check(act(K::DevicePower,srv,settingsKey(GameAction::Use))&&!workshopBooted(srv),"aim server power switch and de-energize actual node");
        check(act(K::DeviceAC,srv,settingsKey(GameAction::Cut))&&!wired(K::DeviceAC,srv),"disconnect actual server AC before carrying");
        aimServer();key(KEY_G);check(!serverMoveActive()&&gPorts[ep].link>=0,"remaining Ethernet independently blocks server pickup");
        check(aimEthernet(ep),"original server Ethernet physical face is aimable");
        if(gHover==ep)key(settingsKey(GameAction::Cut));
        check(gPorts[ep].link<0,"cut actual original server Ethernet cable");
        const bool rack=workshopRead("workshop_object 15 -10 -3.6 0 -1");check(rack,"new empty rack fixture registered");
        aimServer();key(KEY_G);check(serverMoveIsHeld(srv),"G lifts same functional SRV-1 chassis and attached IO strip");
        if(serverMoveActive()){
            playerSetPose(-10,-2.05f,-10,.42f,-3.6f);frame();const auto before=gPlayer.feet;
            key(settingsKey(GameAction::Forward));check(serverMoveActive()&&vlen(vsub(gPlayer.feet,before))>.001f,"server remains held during ordinary walking");
            playerSetPose(-10,-2.18f,-10,.42f,-3.6f);for(int i=0;i<16;++i)frame();capture("server-carried.png");
            key(KEY_G);check(!serverMoveActive()&&serverMoveDock()==0&&serverMoveRotation()==2,"aim open front of new rack and dock server in lower supported slot");
        }
        if(serverMoveDock()==0){
            const Vector3 moved=serverMoveCenter();
            check(findDevice("srv1")==srv&&findPort("srv1","eth0")==ep&&gPorts[ep].ip==oldIp&&gPorts[ep].mac==oldMac&&gPorts[ep].normal.z>.9f&&gPorts[ep1].normal.z>.9f&&fabsf(moved.x+10)<.02f&&fabsf(moved.z+3.6f)<.02f,
                  "same SRV-1 identity/IP/MAC and both RJ45 face directions move with rack dock");
            aimServer();capture("server-rack-moved.png");
            check(aimJack(K::DeviceAC,srv)&&aimEthernet(ep)&&aimEthernet(ep1),"moved server AC inlet and both Ethernet faces are actually ray-aimable");
            std::vector<CableJack> outlets;workshopCableJacks(outlets);
            std::sort(outlets.begin(),outlets.end(),[&](const CableJack&a,const CableJack&b){return vlen(vsub(a.pos,moved))<vlen(vsub(b.pos,moved));});
            int connectedOutlet=-1;for(auto&j:outlets)if(j.kind==K::Outlet&&j.linkedKind==K::None&&vlen(vsub(j.pos,moved))<3.0f){if(join(K::DeviceAC,srv,K::Outlet,j.id)){connectedOutlet=j.id;break;}}
            check(connectedOutlet>=0&&wired(K::DeviceAC,srv),"reattach actual moved server AC using a reachable free physical socket");
            const int sw=findPort("sw1","p2");bool linked=false;
            if(aimEthernet(ep)){key(settingsKey(GameAction::Use));if(gPending==ep&&aimEthernet(sw)){key(settingsKey(GameAction::Use));linked=gPorts[ep].link==sw;}}
            if(gPending>=0)key(KEY_Q);
            check(linked,"restore Ethernet from moved physical server face to original switch port");
            check(act(K::DevicePower,srv,settingsKey(GameAction::Use))&&workshopOnline(srv),"moved and reconnected SRV-1 power switch restores live functional node");
            aimServer();capture("server-rack-online.png");
            const std::string save=gConfigPath+".srv-ui";
            check(configSave(save)&&configLoad(save)&&serverMoveDock()==0&&vlen(vsub(serverMoveCenter(),moved))<.001f&&workshopOnline(srv)&&gPorts[ep].link==sw&&gPorts[ep].ip==oldIp,"cold UI config reload preserves live moved server, rack, cable and static-IP identity");
            if(configFileExists(save)){std::error_code cleanupError;std::filesystem::remove(save,cleanupError);}
            frame();check(aimJack(K::DeviceAC,srv)&&aimEthernet(ep),"restored moved server connectors still physically aimable");
            act(K::DevicePower,srv,settingsKey(GameAction::Use));act(K::DeviceAC,srv,settingsKey(GameAction::Cut));if(aimEthernet(ep))key(settingsKey(GameAction::Cut));
            aimServer();key(KEY_G);check(serverMoveActive(),"disconnect restored server and lift it again");
            if(serverMoveActive()){
                playerSetPose(-5.95f,-1.2f,-7.40f,1.53f,-1.2f);frame();key(KEY_G);
                check(!serverMoveActive()&&serverMoveIsOriginal()&&fabsf(gPorts[ep].pos.y-1.76f)<.001f,"return same functional server to original vacant upper rack slot through real G placement");
                aimServer();capture("server-returned.png");
            }
        }
    }
}
