#include <atomic>
#include <cstdint>
#include <cstring>
#include <cassert>
#include <cstdio>
#include <string>
using P=uintptr_t;
std::atomic<bool> enabled{true},windowFocused{true},captured{false};std::atomic<int> cursor{1000};
std::atomic<int64_t> touchLookUntil{0};bool applied=true;P input=0x100;
constexpr P mapPage=0x800,characterPage=0x810,anotherCharacterPage=0x820,unknownPage=0x830;
constexpr P previewPage=0x900,activityPage=0x910,mainPage=0x920,inheritedCursorPage=0x930;
constexpr P codexPage=0x940;
constexpr P fingerArray=0x1000,firstSlot=fingerArray+0x20,mouseFinger=0x1400,touchFinger=0x1500;
constexpr P uiResults=0x1700,eventSystem=0x1740,inputModule=0x1780,uiChild=0x1800,uiParent=0x1840;
constexpr P childTransform=0x1900,parentTransform=0x1940,downTypeSlot=0x1980,clickTypeSlot=0x1988;
constexpr P downType=0x1a00,clickType=0x1a80;
P topPage=mapPage;
unsigned char memory[0x2000]{};bool down=false,held=false,up=false;
template<class T>T read(P p,T fallback={}){if(p+sizeof(T)>sizeof(memory))return fallback;T v;std::memcpy(&v,memory+p,sizeof(v));return v;}
template<class T>void write(P p,T v){assert(p+sizeof(T)<=sizeof(memory));std::memcpy(memory+p,&v,sizeof(v));}
bool readMemory(P p,void* v,size_t n){if(p+n>sizeof(memory))return false;std::memcpy(v,memory+p,n);return true;}
bool classIs(P p,const char* n){
    return (p==0x400&&!std::strcmp(n,"EasyTouch"))||
           (p==fingerArray&&!std::strcmp(n,"Finger[]"))||
           ((p==mouseFinger||p==touchFinger)&&!std::strcmp(n,"Finger"))||
           (p==uiResults&&!std::strcmp(n,"List`1"))||
           ((p==uiChild||p==uiParent)&&!std::strcmp(n,"GameObject"))||
           (p==downTypeSlot&&read<P>(p)==downType&&!std::strcmp(n,"IPointerDownHandler"))||
           (p==clickTypeSlot&&read<P>(p)==clickType&&!std::strcmp(n,"IPointerClickHandler"));
}
int64_t nowMs(){return 100;}
P topUiContext(){return topPage;}
bool contextPageName(P page,std::u16string& name){
    switch(page){
        case mapPage:name=u"InLevelMapPage";return true;
        case characterPage:case anotherCharacterPage:name=u"CharacterPage";return true;
        case previewPage:name=u"PreviewPage";return true;
        case activityPage:name=u"ActivityPage";return true;
        case codexPage:name=u"CodexPage";return true;
        case mainPage:name=u"InLevelMainPage";return true;
        case inheritedCursorPage:name=u"OverlayPage";return true;
        default:return false;
    }
}
namespace profile {
struct Pin {P rva;unsigned char bytes[16];};
constexpr Pin mapMousePins[]={{0,{}}},menuMousePins[]={{0x3c,{1}}};
constexpr P mapUpdateTouches=0,mapMouseHeld=0,mapMouseDown=0,mapMouseUp=0;
constexpr P menuMouseOwnsCursor=0,menuMousePosition=0,menuMouseTouchStart=0;
constexpr Pin menuTapPins[]={{0x50,{1}}};
constexpr P menuTapPickUi=0,menuTapFindComponent=0,menuTapTransform=0,transformParent=0,componentGameObject=0;
constexpr P menuTapDownTypeSlot=downTypeSlot,menuTapClickTypeSlot=clickTypeSlot;
}
int(*hookFunction)(void*,void*,void**)=nullptr;
#include "map_mouse.hpp"
constexpr int phaseEnded=3;
bool heldFn(int i){assert(i==0);return held;}bool downFn(int i){assert(i==0);return down;}bool upFn(int i){assert(i==0);return up;}
bool lastReal=true;int lastCount=-1;uint8_t lastRemote=0;
P previousFinger=0;
MenuMousePosition pointer{};
MenuMousePoint nativeStart{};
int startCalls=0;
bool switchOnStart=false,staleMouseSample=false;
bool normalCursorFn(void* context,void*){return (P)context!=inheritedCursorPage;}
MenuMousePosition readPointer(void*){return pointer;}
P uiHit=0,downReceiver=0,clickReceiver=0;
int uiCount=0,pickCalls=0;
void* pickUi(void* self,MenuMousePoint pos,void*){
    assert((P)self==0x400&&pos.x==pointer.x&&pos.y==pointer.y);
    pickCalls++;write<int>(uiResults+0x18,uiCount);return (void*)uiHit;
}
void* findUiComponent(void* object,P type,void*){
    assert(type==downType||type==clickType);
    return (P)object==(type==downType?downReceiver:clickReceiver)?object:nullptr;
}
void* getTransform(void* object,void*){return (void*)((P)object==uiChild?childTransform:parentTransform);}
void* getParent(void* object,void*){return (P)object==childTransform?(void*)parentTransform:nullptr;}
void* getGameObject(void* transform,void*){assert((P)transform==parentTransform);return (void*)uiParent;}
void setUpTapProbe(){
    write<P>(0x400+0xf0,uiResults);write<P>(0x400+0x100,eventSystem);
    write<P>(eventSystem+0x10,1);write<P>(eventSystem+0x20,inputModule);write<P>(inputModule+0x10,1);
    for(const P obj:{uiChild,uiParent,childTransform,parentTransform})write<P>(obj+0x10,1);
    write<P>(downTypeSlot,downType);write<P>(clickTypeSlot,clickType);
    menuTapProbe={pickUi,findUiComponent,getTransform,getParent,getGameObject,downTypeSlot,clickTypeSlot};
}
void nativeFingerStart(void* self,int index,void*){
    assert((P)self==0x400&&index==0&&read<P>(firstSlot)==mouseFinger);
    assert(read<int>(mouseFinger+fingerPhase)==phaseBegan);
    assert(read<MenuMousePoint>(mouseFinger+fingerDelta).x==0);
    assert(read<MenuMousePoint>(mouseFinger+fingerDelta).y==0);
    nativeStart=read<MenuMousePoint>(mouseFinger+fingerPosition);startCalls++;
    write<int>(mouseFinger+fingerGesture,8); // native touch-start state, before OneFinger
    if(switchOnStart)topPage=activityPage;
}
void original(void* self,bool real,int count,void*){
    lastReal=real;lastCount=count;lastRemote=read<uint8_t>((P)self+0x29);
    previousFinger=read<P>(firstSlot);
    if(real){write<P>(firstSlot,count>0?touchFinger:0);return;}
    write<P>(firstSlot,mouseFinger);
    write<int>(mouseFinger+fingerIndex,0);
    write<int>(mouseFinger+fingerPhase,up&&!held?phaseEnded:down?phaseBegan:phaseMoved);
    write<MenuMousePoint>(mouseFinger+fingerPosition,staleMouseSample?MenuMousePoint{30,40}:MenuMousePoint{pointer.x,pointer.y});
}
void run(int count=0){
    mapTouchesHook((void*)0x400,true,count,nullptr);
    assert(read<uint8_t>(0x429)==1);
    if(!lastReal&&read<P>(firstSlot)==mouseFinger){
        const int phase=read<int>(mouseFinger+fingerPhase);
        if(phase==phaseEnded||phase==phaseCanceled)write<P>(firstSlot,0); // native OneFinger consumes the release
    }
}
void expectConverted(){run();assert(!lastReal&&lastCount==1&&lastRemote==0);}
void expectNative(int count=0){run(count);assert(lastReal&&lastCount==count&&lastRemote==1);}
void press(float x,float y){pointer={x,y,0};down=held=true;up=false;}
void move(float x,float y){pointer={x,y,0};held=true;down=up=false;}
void release(){down=held=false;up=true;}
void beginDrag(){press(30,40);expectNative();move(38,46);expectConverted();}
int main(){
    write<P>(input+0x40,0x400);write<int>(input+0x1a4,2);write<uint8_t>(0x429,1);
    originalMapTouches=original;mapMouseHeld=heldFn;mapMouseDown=downFn;mapMouseUp=upFn;mapMouseStatus=1;
    write<P>(0x400+easyTouchFingers,fingerArray);write<int>(fingerArray+0x18,100);
    write<float>(0x400+stationaryTolerance,5);
    installMenuMouseDrag(0);assert(!menuDragReady); // the optional group does not match the stub image
    installMenuMouseTap(0);assert(!menuTapProbe.pickUi); // a mismatch does not affect map or drag-only menus
    move(30,40);expectNative(); // held before opening the map
    press(30,40);expectConverted();assert(read<int>(mouseFinger+fingerPhase)==phaseBegan);
    release();expectConverted();assert(read<int>(mouseFinger+fingerPhase)==phaseEnded); // blank-area click
    press(30,40);expectConverted();move(38,46);expectConverted();
    release();expectConverted();assert(read<int>(mouseFinger+fingerPhase)==phaseEnded); // map drag
    move(60,40);expectNative();
    topPage=characterPage;press(30,40);expectNative();move(60,70);expectNative();
    assert(startCalls==0); // only map taps/drags can work without the extra pins
    menuOwnsCursor=normalCursorFn;menuMousePosition=readPointer;menuFingerStart=nativeFingerStart;menuDragReady=true;

    topPage=mapPage;press(30,40);expectConverted();
    const auto mapFrames=mapMouseFrames.load(),mapConverted=mapMouseConverted.load();
    topPage=characterPage;move(60,70);expectNative();assert(previousFinger==0);
    release();expectNative(); // map -> character cannot carry a press, even on release
    for(const P page:{characterPage,previewPage}){
        topPage=page;const int before=startCalls;
        press(30,40);expectNative();move(33,44);expectNative();release();expectNative();
        assert(startCalls==before); // normal click and jitter at the native threshold
        beginDrag();
        assert(startCalls==before+1&&nativeStart.x==30&&nativeStart.y==40);
        assert(read<MenuMousePoint>(mouseFinger+fingerPosition).x==38&&read<MenuMousePoint>(mouseFinger+fingerPosition).y==46);
        assert(read<MenuMousePoint>(mouseFinger+fingerDelta).x==8&&read<MenuMousePoint>(mouseFinger+fingerDelta).y==6);
        assert(read<int>(mouseFinger+fingerPhase)==phaseMoved);
        write<int>(mouseFinger+fingerGesture,gestureSwipe);
        move(32,40);expectConverted();assert(startCalls==before+1); // returning to origin remains a drag
        release();expectConverted();assert(read<int>(mouseFinger+fingerPhase)==phaseEnded);
        move(70,70);expectNative(); // no restart without a new press
    }
    assert(mapMouseFrames==mapFrames&&mapMouseConverted==mapConverted);

    topPage=characterPage;beginDrag();topPage=anotherCharacterPage;move(60,70);expectNative();assert(previousFinger==0);
    beginDrag();topPage=mapPage;move(60,70);expectNative();assert(previousFinger==0);
    press(30,40);expectConverted();move(38,46);expectNative(1);
    assert(previousFinger==0&&read<P>(firstSlot)==touchFinger); // real touch interrupts map as well
    move(60,70);expectNative();

    topPage=characterPage;press(30,40);
    cursor=-1;expectNative();cursor=1000;
    enabled=false;expectNative();enabled=true;
    applied=false;expectNative();applied=true;
    windowFocused=false;expectNative();windowFocused=true;
    write<int>(input+0x1a4,0);expectNative();write<int>(input+0x1a4,2);
    write<P>(input+0x40,0);expectNative();write<P>(input+0x40,0x400);
    mapMouseStatus=-1;expectNative();mapMouseStatus=1;
    move(60,70);expectNative();

    topPage=activityPage;beginDrag();release();expectConverted();
    assert(read<int>(mouseFinger+fingerPhase)==phaseCanceled); // no accidental tap if game didn't classify the drag
    topPage=previewPage;beginDrag();expectNative(1);
    assert(previousFinger==0&&read<P>(firstSlot)==touchFinger); // native touch never inherits the simulated finger
    move(60,70);expectNative();
    beginDrag();topPage=activityPage;move(60,80);expectNative();assert(previousFinger==0);
    beginDrag();windowFocused=false;expectNative();assert(previousFinger==0);windowFocused=true;
    topPage=previewPage;switchOnStart=true;beginDrag();assert(read<P>(firstSlot)==0);switchOnStart=false;
    move(90,90);expectNative(); // a synchronous page change during native start discards the first move
    topPage=previewPage;staleMouseSample=true;const int starts=startCalls;
    beginDrag();assert(startCalls==starts&&read<P>(firstSlot)==0);staleMouseSample=false;

    topPage=mainPage;press(30,40);expectNative();move(60,70);expectNative(); // even with Alt's visible cursor
    topPage=inheritedCursorPage;press(30,40);expectNative();move(60,70);expectNative();
    topPage=unknownPage;press(30,40);expectNative();move(60,70);expectNative();
    topPage=previewPage;captured=true;press(30,40);expectNative();move(60,70);expectNative();captured=false;
    touchLookUntil=200;press(30,40);expectNative();touchLookUntil=0;move(60,70);expectNative();
    assert(startCalls==starts);

    setUpTapProbe();topPage=codexPage;
    press(30,40);expectConverted();assert(read<int>(mouseFinger+fingerPhase)==phaseBegan);
    const int initialPicks=pickCalls;
    move(30,40);expectConverted();release();expectConverted();
    assert(read<int>(mouseFinger+fingerPhase)==phaseEnded&&pickCalls==initialPicks); // choose once for the press
    uiHit=uiChild;uiCount=1;
    press(30,40);expectConverted();release();expectConverted(); // inert UI can sit over an EasyTouch target
    assert(read<int>(mouseFinger+fingerPhase)==phaseEnded);
    clickReceiver=uiParent;
    press(30,40);expectNative();release();expectNative(); // the clickable ancestor owns the native click
    beginDrag();write<int>(mouseFinger+fingerGesture,gestureDrag);release();expectConverted();
    assert(read<int>(mouseFinger+fingerPhase)==phaseEnded); // its drag fallback is unchanged
    clickReceiver=0;downReceiver=uiChild;
    press(30,40);expectNative();release();expectNative();downReceiver=0;
    write<P>(downTypeSlot,0);press(30,40);expectNative();release();expectNative();write<P>(downTypeSlot,downType);
    write<P>(eventSystem+0x20,0);uiHit=0;uiCount=0;
    press(30,40);expectNative();release();expectNative();write<P>(eventSystem+0x20,inputModule);
    uiCount=1;press(30,40);expectNative();release();expectNative();uiCount=0; // invalid raycast result

    press(30,40);expectConverted();topPage=previewPage;release();expectNative();assert(previousFinger==0);
    topPage=codexPage;press(30,40);expectConverted();move(30,40);expectNative(1);assert(previousFinger==0);
    release();expectNative();
    topPage=mapPage;const int picksBeforeMap=pickCalls;
    press(30,40);expectConverted();release();expectConverted();assert(pickCalls==picksBeforeMap);
    puts("PASS: map taps, unclaimed menu taps, no duplicate UI presses, native drag/release and focus/touch/page guards");
}
