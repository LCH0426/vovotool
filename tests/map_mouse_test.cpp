#include <atomic>
#include <cstdint>
#include <cstring>
#include <cassert>
#include <cstdio>
#include <string_view>
using P=uintptr_t;
std::atomic<bool> enabled{true},windowFocused{true};std::atomic<int> cursor{1000};
std::atomic<int64_t> touchLookUntil{0};bool applied=true;P input=0x100;
constexpr P mapPage=0x800,characterPage=0x810,anotherCharacterPage=0x820;
P topPage=mapPage;
unsigned char memory[0x1000]{};bool down=false,held=false,up=false;
template<class T>T read(P p,T fallback={}){if(p+sizeof(T)>sizeof(memory))return fallback;T v;std::memcpy(&v,memory+p,sizeof(v));return v;}
template<class T>void write(P p,T v){assert(p+sizeof(T)<=sizeof(memory));std::memcpy(memory+p,&v,sizeof(v));}
bool readMemory(P p,void* v,size_t n){if(p+n>sizeof(memory))return false;std::memcpy(v,memory+p,n);return true;}
bool classIs(P p,const char* n){
    return (p==0x400&&!std::strcmp(n,"EasyTouch"))||
           ((p==characterPage||p==anotherCharacterPage)&&!std::strcmp(n,"LDALOPOAFFN"));
}
int64_t nowMs(){return 100;}
P topUiContext(){return topPage;}
bool contextPageIs(P p,const char16_t* name){return p==mapPage&&std::u16string_view(name)==u"InLevelMapPage";}
namespace profile {struct Pin {P rva;unsigned char bytes[16];};constexpr Pin mapMousePins[]={{0,{}}};constexpr P mapUpdateTouches=0,mapMouseHeld=0,mapMouseDown=0,mapMouseUp=0;}
int(*hookFunction)(void*,void*,void**)=nullptr;
#include "map_mouse.hpp"
bool heldFn(int i){assert(i==0);return held;}bool downFn(int i){assert(i==0);return down;}bool upFn(int i){assert(i==0);return up;}
bool lastReal=true;int lastCount=-1;uint8_t lastRemote=0;
void original(void* self,bool real,int count,void*){lastReal=real;lastCount=count;lastRemote=read<uint8_t>((P)self+0x29);}
void run(int count=0){mapTouchesHook((void*)0x400,true,count,nullptr);assert(read<uint8_t>(0x429)==1);}
void expectConverted(){run();assert(!lastReal&&lastCount==1&&lastRemote==0);}
void expectNative(int count=0){run(count);assert(lastReal&&lastCount==count&&lastRemote==1);}
int main(){
    write<P>(input+0x40,0x400);write<int>(input+0x1a4,2);write<uint8_t>(0x429,1);
    originalMapTouches=original;mapMouseHeld=heldFn;mapMouseDown=downFn;mapMouseUp=upFn;mapMouseStatus=1;
    held=true;expectNative(); // held before opening the map
    down=true;expectConverted();
    down=false;expectConverted();
    held=false;up=true;expectConverted(); // preserve the native Ended phase
    up=false;expectNative();

    down=held=true;expectConverted();
    const auto mapFrames=mapMouseFrames.load(),mapConverted=mapMouseConverted.load();
    topPage=characterPage;down=false;expectNative(); // do not carry a map press across pages
    held=false;up=true;expectNative();
    up=false;down=held=true;expectConverted(); // model drag starts with a new press on CharacterPage
    down=false;expectConverted();
    held=false;up=true;expectConverted();
    up=false;held=true;expectNative(); // no new gesture without a Down after release

    down=true;expectConverted();
    topPage=anotherCharacterPage;down=false;expectNative(); // even a new instance of the same page owns a different gesture
    down=true;expectConverted();down=false;
    expectNative(1); // a real touch interrupts conversion
    expectNative(); // a still-held mouse must not restart it
    touchLookUntil=200;down=true;expectNative();touchLookUntil=0;
    assert(mapMouseFrames==mapFrames&&mapMouseConverted==mapConverted); // map diagnostics stay map-only
    expectConverted();
    topPage=mapPage;down=false;expectNative(); // the reverse transition must not carry a press either

    down=true;topPage=0x830;expectNative(); // unrelated menu
    topPage=characterPage;
    cursor=-1;expectNative();cursor=1000;
    enabled=false;expectNative();enabled=true;
    applied=false;expectNative();applied=true;
    windowFocused=false;expectNative();windowFocused=true;
    write<int>(input+0x1a4,0);expectNative();write<int>(input+0x1a4,2);
    write<P>(input+0x40,0);expectNative();write<P>(input+0x40,0x400);
    mapMouseStatus=-1;expectNative();
    puts("PASS: map and character gestures, page ownership, native release, touch priority, field restoration and input guards");
}
