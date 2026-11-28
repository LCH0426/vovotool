#pragma once
#include <cmath>

// The existing Map/CharacterPage route preserves its native taps. Other menus
// don't receive an EasyTouch sample until the left press becomes a drag.
struct MenuMousePoint { float x,y; };
struct MenuMousePosition { float x,y,z; };
struct MenuMouseDrag {
    P page=0,easyTouch=0,finger=0;
    MenuMousePoint press{};
};
MenuMouseDrag menuDrag;
std::atomic<bool> menuDragReady{false};
bool(*menuOwnsCursor)(void*,void*)=nullptr;
MenuMousePosition(*menuMousePosition)(void*)=nullptr;
void(*menuFingerStart)(void*,int,void*)=nullptr;

constexpr P easyTouchFingers=0xb8, stationaryTolerance=0x30, gesturePriority=0x2c;
constexpr P fingerDelta=0x34, fingerIndex=0x40, fingerPosition=0x68, fingerPhase=0x70, fingerGesture=0x80;
constexpr int phaseBegan=0,phaseMoved=1,phaseCanceled=4,gestureDrag=1,gestureSwipe=2;

P menuFingerSlot(P easyTouch){
    const P array=read<P>(easyTouch+easyTouchFingers);
    return classIs(array,"Finger[]")&&read<int>(array+0x18)==100?array+0x20:0;
}
void clearMenuDrag(P easyTouch){
    if(menuDrag.easyTouch==easyTouch&&menuDrag.finger){
        const P slot=menuFingerSlot(easyTouch);
        if(slot&&read<P>(slot)==menuDrag.finger)write<P>(slot,0);
    }
    menuDrag={};
}
bool exceedsDragTolerance(MenuMousePoint delta,float tolerance){
    const float distance=delta.x*delta.x+delta.y*delta.y;
    return std::isfinite(distance)&&std::isfinite(tolerance)&&tolerance>=0&&distance>tolerance*tolerance;
}
bool useMenuDrag(void* self,P page,bool down,bool held,bool up,void* method){
    const P easyTouch=(P)self;
    if(down){
        clearMenuDrag(easyTouch);
        if(held&&!up){
            const auto pos=menuMousePosition(nullptr);
            if(std::isfinite(pos.x)&&std::isfinite(pos.y))menuDrag={page,easyTouch,0,{pos.x,pos.y}};
        }
        return false;
    }
    if(menuDrag.page!=page||menuDrag.easyTouch!=easyTouch||(!held&&!up)){
        clearMenuDrag(easyTouch);return false;
    }

    const bool starting=!menuDrag.finger;
    float tolerance=0;
    if(starting){
        if(!held){clearMenuDrag(easyTouch);return false;}
        const auto pos=menuMousePosition(nullptr);
        tolerance=read<float>(easyTouch+stationaryTolerance,-1);
        if(!exceedsDragTolerance({pos.x-menuDrag.press.x,pos.y-menuDrag.press.y},tolerance))return false;
        const int priority=read<int>(easyTouch+gesturePriority,-1);
        if(priority!=0&&priority!=1){clearMenuDrag(easyTouch);return false;}
    }
    const P slot=menuFingerSlot(easyTouch);
    if(!slot||read<P>(slot)!=menuDrag.finger){clearMenuDrag(easyTouch);return false;}

    forwardMouseSample(self,method);
    const P finger=read<P>(slot);
    if(!classIs(finger,"Finger")||read<int>(finger+fingerIndex,-1)!=0||(!starting&&finger!=menuDrag.finger)){
        write<P>(slot,0);menuDrag={};return true;
    }
    menuDrag.finger=finger;
    if(starting){
        MenuMousePoint pos{};
        if(!readMemory(finger+fingerPosition,&pos,sizeof(pos))){clearMenuDrag(easyTouch);return true;}
        const MenuMousePoint delta{pos.x-menuDrag.press.x,pos.y-menuDrag.press.y};
        if(!exceedsDragTolerance(delta,tolerance)){clearMenuDrag(easyTouch);return true;}

        // Native press hit-testing uses the original cursor position. Then
        // outer EasyTouch.Update processes the first real movement this frame.
        write<MenuMousePoint>(finger+fingerPosition,menuDrag.press);
        write<MenuMousePoint>(finger+fingerDelta,{});
        write<int>(finger+fingerPhase,phaseBegan);
        menuFingerStart(self,0,nullptr);
        if(!enabled||!windowFocused||captured||cursor!=1000||topUiContext()!=page||
           menuFingerSlot(easyTouch)!=slot||read<P>(slot)!=finger){
            clearMenuDrag(easyTouch);return true;
        }
        write<MenuMousePoint>(finger+fingerPosition,pos);
        write<MenuMousePoint>(finger+fingerDelta,delta);
        write<int>(finger+fingerPhase,phaseMoved);
    }else if(up&&!held){
        // A new menu route is drag-only, even if the native recognizer didn't
        // classify the movement as a drag (e.g. an intervening UI transition).
        const int gesture=read<int>(finger+fingerGesture,-1);
        if(gesture!=gestureDrag&&gesture!=gestureSwipe)write<int>(finger+fingerPhase,phaseCanceled);
        menuDrag={}; // Let native OneFinger consume the release/cancel.
    }
    return true;
}

void installMenuMouseDrag(P address){
    for(const auto& pin:profile::menuMousePins){unsigned char bytes[16]{};
        if(!readMemory(address+pin.rva,bytes,16)||std::memcmp(bytes,pin.bytes,16))return;
    }
    menuOwnsCursor=(decltype(menuOwnsCursor))(address+profile::menuMouseOwnsCursor);
    menuMousePosition=(decltype(menuMousePosition))(address+profile::menuMousePosition);
    menuFingerStart=(decltype(menuFingerStart))(address+profile::menuMouseTouchStart);
    menuDragReady=true;
}
