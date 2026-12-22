// Real hidden-window pointer events use the production serviceUpdate RMB path.
{
    struct OrbitSample {Vector3 cameraDelta{}; Vector2 screenDelta{};};
    auto orbitSample = [&](int dx,int dy) {
        const int cx=GetScreenWidth()/2,cy=GetScreenHeight()/2;
        event(MousePosition,cx,cy);frame();
        const Camera3D before=serviceCamera();
        const Vector3 landmark=vadd(before.target,{0,0,.30f});
        const Vector2 screenBefore=GetWorldToScreen(landmark,before);
        const Vector3 verticalLandmark=vadd(before.target,{0,.30f,0});
        const Vector2 verticalBefore=GetWorldToScreen(verticalLandmark,before);
        event(MouseDown,MOUSE_BUTTON_RIGHT);event(MousePosition,cx+dx,cy+dy);frame();
        event(MouseUp,MOUSE_BUTTON_RIGHT);frame();
        const Camera3D after=serviceCamera();const Vector2 screenAfter=GetWorldToScreen(landmark,after);
        const Vector2 verticalAfter=GetWorldToScreen(verticalLandmark,after);
        return OrbitSample{vsub(after.position,before.position),{screenAfter.x-screenBefore.x,verticalAfter.y-verticalBefore.y}};
    };
    auto orbitPreference = [&](bool invertX,bool invertY) {
        key(KEY_ESCAPE); // leave service view
        key(KEY_ESCAPE); // open world pause menu, camera tab is default
        if(settingsServiceInvertX()!=invertX)settingsClick(785,352);
        if(settingsServiceInvertY()!=invertY)settingsClick(785,398);
        settingsLoad(); // verify the same persisted file that the next launch would read
        bool saved=settingsServiceInvertX()==invertX&&settingsServiceInvertY()==invertY;
        key(KEY_ESCAPE);key(KEY_H); // close menu, re-enter physical bench: original orbit restored
        return saved&&serviceActive();
    };
    auto standard=orbitSample(80,45);
    check(standard.cameraDelta.x<-.08f&&standard.cameraDelta.y>.015f&&standard.screenDelta.x>3.f&&standard.screenDelta.y>3.f,
          "RMB pointer drag right pulls case right on screen with default service orbit");
    const bool xSaved=orbitPreference(true,false);
    check(xSaved,"service invert X toggle persisted independently through settings reload");
    auto invertX=orbitSample(80,45);
    check(xSaved&&invertX.cameraDelta.x>.08f&&invertX.screenDelta.x< -3.f&&
          fabsf(invertX.cameraDelta.y-standard.cameraDelta.y)<.04f&&invertX.screenDelta.y>3.f,
          "inverted horizontal pointer motion reverses screen orbit only on X");
    const bool ySaved=orbitPreference(false,true);
    check(ySaved,"service invert Y toggle persisted independently through settings reload");
    auto invertY=orbitSample(80,45);
    check(ySaved&&invertY.cameraDelta.x<-.08f&&invertY.screenDelta.x>3.f&&invertY.cameraDelta.y<-.015f&&invertY.screenDelta.y< -3.f,
          "inverted vertical pointer motion reverses elevation without reversing horizontal orbit");
    check(orbitPreference(false,false),"restore default service axes and original camera for remaining physical tests");
}
