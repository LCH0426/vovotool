#pragma once

// Ask the game's own raycast and look for the same kinds of receivers that
// native mouse press uses. Never execute a handler as part of the probe.
using MenuTapObjectGetter=void*(*)(void*,void*);
struct MenuTapProbe {
    void*(*pickUi)(void*,MenuMousePoint,void*)=nullptr;
    void*(*findComponent)(void*,P,void*)=nullptr;
    MenuTapObjectGetter transform=nullptr,parent=nullptr,gameObject=nullptr;
    P downTypeSlot=0,clickTypeSlot=0;
};
MenuTapProbe menuTapProbe;

bool menuTapIsUnclaimed(void* self,MenuMousePoint position){
    if(!menuTapProbe.pickUi)return false;
    const P easyTouch=(P)self;
    const P results=read<P>(easyTouch+0xf0); // EasyTouch.uiRaycastResultCache
    if(!classIs(results,"List`1"))return false;
    P hit=(P)menuTapProbe.pickUi(self,position,nullptr);
    const P eventSystem=read<P>(easyTouch+0x100); // refreshed by GetFirstUIElement
    const P inputModule=read<P>(eventSystem+0x20);
    if(!read<P>(eventSystem+0x10)||!read<P>(inputModule+0x10))return false;
    const int count=read<int>(results+0x18,-1);
    if(count<=0||!hit)return count==0&&!hit;

    // These slots contain Il2CppClass pointers used by ExecuteEvents. The
    // class-name check also rejects slots that have not been resolved yet.
    if(!classIs(menuTapProbe.downTypeSlot,"IPointerDownHandler")||
       !classIs(menuTapProbe.clickTypeSlot,"IPointerClickHandler"))return false;
    const P downType=read<P>(menuTapProbe.downTypeSlot),clickType=read<P>(menuTapProbe.clickTypeSlot);
    for(int depth=0;depth<32;depth++){
        if(!classIs(hit,"GameObject")||!read<P>(hit+0x10))return false;
        if(menuTapProbe.findComponent((void*)hit,downType,nullptr)||
           menuTapProbe.findComponent((void*)hit,clickType,nullptr))return false;
        const P transform=(P)menuTapProbe.transform((void*)hit,nullptr);
        if(!read<P>(transform+0x10))return false;
        const P parent=(P)menuTapProbe.parent((void*)transform,nullptr);
        if(!parent)return true;
        if(!read<P>(parent+0x10))return false;
        hit=(P)menuTapProbe.gameObject((void*)parent,nullptr);
    }
    return false;
}

void installMenuMouseTap(P address){
    for(const auto& pin:profile::menuTapPins){unsigned char bytes[16]{};
        if(!readMemory(address+pin.rva,bytes,16)||std::memcmp(bytes,pin.bytes,16))return;
    }
    menuTapProbe={
        reinterpret_cast<decltype(menuTapProbe.pickUi)>(address+profile::menuTapPickUi),
        reinterpret_cast<decltype(menuTapProbe.findComponent)>(address+profile::menuTapFindComponent),
        reinterpret_cast<MenuTapObjectGetter>(address+profile::menuTapTransform),
        reinterpret_cast<MenuTapObjectGetter>(address+profile::transformParent),
        reinterpret_cast<MenuTapObjectGetter>(address+profile::componentGameObject),
        address+profile::menuTapDownTypeSlot,address+profile::menuTapClickTypeSlot
    };
}
