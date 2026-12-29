#include <modrelay/switch.hpp>
#include <modrelay/memory_bus.hpp>
#include "visual_clone.hpp"
#include "game_data/player_variant.hpp"
#include "game_data/interface_variant.hpp"
#include "title_connection.hpp"
#include "enemy_adapters.hpp"
#include "visual_environment.hpp"
#include "relay_settings.hpp"
#include "game_data/protocol.h"
#include "game_data/pose_smoothing.hpp"
#include "game_data/pose_codec.hpp"
#include "game_data/visual_frame.hpp"
#include <cstring>
#include <cstdint>

// Verified SS HD main: 5441AF3C89F97E1D25A8CCF14C742BF82336D8A8.
// Actual main-relative offsets (public sshd-rando symbols have a +0x4000 bias).
namespace ss::visual {
namespace {
constexpr uintptr_t LinkDraw=0xAB02B0, LinkSetup=0xAB12D4, MainFrame=0xE37FA8;
constexpr uintptr_t ModelEntry=0xF1E568,ModelCreate=0xF20A68,ModelRemove=0xF1E510;
constexpr uintptr_t ScnMdlVtable=0x1698D50,ScnMdlSimpleVtable=0x1698DE8;
constexpr uintptr_t GetData=0xDE7990,LoadArchive=0xDE72A0,PollArchive=0xDE782C,ReleaseArchive=0xDE78E4;
constexpr uintptr_t ParseBrres=0xFF99F0,GetModel=0xFF891C,Manager=0x192FD50,ArchiveHeap=0x2BFE950;
constexpr uintptr_t Stage=0x2BF98D8,Room=0x2BF98FA,Layer=0x2BF98FB;
constexpr uintptr_t PlayerBanks=0x1939800;
constexpr uintptr_t ApplyLighting=0x14BE0,ShadowParameters=0x1F820,ShadowManager=0x2BFE6A8;
constexpr uintptr_t ShadowAddCircle=0xF1EE90,ShadowAddModel=0xF1F0C8,ShadowRemoveCircle=0xF20114;
constexpr uintptr_t StageManager=0x2BF9DA8;
constexpr uintptr_t LoftwingDraw=0x24128C,LoftwingPointer=0x181DFA0,PlayerPointer=0x2BF9940;
constexpr unsigned PlayerBankCount=30;
constexpr size_t ArenaSize=8*1024*1024;
constexpr unsigned MaxArchives=24;
constexpr uint32_t RelayProtocol=2;
uint8_t outgoingBytes[sizeof(PoseChannel)]{}, incomingBytes[sizeof(PoseChannel)]{};

using modrelay::platform::field;
uintptr_t base(){return modrelay::platform::main_base();}
template<class T>ALWAYS_INLINE T fn(uintptr_t offset){return modrelay::platform::main_function<T>(offset);}
void* data(uintptr_t offset){return reinterpret_cast<void*>(base()+offset);}
void log(const char* s){modrelay::platform::log(s,std::strlen(s));}
void store(uint32_t* p,uint32_t v){__atomic_store_n(p,v,__ATOMIC_RELEASE);}
uint32_t next(uint32_t n){n=(n&~1u)+2;return n?n:2;}

// Private rendering state. Only the ModRelay mailboxes cross the game boundary.
alignas(64) VisualState bus;
uint32_t epoch=1,localSequence=0,frame=0;
bool sawLink=false, sawBody=false;
void* player=nullptr;
PoseChannel linkCapture,birdCapture,heldCrouchPose;
struct LinkDrawEntries {
    void* wrappers[MP_MAX_VISUAL_MODELS*2];
    unsigned count=0;
    bool contains(void* wrapper) const {
        for(unsigned i=0;i<count;i++)if(wrappers[i]==wrapper)return true;
        return false;
    }
    void add(void* wrapper){
        if(count<sizeof(wrappers)/sizeof(*wrappers)&&!contains(wrapper))wrappers[count++]=wrapper;
    }
};
LinkDrawEntries* linkDrawEntries=nullptr;
void* birdDrawing=nullptr;
void* capturedBird=nullptr;

void* rawTable(){auto p=field<void*>(data(Manager),0);return p?static_cast<unsigned char*>(p)+8:nullptr;}
void* getBrres(void* table,const char* archive){return table?fn<void*(*)(void*,const char*,const char*)>(GetData)(table,archive,"g3d/model.brres"):nullptr;}
#include "player_variant.inc"
#include "interface_variant.inc"
#include "player_hands.inc"
#include "player_materials.inc"
bool dimensions(void* resource,unsigned& matrices,unsigned& nodes,unsigned& materials){
    if(!resource||field<uint32_t>(resource,0)!=0x304c444d)return false;
    int32_t info=field<int32_t>(resource,0x70);
    if(info<=0||info>0x100000)return false;
    matrices=field<uint32_t>(static_cast<unsigned char*>(resource)+info,0x4c);
    auto count=[&](size_t off){auto rel=field<int32_t>(resource,off);return rel?field<uint32_t>(static_cast<unsigned char*>(resource)+rel,4):0u;};
    // MDL0+0x10 is the bytecode dictionary; nodes live at +0x14. The
    // visibility replacement buffer has one byte per node, not per bytecode.
    nodes=count(0x14);materials=count(0x30);
    return matrices&&matrices<=MP_MAX_MATRICES&&nodes<=MP_MAX_NODES&&materials<=MP_MAX_MATERIALS;
}
bool copyName(char* out,size_t size,const char* in){
    size_t i=0;for(;i+1<size&&in[i];++i)out[i]=in[i];out[i]=0;
    return in[i]==0&&mr_resource_name(out,static_cast<unsigned>(size));
}
struct SourceKey{void* resource;char archive[32],name[48];};
SourceKey keys[64];unsigned keyCount=0;
const SourceKey* identify(void* resource){
    for(unsigned i=0;i<keyCount;i++)if(keys[i].resource==resource)return &keys[i];
    if(keyCount==64)return nullptr;
    SourceKey key{};
    const int32_t name=field<int32_t>(resource,0x48);
    if(!name||name<-0x1000000||name>0x1000000||!copyName(key.name,sizeof(key.name),static_cast<const char*>(resource)+name))return nullptr;
    void* owner=static_cast<unsigned char*>(resource)+field<int32_t>(resource,0xc);
    // The game initializes all thirty player equipment BRRES banks at startup
    // (DF10EC..DF1194), including every sword/shield, not just the equipped one.
    // They are decompressed copies, so they cannot match a raw OARC pointer.
    uintptr_t delta=reinterpret_cast<uintptr_t>(owner)-(base()+PlayerBanks);
    if(delta<PlayerBankCount*0xa0000u&&delta%0xa0000u==0){
        unsigned bank=static_cast<unsigned>(delta/0xa0000u);
        std::memcpy(key.archive,"SSBank00",9);
        key.archive[6]=static_cast<char>('0'+bank/10);key.archive[7]=static_cast<char>('0'+bank%10);
        key.resource=resource;keys[keyCount]=key;return &keys[keyCount++];
    }
    void* table=rawTable();if(!table)return nullptr;
    auto entries=field<unsigned char*>(table,0);unsigned count=field<uint16_t>(table,8);
    if(!entries||count>2048)return nullptr;
    for(unsigned i=0;i<count;i++){
        auto entry=entries+i*0x58;
        if(!field<uint16_t>(entry,0x20)||!field<void*>(entry,0x30))continue;
        const char* archive=reinterpret_cast<const char*>(entry);
        if(!mr_resource_name(archive,32))continue;
        void* brres=getBrres(table,archive);
        if(brres!=owner)continue;
        if(fn<void*(*)(void*,const char*)>(GetModel)(brres,key.name)!=resource)continue;
        copyName(key.archive,sizeof(key.archive),archive);key.resource=resource;
        keys[keyCount]=key;return &keys[keyCount++];
    }
    return nullptr;
}

struct Wrapper;
using WrapperMethod=uintptr_t(*)(const Wrapper*);
uintptr_t visualModelType(const Wrapper*);
uintptr_t skipRetiredShadow(const Wrapper*){return 0;}
// The shadow pass can retain a wrapper past its removal from the model list.
// It calls slot 2 to choose the draw path and slot 5 for non-model entries.
constexpr WrapperMethod visualModelVtable[]={nullptr,nullptr,visualModelType,
                                             nullptr,nullptr,skipRetiredShadow};
struct alignas(16) Wrapper{
    const WrapperMethod* vtable=visualModelVtable;
    unsigned char prefix[0x18]{};
    void* leaf=nullptr;
};
static_assert(offsetof(Wrapper,leaf)==0x20);
uintptr_t visualModelType(const Wrapper* wrapper){return wrapper->leaf?0:1;}
struct Peer;
void* allocate(void*,uint32_t);
void release(void*,void*){}
struct Functions{decltype(&allocate) alloc;decltype(&release) free;};
const Functions allocatorFunctions{allocate,release};
struct Allocator{uintptr_t unused;const Functions* functions;Peer* owner;uint32_t alignment,reserved;};
struct Arc{char name[32];void* table;void* brres;bool retained,failed;};
struct Part{Wrapper wrapper;hands::Draw handDraw;char archive[32],name[48];};
struct Peer{
    alignas(32) unsigned char arena[ArenaSize];size_t used;
    Allocator allocator;
    PoseChannel target;
    PoseSmoother smoother;
    ActorLightingState lighting;
    ShadowCircle shadow;
    ShadowProjectionView shadow_view;
    void* shadow_manager;
    Part parts[MP_MAX_VISUAL_MODELS];Arc archives[MaxArchives];
    uint32_t source_epoch;bool accepted,loopback;
};
Peer peers[MR_BUS_PEERS];
PoseChannel incomingSnapshot;
modrelay::SharedBus<sizeof(PoseChannel)> messages;
uint32_t relaySequence[MR_BUS_PEERS]{}, relayPeer[MR_BUS_PEERS]{};
constexpr uint32_t poseMessage = 1;
void clearShadow(Peer& p){
    // Engine reset clears circle.child. Never follow an old child after its
    // owning scene manager has been replaced or destroyed.
    void* current=field<void*>(data(ShadowManager),0);
    if(p.shadow.child&&p.shadow_manager==current&&current&&
       field<void*>(p.shadow.child,0x20)==&p.shadow){
        // Retire the models before unregistering the circle or freeing their arena.
        field<uint8_t>(p.shadow.child,0x179)=0;
        fn<void(*)(void*)>(ShadowRemoveCircle)(&p.shadow);
    }
    p.shadow={};p.shadow_manager=nullptr;
}
void* allocate(void* memAllocator,uint32_t bytes){
    Peer* peer=field<Peer*>(memAllocator,8);
    size_t at=(peer->used+31)&~size_t(31);
    if(at>ArenaSize||bytes>ArenaSize-at)return nullptr;
    void* result=peer->arena+at;peer->used=at+bytes;std::memset(result,0,bytes);return result;
}
void clearPeer(unsigned slot){
    auto& p=peers[slot];
    clearShadow(p);
    for(auto& part:p.parts){
        if(part.wrapper.leaf)fn<void(*)(void*)>(ModelRemove)(&part.wrapper);
        part={};
    }
    for(auto& arc:p.archives){
        if(arc.retained&&arc.table)fn<void(*)(void*,const char*)>(ReleaseArchive)(arc.table,arc.name);
    }
    std::memset(p.archives,0,sizeof(p.archives));p.used=0;
    p.allocator={0,&allocatorFunctions,&p,32,0};
    p.accepted=false;p.source_epoch=0;
    p.smoother.reset();
    p.lighting.reset();std::memset(&p.shadow_view,0,sizeof(p.shadow_view));
    p.shadow_view.actor_id=0xffffffffu;p.shadow_view.type=0xc8;
}
void clearAll(){for(unsigned i=0;i<MR_BUS_PEERS;i++)clearPeer(i);keyCount=0;}
void* resourceFor(Peer& p,const ModelPose& model){
    if(!std::memcmp(model.archive,"SSBank",6)&&model.archive[6]>='0'&&model.archive[6]<='9'&&
       model.archive[7]>='0'&&model.archive[7]<='9'&&!model.archive[8]){
        unsigned bank=(model.archive[6]-'0')*10u+(model.archive[7]-'0');
        if(bank>=PlayerBankCount)return nullptr;
        void* brres=data(PlayerBanks+bank*0xa0000u);
        if(field<uint32_t>(brres,0)!=0x73657262u||field<uint16_t>(brres,4)!=0xfeffu)return nullptr;
        return fn<void*(*)(void*,const char*)>(GetModel)(brres,model.name);
    }
    // The optional archives are already resident in the object/stage pack.
    // Resolve a missing variant to a local equivalent before retaining it.
    const char* archive=model.archive;
    const char* stock=variant::stockArchive(archive);
    if(stock&&!getBrres(rawTable(),archive))archive=stock;
    if(!std::strcmp(archive,"FHook")&&!getBrres(rawTable(),archive)){
        void* bank=data(PlayerBanks+8*0xa0000u);
        if(field<uint32_t>(bank,0)!=0x73657262u)return nullptr;
        return fn<void*(*)(void*,const char*)>(GetModel)(bank,model.name);
    }
    Arc* found=nullptr;
    for(auto& a:p.archives)if(a.name[0]&&!std::strcmp(a.name,archive)){found=&a;break;}
    if(!found)for(auto& a:p.archives)if(!a.name[0]){
        found=&a;copyName(a.name,sizeof(a.name),archive);a.table=rawTable();
        if(!a.table){a.failed=true;break;}
        // Existing entries are retained once; missing ones are queued and polled
        // from this same game thread, never from the Hub DLL.
        void* heap=field<void*>(data(ArchiveHeap),0);
        if(!heap){a.failed=true;break;}
        a.retained=fn<bool(*)(void*,const char*,const char*,void*)>(LoadArchive)(a.table,a.name,"Object",heap);
        a.failed=!a.retained;break;
    }
    if(!found||found->failed||!found->retained)return nullptr;
    if(!found->brres){
        int state=fn<int(*)(void*,const char*)>(PollArchive)(found->table,found->name);
        if(state!=0){if(state<0)found->failed=true;return nullptr;}
        found->brres=getBrres(found->table,found->name);
        if(!found->brres)return nullptr;
        fn<void(*)(void*)>(ParseBrres)(found->brres);
    }
    return fn<void*(*)(void*,const char*)>(GetModel)(found->brres,model.name);
}
bool sameScene(const PoseChannel& p){
    return p.scene==bus.info.scene_id&&p.room==bus.info.room&&p.layer==bus.info.layer&&
        !std::memcmp(p.stage,bus.info.stage,16);
}
bool sameRoom(const PoseChannel& p, const VisualDiagnostics& scene){
    return scene.scene_valid&&p.room==scene.room&&!std::memcmp(p.stage,scene.stage,sizeof(p.stage));
}
void copyRemote(void* leaf,const ModelPose& model){
    // Both matrices derive from the sender's final world matrix. No local-player
    // pose or fixed displacement is used anywhere in this receive path.
    std::memcpy(static_cast<unsigned char*>(leaf)+0x18,model.render_matrix,48);
    std::memcpy(static_cast<unsigned char*>(leaf)+0x48,model.render_matrix,48);
    std::memcpy(static_cast<unsigned char*>(leaf)+0xec,model.scale,12);
    std::memcpy(field<void*>(leaf,0x100),model.matrices,model.matrix_count*48);
    std::memcpy(field<void*>(leaf,0x108),model.matrix_attributes,model.matrix_count*4);
    if(void* visible=field<void*>(leaf,0x1b0))std::memcpy(visible,model.node_visible,model.node_count);
    if(model.has_tex_srt)if(void* texSrt=field<void*>(leaf,0x1c0))std::memcpy(texSrt,model.material_tex_srt,model.material_count*100);
    for(unsigned i=0;i<model.material_count;i++){
        if(model.state_mask&1)if(void* dst=field<void*>(leaf,0x1d8))std::memcpy(static_cast<unsigned char*>(dst)+i*8,model.material_state[i],8);
        if(model.state_mask&2)if(void* dst=field<void*>(leaf,0x1e0))std::memcpy(static_cast<unsigned char*>(dst)+i*12,model.material_state[i]+2,12);
        if(model.state_mask&4)if(void* dst=field<void*>(leaf,0x1f8))std::memcpy(static_cast<unsigned char*>(dst)+i*64,model.material_state[i]+5,64);
        if(model.state_mask&MP_STATE_MAT_CHAN)if(void* dst=field<void*>(leaf,0x1d0))std::memcpy(static_cast<unsigned char*>(dst)+i*40,model.material_state[i]+MP_STATE_MAT_CHAN_OFFSET,40);
        if(model.state_mask&MP_STATE_TEV_COLOR)if(void* dst=field<void*>(leaf,0x1f0))std::memcpy(static_cast<unsigned char*>(dst)+i*128,model.material_state[i]+MP_STATE_TEV_COLOR_OFFSET,128);
        if(model.state_mask&MP_STATE_DIRTY)if(void* dst=field<void*>(leaf,0x1a0))std::memcpy(static_cast<unsigned char*>(dst)+i*4,model.material_state[i]+MP_STATE_DIRTY_OFFSET,4);
    }
    // calc world/material/vertices/update are disabled; view and draw remain native.
    field<uint32_t>(leaf,0xd8)=(model.draw_flags&~uint32_t(0x90000008))|0x87;
    field<uint16_t>(leaf,0xdc)=static_cast<uint16_t>(model.priorities);
}
void submitShadow(Peer& peer,const PoseChannel& pose){
    void* manager=field<void*>(data(ShadowManager),0);
    void* stage=field<void*>(data(StageManager),0);
    if(!manager||!stage||(field<uint8_t>(stage,0xfff0)&2)){
        clearShadow(peer);return;
    }
    void* callback=field<void*>(manager,0xb0);
    // Special scenes can install another projection callback. Only the audited
    // normal callback may consume our bounded projection view.
    if(!callback||field<uintptr_t>(field<void*>(callback,0),0x18)!=base()+0x1eaf4){
        clearShadow(peer);return;
    }
    if(peer.shadow_manager!=manager){peer.shadow={};peer.shadow_manager=manager;}
    if(!pose.part_count||!peer.parts[0].wrapper.leaf)return;
    unsigned primary=0;
    for(unsigned i=0;i<pose.part_count;i++)if(mp_is_loftwing(pose.parts[i])&&peer.parts[i].wrapper.leaf){primary=i;break;}
    // Mounted rider and mount share one projection at the bird's smoothed
    // position, using the native bird sphere rather than Link's smaller one.
    const bool mounted=mp_is_loftwing(pose.parts[primary]);
    const float sphere[4]={0,100,0,mounted?500.0f:250.0f},extraSphere[4]={0,0,0,0};
    uint32_t priority=0;float direction[3],distance=0;uint8_t fade=0;
    // Terrain projection is performed by the scene's native callback. Height
    // zero is the grounded path; no local player's ground/contact data is used.
    using Calc=bool(*)(float,const uint32_t*,const float*,void*,int32_t,uint32_t*,float*,float*,uint8_t*);
    if(!fn<Calc>(ShadowParameters)(0,pose.parts[primary].render_matrix,sphere,&peer.lighting,-1,
                                 &priority,direction,&distance,&fade))return;
    if(!fn<bool(*)(void*,void*,uint32_t,uint32_t)>(ShadowAddCircle)(manager,&peer.shadow,priority,1))return;
    void* child=peer.shadow.child;if(!child)return;
    std::memcpy(static_cast<unsigned char*>(child)+0x160,direction,12);
    field<float>(child,0x16c)=distance;
    const uint32_t color=field<uint32_t>(data(0x18346e0),0);
    field<uint32_t>(child,0x4c)=(color&0xffffffu)|((uint32_t(fade)*(color>>24)/255u)<<24);
    peer.shadow_view.type=mounted?0xad:0xc8;
    for(unsigned i=0;i<3;i++)peer.shadow_view.position[i]=mr_float(pose.parts[primary].render_matrix[i*4+3]);
    field<void*>(child,0x170)=&peer.shadow_view;
    using Add=bool(*)(void*,void*,const float*);
    for(unsigned i=0;i<pose.part_count;i++)if(peer.parts[i].wrapper.leaf)
        fn<Add>(ShadowAddModel)(child,&peer.parts[i].wrapper,i==primary?sphere:extraSphere);
}
void capture(void* wrapper,PoseChannel& pose,const PoseChannel* previous=nullptr){
    if(pose.part_count>=MP_MAX_VISUAL_MODELS)return;
    void* source=field<void*>(wrapper,0x20);if(!source)return;
    uintptr_t type=field<uintptr_t>(source,0)-base();
    if(type!=ScnMdlVtable&&type!=ScnMdlSimpleVtable)return;
    void* resource=field<void*>(source,0xf8);
    unsigned matrices,nodes,materials;
    void* boneMatrices=field<void*>(source,0x100);
    void* boneAttributes=field<void*>(source,0x108);
    if(!boneMatrices||!boneAttributes||!dimensions(resource,matrices,nodes,materials))return;
    auto identity=identify(resource);if(!identity)return;
    const auto matchesResource=[&](const ModelPose& model){
        return !std::strcmp(model.archive,identity->archive)&&!std::strcmp(model.name,identity->name);
    };
    // Camera-hidden equipment may include inactive wrappers. Restore only
    // resources that belonged to the last drawable pose of this actor.
    if(previous){
        bool present=false;
        for(unsigned i=0;i<previous->part_count;i++)if(matchesResource(previous->parts[i])){present=true;break;}
        if(!present)return;
    }
    // The same resource can be submitted through reflection/auxiliary passes.
    for(unsigned i=0;i<pose.part_count;i++)if(matchesResource(pose.parts[i]))return;
    auto& model=pose.parts[pose.part_count];
    std::memcpy(model.archive,identity->archive,32);std::memcpy(model.name,identity->name,48);
    model.matrix_count=matrices;model.node_count=nodes;model.material_count=materials;
    model.has_tex_srt=0;model.state_mask=0;
    std::memcpy(model.render_matrix,static_cast<unsigned char*>(source)+0x48,48);
    std::memcpy(model.scale,static_cast<unsigned char*>(source)+0xec,12);
    std::memcpy(model.matrices,boneMatrices,matrices*48);
    std::memcpy(model.matrix_attributes,boneAttributes,matrices*4);
    model.draw_flags=field<uint32_t>(source,0xd8)&0x700001ffu;
    model.priorities=field<uint16_t>(source,0xdc);
    if(type==ScnMdlVtable){
        if(void* visible=field<void*>(source,0x1b0))std::memcpy(model.node_visible,visible,nodes);
        else std::memset(model.node_visible,1,nodes);
        if(void* texSrt=field<void*>(source,0x1c0)){
            model.has_tex_srt=1;std::memcpy(model.material_tex_srt,texSrt,materials*100);
        }
        for(unsigned i=0;i<materials;i++){
            std::memset(model.material_state[i],0,sizeof(model.material_state[i]));
            if(void* src=field<void*>(source,0x1d8)){model.state_mask|=1;std::memcpy(model.material_state[i],static_cast<unsigned char*>(src)+i*8,8);}
            if(void* src=field<void*>(source,0x1e0)){model.state_mask|=2;std::memcpy(model.material_state[i]+2,static_cast<unsigned char*>(src)+i*12,12);}
            if(void* src=field<void*>(source,0x1f8)){model.state_mask|=4;std::memcpy(model.material_state[i]+5,static_cast<unsigned char*>(src)+i*64,64);}
            if(void* src=field<void*>(source,0x1d0)){model.state_mask|=MP_STATE_MAT_CHAN;std::memcpy(model.material_state[i]+MP_STATE_MAT_CHAN_OFFSET,static_cast<unsigned char*>(src)+i*40,40);}
            if(void* src=field<void*>(source,0x1f0)){model.state_mask|=MP_STATE_TEV_COLOR;std::memcpy(model.material_state[i]+MP_STATE_TEV_COLOR_OFFSET,static_cast<unsigned char*>(src)+i*128,128);}
            if(void* src=field<void*>(source,0x1a0)){model.state_mask|=MP_STATE_DIRTY;std::memcpy(model.material_state[i]+MP_STATE_DIRTY_OFFSET,static_cast<unsigned char*>(src)+i*4,4);}
        }
    }else std::memset(model.node_visible,1,nodes);
    hands::capture(source,model);
    if(type==ScnMdlVtable)materials::captureShield(source,model);
    if(!pose.part_count && &pose==&linkCapture){
        avatars::attachVoice(model);
        materials::flow.capture(resource,model);
    }
    if(!pose.part_count)for(unsigned i=0;i<3;i++)pose.position_bits[i]=model.render_matrix[i*4+3];
    ++pose.part_count;
}
void readScene(){
    std::memset(bus.info.stage,0,16);std::memcpy(bus.info.stage,data(Stage),8);
    // Global stage strings can keep bytes from a previous longer name. Publish
    // a canonical zero-filled identity so equal rooms compare equal on both PCs.
    bool ended=false;
    for(unsigned i=0;i<16;i++){if(ended)bus.info.stage[i]=0;else if(!bus.info.stage[i])ended=true;}
    bus.info.room=field<uint8_t>(data(Room),0);bus.info.layer=field<uint8_t>(data(Layer),0);
    bus.info.scene_valid=mp_stage_valid(bus.info.stage);
    bus.info.scene_id=mp_scene_id(bus.info.stage,bus.info.room,bus.info.layer);
}
void sendPose(const PoseChannel& pose) {
    const auto size = pose_codec::encode(outgoingBytes, sizeof(outgoingBytes), pose);
    if (size) {
        messages.send(poseMessage, outgoingBytes, static_cast<uint32_t>(size));
    }
}
bool shiftLoopback(PoseChannel& pose) {
    if (!pose.valid) return true;
    const auto shift = [](uint32_t& bits) { bits = mr_bits(mr_float(bits) + 100.f); };
    shift(pose.position_bits[0]);
    for (unsigned i = 0; i < pose.part_count; ++i) {
        auto& model = pose.parts[i];
        shift(model.render_matrix[3]);
        for (unsigned bone = 0; bone < model.matrix_count; ++bone) shift(model.matrices[bone][3]);
    }
    return mp_validate_pose(&pose);
}
void invalidate(){
    auto& p=bus.local_skeleton;
    uint32_t seq=next(localSequence);store(&p.seq,seq-1);
    p.valid=0;p.part_count=0;p.format=MP_POSE_FORMAT;p.source_epoch=epoch;p.source_seq=seq;p.heartbeat=frame;
    p.scene=bus.info.scene_id;p.room=bus.info.room;p.layer=bus.info.layer;
    std::memcpy(p.stage,bus.info.stage,16);
    store(&p.seq,seq);localSequence=seq;bus.info.pose_valid=0;bus.info.part_count=0;
    sendPose(p);
}
MODRELAY_HOOK_TRAMPOLINE(EntryHook){
    static uintptr_t Callback(void* wrapper){
        const auto result=Orig(wrapper);
        if(birdDrawing){
            if(wrapper==static_cast<unsigned char*>(birdDrawing)+0x418)capture(wrapper,birdCapture);
        }else if(linkDrawEntries)linkDrawEntries->add(wrapper);
        return result;
    }
    static void submit(void* wrapper){Orig(wrapper);}
};
void receivePeer(unsigned slot, bool raw, uint64_t now) {
    auto& peer = peers[slot];
    mr_message frame{};
    if (messages.receive(slot, relaySequence[slot], frame, incomingBytes,
                         sizeof(incomingBytes)) != modrelay::TransferStatus::ok) return;
    relaySequence[slot] = frame.sequence;
    if (!frame.size || relayPeer[slot] != frame.peer) {
        clearPeer(slot);
        avatars::voices[slot]={};
        relayPeer[slot] = frame.size ? frame.peer : 0;
    }
    const bool loopback = frame.kind == MR_BUS_KIND_LIMIT;
    if ((!loopback && frame.kind != poseMessage) || frame.size < offsetof(PoseChannel, parts)) return;

    // Ignore retransmissions and older samples from the same source epoch.
    if (peer.accepted) {
        uint32_t sample{}, sourceEpoch{};
        std::memcpy(&sample, incomingBytes + offsetof(PoseChannel, source_seq), sizeof(sample));
        std::memcpy(&sourceEpoch, incomingBytes + offsetof(PoseChannel, source_epoch), sizeof(sourceEpoch));
        const uint32_t distance = sample - peer.target.source_seq;
        if (sourceEpoch == peer.source_epoch && (!distance || distance >= 0x80000000u)) return;
    }
    if (!pose_codec::decode(incomingBytes, frame.size, incomingSnapshot) ||
        (loopback && !shiftLoopback(incomingSnapshot))) return;
    const auto& pose = incomingSnapshot;
    if (!pose.valid) {
        // Keep the last pose during a transient capture failure, while
        // still honoring an announced scene change.
        if (peer.accepted && pose.room <= 255 && pose.layer <= 255 &&
            mp_stage_valid(pose.stage) && pose.scene == mp_scene_id(pose.stage, pose.room, pose.layer) &&
            (pose.room != peer.target.room || std::memcmp(pose.stage, peer.target.stage, sizeof(pose.stage))))
            clearPeer(slot);
        return;
    }

    bool changed = peer.accepted && peer.source_epoch != pose.source_epoch;
    if (peer.accepted && !changed) {
        for (unsigned i = 0; i < pose.part_count; ++i) {
            const auto& part = peer.parts[i];
            const auto& model = pose.parts[i];
            if ((part.wrapper.leaf && (std::strcmp(part.name, model.name) ||
                                       std::strcmp(part.archive, model.archive))) ||
                (i < peer.target.part_count && !PoseSmoother::compatible(peer.target.parts[i], model))) {
                changed = true;
                break;
            }
        }
    }
    if (changed) clearPeer(slot);
    if (!raw) peer.smoother.accept(pose, now);
    copyActivePose(peer.target, pose);
    peer.source_epoch = pose.source_epoch;
    peer.loopback = loopback;
    peer.accepted = true;
}

void renderPeers(){
    const bool raw=settings::raw_poses;
    const uint64_t now=modrelay::platform::ticks();
    for(unsigned slot=0;slot<MR_BUS_PEERS;slot++){
        auto& peer=peers[slot];auto& status=bus.info.remote[slot];
        receivePeer(slot, raw, now);
        if(!relayPeer[slot]){status.status=MP_ARMATURE_OFF;continue;}
        if(!peer.accepted){status.status=MP_ARMATURE_WAITING;continue;}
        auto& pose=peer.target;status.scene=pose.scene;status.outfit=pose.outfit;
        if(!pose.valid||!sameRoom(pose,bus.info)){
            clearShadow(peer);peer.smoother.reset();peer.lighting.reset();status.status=MP_ARMATURE_WAITING;continue;
        }
        if(raw){
            if(peer.smoother.ready)peer.smoother.reset();
        }else{
            if(!peer.smoother.ready)peer.smoother.accept(pose,now);
            peer.smoother.advance(pose,now);
        }
        const auto& display=raw?pose:peer.smoother.display;
        status.status=MP_ARMATURE_APPLIED;
        for(unsigned i=0;i<display.part_count;i++){
            const auto& model=display.parts[i];auto& part=peer.parts[i];
            if(!part.wrapper.leaf){
                void* resource=resourceFor(peer,model);
                if(!resource){status.status=MP_ARMATURE_RESOURCE_MISSING;continue;}
                unsigned matrices,nodes,materials;
                if(!dimensions(resource,matrices,nodes,materials)||matrices!=model.matrix_count||nodes!=model.node_count||materials!=model.material_count){status.status=MP_ARMATURE_MISMATCH;continue;}
                // HD material buffer bits differ from Wii. Own every material
                // replacement and the visibility buffer: native lighting must
                // never write the shared BRRES or another player's materials.
                const uint32_t buffers=0xfffu;
                if(!fn<bool(*)(void*,void*,void*,uint32_t,int,uint32_t*)>(ModelCreate)(&part.wrapper,resource,&peer.allocator,buffers,1,nullptr)){status.status=MP_ARMATURE_INVALID;continue;}
                part.wrapper.vtable=visualModelVtable;
                std::memcpy(part.archive,model.archive,32);std::memcpy(part.name,model.name,48);
            }
            if(!i&&relayPeer[slot]&&!peer.loopback)
                avatars::voices[slot].receive(relayPeer[slot],display);
            copyRemote(part.wrapper.leaf,model);
            part.handDraw.apply(part.wrapper.leaf,model);
            materials::applyShield(part.wrapper.leaf,model);
            materials::flow.apply(part.wrapper.leaf,model);
            fn<void(*)(void*,uint32_t,void*)>(ApplyLighting)(&part.wrapper,8,&peer.lighting);
            EntryHook::submit(&part.wrapper);
        }
        submitShadow(peer,display);
    }
}
bool isCrawling(void* actor){return field<uint32_t>(actor,0x468)==0x66;}
MODRELAY_HOOK_TRAMPOLINE(DrawHook){
    static uintptr_t Callback(void* self){
        if(self!=field<void*>(data(PlayerPointer),0))return Orig(self);
        if(player&&player!=self)clearAll();
        player=self;sawLink=true;readScene();
        materials::flow.valid=false;
        auto& p=linkCapture;
        p.seq=p.source_seq=2;p.valid=0;p.part_count=0;p.format=MP_POSE_FORMAT;p.source_epoch=epoch;p.heartbeat=frame;
        p.outfit=field<uint8_t>(self,0x1a2b);p.room=bus.info.room;p.layer=bus.info.layer;p.scene=bus.info.scene_id;p.reserved=0;
        std::memcpy(p.stage,bus.info.stage,16);
        LinkDrawEntries entries;
        auto* previous=linkDrawEntries;linkDrawEntries=&entries;
        const auto result=Orig(self);linkDrawEntries=previous;

        // LinkDraw suppresses submissions when the camera is close, but its
        // body matrices remain live. Preserve the native actor and piece flags.
        const auto drawState=field<uint8_t>(self,0x6138);
        // In a tunnel the camera can also omit the native body submission.
        const bool cameraHidden=((field<uint32_t>(self,0x440)&0x80)||isCrawling(self))&&
            !(drawState&1)&&!(field<uint8_t>(self,0x448)&0x10);
        auto* actor=static_cast<unsigned char*>(self);
        void* core[]={actor+0x540,actor+0x7e0,actor+0x648,actor+0x5f8};
        const bool restore[]={cameraHidden,cameraHidden&&field<uint16_t>(self,0x6404)!=7,
                              cameraHidden&&!(drawState&2),cameraHidden};
        // Use the same body, hands, face, head order in both camera modes.
        for(unsigned i=0;i<sizeof(core)/sizeof(*core);i++){
            if(restore[i]||entries.contains(core[i]))capture(core[i],p);
            if(i==0)sawBody=p.part_count!=0;
        }
        const auto& previousPose=bus.local_skeleton;
        if(cameraHidden&&previousPose.valid&&previousPose.source_epoch==epoch&&
           previousPose.outfit==p.outfit&&sameScene(previousPose)){
            void* equipment[]={actor+0x840,actor+0x990,actor+0x8c0,actor+0x9c0};
            for(void* wrapper:equipment){
                if(entries.contains(wrapper))capture(wrapper,p);
                else capture(wrapper,p,&previousPose);
            }
        }
        for(unsigned i=0;i<entries.count;i++){
            void* wrapper=entries.wrappers[i];
            if(wrapper!=core[0]&&wrapper!=core[1]&&wrapper!=core[2]&&wrapper!=core[3])capture(wrapper,p);
        }
        p.valid=bus.info.scene_valid&&p.part_count&&p.outfit<=2;
        // Unsupported accessory resources are skipped; the body remains usable.
        if(p.valid&&!mp_validate_pose(&p))p.valid=0;
        renderPeers();return result;
    }
};
MODRELAY_HOOK_TRAMPOLINE(LoftwingDrawHook){
    static uintptr_t Callback(void* self){
        void* local=field<void*>(data(PlayerPointer),0);
        const bool owned=local&&self==field<void*>(data(LoftwingPointer),0)&&field<void*>(self,0x13e8)==local;
        if(!owned)return Orig(self);
        readScene();auto& p=birdCapture;
        p.seq=p.source_seq=2;p.valid=0;p.part_count=0;p.format=MP_POSE_FORMAT;p.source_epoch=epoch;p.heartbeat=frame;
        p.scene=bus.info.scene_id;p.room=bus.info.room;p.layer=bus.info.layer;p.outfit=0;p.reserved=0;
        std::memcpy(p.stage,bus.info.stage,16);
        void* previousBird=birdDrawing;birdDrawing=self;
        const auto result=Orig(self);
        birdDrawing=previousBird;
        // No stale bird if the native draw's state/visibility guard skipped it.
        p.valid=p.part_count==1&&mp_is_loftwing(p.parts[0]);capturedBird=p.valid?self:nullptr;
        return result;
    }
};
void publishFrame(){
    readScene();
    auto& p=bus.local_skeleton;
    const bool samePlayer=player&&player==field<void*>(data(PlayerPointer),0);
    const bool crawling=samePlayer&&isCrawling(player);
    const bool captured=sawLink&&linkCapture.valid&&linkCapture.source_epoch==epoch&&sameScene(linkCapture)
                        &&(!crawling||sawBody);
    const bool canHold=p.valid&&p.source_epoch==epoch&&sameScene(p);
    if(!samePlayer||!bus.info.scene_valid||(!captured&&!canHold)){
        heldCrouchPose.valid=0;invalidate();return;
    }

    const uint32_t seq=next(localSequence);store(&p.seq,seq-1);
    // A fresh skeleton always wins. Re-anchor only on a genuinely missed
    // draw, from the most recent live pose, never the whole crawl's first frame.
    const bool holdCrouch=mp_hold_crawl(crawling,captured,canHold);
    if(!holdCrouch)heldCrouchPose.valid=0;
    if(holdCrouch){
        // Take an immutable pose so successive movements never accumulate
        // rounding errors, even if the local camera skips the entire body.
        if(!heldCrouchPose.valid)std::memcpy(&heldCrouchPose,&p,sizeof(p));
        void* body=field<void*>(player,0x560);
        if(body&&field<uintptr_t>(body,0)==base()+ScnMdlVtable){
            void* model=field<void*>(body,0xf8);
            const auto* resource=model?identify(model):nullptr;
            const auto& anchor=heldCrouchPose.parts[0];
            if(resource&&!std::strcmp(resource->archive,anchor.archive)&&!std::strcmp(resource->name,anchor.name))
                mp_move_held_pose(p,heldCrouchPose,&field<uint32_t>(body,0x48));
        }
    }else if(captured){
        const PoseChannel* attachment=nullptr;
        void* bird=field<void*>(data(LoftwingPointer),0);
        if(bird&&bird==capturedBird&&field<void*>(bird,0x13e8)==player)attachment=&birdCapture;
        mp_compose_visual_frame(p,linkCapture,attachment);
        if(!mp_validate_pose(&p)){p.valid=0;p.part_count=0;}
    }
    // A menu can skip the entire actor draw. Keep the last published pose
    // and refresh the heartbeat independently of animation.
    p.source_seq=seq;p.heartbeat=frame;
    store(&p.seq,seq);localSequence=seq;
    sendPose(p);
    bus.info.pose_valid=p.valid;
    bus.info.part_count=p.part_count;bus.info.outfit=p.outfit;
    std::memcpy(bus.info.position_bits,p.position_bits,12);
}
MODRELAY_HOOK_TRAMPOLINE(SetupHook){
    static uintptr_t Callback(void* self){
        avatars::begin();
        birdDrawing=capturedBird=nullptr;
        linkCapture.valid=birdCapture.valid=heldCrouchPose.valid=0;clearAll();player=self;if(++epoch==0)epoch=1;invalidate();return Orig(self);
    }
};
#include "enemy_sync.inc"
MODRELAY_HOOK_TRAMPOLINE(FrameHook){
    static void Callback(){
        ++frame;store(&bus.info.mod_heartbeat,frame);sawLink=sawBody=false;
        linkCapture.valid=birdCapture.valid=0;linkCapture.part_count=birdCapture.part_count=0;capturedBird=nullptr;
        settings::update();
        local_ui::update();
        static auto previousMode = MR_TRANSPORT_MEMORY;
        connection::tick();
        const auto mode = connection::mode();
        if (mode != previousMode) {
            previousMode = mode;
            clearAll();
            std::memset(relayPeer, 0, sizeof(relayPeer));
        }
        enemies::begin();Orig();enemies::publish();publishFrame();
        diagnostics::update(bus,modrelay::platform::ticks());
    }
};
bool matches(uintptr_t offset,uint32_t instruction){return modrelay::platform::main_matches(offset,instruction);}
}
void Install(){
    if(!matches(0x49bf78,0xF81C0FF7)||!matches(0x49c2a4,0xA9BE4FF4)||!matches(LinkDraw,0xD10283FF)||!matches(LinkSetup,0xD10303FF)||!matches(ModelEntry,0x9000E708)||
       !matches(ModelCreate,0xD10683FF)||!matches(MainFrame,0xD10683FF)||!matches(LoftwingDraw,0xA9BE4FF4)){
        settings::initialize(false);
        log("[ZeldaSS_Online] Unsupported main: remote renderer not installed.\n");return;
    }
    if(!matches(ApplyLighting,0xD104C3FF)||!matches(ShadowParameters,0xD10483FF)||
       !matches(ShadowAddCircle,0xF81C0FF7)||!matches(ShadowAddModel,0xD10283FF)||
       !matches(ShadowRemoveCircle,0xF9400409)){
        settings::initialize(false);
        log("[ZeldaSS_Online] Unsupported environment pipeline: renderer not installed.\n");return;
    }
    for(unsigned i=0;i<MR_BUS_PEERS;i++)clearPeer(i);
    settings::initialize(true);
    messages.initialize("zelda-ss-hd", RelayProtocol, 0, 1u << enemies::relayLane);
    modrelay::platform::initialize_hooks();SetupHook::InstallAtOffset(LinkSetup);DrawHook::InstallAtOffset(LinkDraw);
    EntryHook::InstallAtOffset(ModelEntry);FrameHook::InstallAtOffset(MainFrame);
    avatars::install();
    local_ui::install();
    LoftwingDrawHook::InstallAtOffset(LoftwingDraw);enemies::install();
#ifdef MODRELAY_NATIVE_TRANSPORT
    constexpr size_t networkCapacity = sizeof(PoseChannel) > sizeof(EnemySnapshot)
        ? sizeof(PoseChannel) : sizeof(EnemySnapshot);
    alignas(16) static uint8_t receiveBuffer[MR_RELAY_HEADER_SIZE + networkCapacity];
    alignas(16) static uint8_t sendBuffer[MR_RELAY_HEADER_SIZE + networkCapacity];
    alignas(4) static uint8_t poses[MR_BUS_BYTES(sizeof(PoseChannel))];
    alignas(4) static uint8_t enemyFrames[MR_BUS_BYTES(sizeof(EnemySnapshot))];
    if (connection::initialize(receiveBuffer, sendBuffer, networkCapacity) &&
        messages.bind_transport(connection::transport(), poses, sizeof(poses)) &&
        enemies::relay.bind_transport(connection::transport(), enemyFrames, sizeof(enemyFrames)))
        connection::install();
#else
    if (connection::initialize(nullptr, nullptr, 0)) connection::install();
#endif
    log("[ZeldaSS_Online] Shared visual bus and three remote renderers installed.\n");
}
}
