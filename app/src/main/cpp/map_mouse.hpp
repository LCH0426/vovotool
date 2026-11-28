#pragma once
// Android EasyTouch uses real touches even in PC UI. Let its existing
// GetMouseTouch feed native map and model gestures on the supported pages.
P menuMouseSession=0; // Top UI context that received the left-button Down.
std::atomic<int> mapMouseStatus{0};
std::atomic<unsigned long> mapMouseFrames{0},mapMouseConverted{0},mapMouseDowns{0},mapMouseUps{0},mapRealTouchFrames{0};
void(*originalMapTouches)(void*,bool,int,void*)=nullptr;
bool(*mapMouseHeld)(int)=nullptr;
bool(*mapMouseDown)(int)=nullptr;
bool(*mapMouseUp)(int)=nullptr;
bool useMenuMouse(P page,int realCount,bool recentTouch,bool down,bool held,bool up,P& session){
    if(!page||realCount!=0||recentTouch){session=0;return false;}
    if(down)session=page;
    const bool convert=session==page&&(down||held||up);
    if(!convert||(up&&!held))session=0;
    return convert;
}
void forwardMouseSample(void* self,void* method){
    const auto remote=read<uint8_t>((P)self+0x29);
    // enableRemote would otherwise force the real-touch branch again.
    write<uint8_t>((P)self+0x29,0);
    originalMapTouches(self,false,1,method);
    write<uint8_t>((P)self+0x29,remote);
}
#include "menu_mouse_drag.hpp"
void mapTouchesHook(void* self,bool realTouch,int count,void* method){
    P page=0;
    bool map=false,legacy=false,dragOnly=false;
    if(mapMouseStatus==1&&enabled&&applied&&windowFocused&&cursor!=-1&&
       read<int>(input+0x1a4)==2&&read<P>(input+0x40)==(P)self&&classIs((P)self,"EasyTouch")){
        const P top=topUiContext();
        std::u16string name;
        const bool known=contextPageName(top,name);
        map=known&&name==u"InLevelMapPage";
        // LDALOPOAFFN owns MonoCharacterPage, including the relic tab.
        legacy=map||(top&&classIs(top,"LDALOPOAFFN"));
        // A visible cursor alone is insufficient: Alt can show it in-world.
        dragOnly=!legacy&&realTouch&&menuDragReady&&!captured&&cursor==1000&&known&&!name.empty()&&
            name!=u"InLevelMainPage"&&menuOwnsCursor((void*)top,nullptr);
        if(legacy||dragOnly)page=top;
    }
    bool down=false,held=false,up=false;
    if(page){
        down=mapMouseDown(0);held=mapMouseHeld(0);up=mapMouseUp(0);
        if(map){
            mapMouseFrames++;if(count>0)mapRealTouchFrames++;
            if(down)mapMouseDowns++;if(up)mapMouseUps++;
        }
    }
    const bool recentTouch=nowMs()<touchLookUntil;
    const bool full=useMenuMouse(legacy?page:0,count,recentTouch,down,held,up,menuMouseSession);
    if(dragOnly&&count==0&&!recentTouch){
        if(useMenuDrag(self,page,down,held,up,method))return;
    }else clearMenuDrag((P)self);
    if(full){
        forwardMouseSample(self,method);
        if(map)mapMouseConverted++;
        return;
    }
    originalMapTouches(self,realTouch,count,method);
}
void installMapMouse(P address){
    for(const auto& pin:profile::mapMousePins){unsigned char bytes[16]{};
        if(!readMemory(address+pin.rva,bytes,16)||std::memcmp(bytes,pin.bytes,16)){mapMouseStatus=-1;return;}}
    mapMouseHeld=(decltype(mapMouseHeld))(address+profile::mapMouseHeld);
    mapMouseDown=(decltype(mapMouseDown))(address+profile::mapMouseDown);
    mapMouseUp=(decltype(mapMouseUp))(address+profile::mapMouseUp);
    if(hookFunction((void*)(address+profile::mapUpdateTouches),(void*)mapTouchesHook,(void**)&originalMapTouches)){
        mapMouseStatus=-2;return;
    }
    installMenuMouseDrag(address);
    mapMouseStatus=1;
}
