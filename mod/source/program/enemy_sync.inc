// SS HD-specific actor fields; no remote addresses or callbacks are accepted.
namespace enemies {
struct Record {
    EnemyStateSnapshot state{};
    void* actor=nullptr;uint32_t runtime=0,seen=0;bool dying=false,ambiguous=false;
};
Record records[MP_ENEMY_MAX];unsigned used=0;
EnemySnapshot local{},incoming[MR_BUS_PEERS];
constexpr unsigned relayLane = 4;
constexpr uint32_t enemyMessage = 1;
constexpr size_t snapshotHeader = offsetof(EnemySnapshot, entries);
constexpr uint64_t ticksPerMillisecond = 19200;
modrelay::SharedBus<sizeof(EnemySnapshot)> relay;
EnemySnapshot received{};
uint32_t relaySequences[MR_BUS_PEERS]{};
uint64_t lastReceived[MR_BUS_PEERS]{}, lastPublished=0;
bool mergePeer[MR_BUS_PEERS]{}, publishedEnabled=false;
uint32_t enemyEpoch=1,sequence=0,session=0,selection[2]={MP_ENEMY_DEFAULT_SELECTION,0};
bool enabled=false;char stage[16]{};uint32_t room=256,layer=256,setupEpoch=0;
bool updateControl(){
    const uint32_t id=connection::mode() == MR_TRANSPORT_NETWORK ? connection::self() : settings::session;
    const bool on=settings::enemy_enabled && id!=0;
    const uint32_t selected=settings::actor_selection;
    const bool changed=on!=enabled||id!=session||selected!=selection[0];
    enabled=on;session=id;selection[0]=selected;
    if(changed)lastPublished=0;
    return changed;
}
void reset(){used=0;for(auto& r:records)r=Record{};if(++enemyEpoch==0)++enemyEpoch;}
bool actorSupported(void* a){
    const auto* adapter=native_enemy_adapter(field<uint16_t>(a,0x10));
    return adapter && field<uintptr_t>(a,0)==base()+adapter->vtable && field<uint8_t>(a,0x12)==1 && !field<uint8_t>(a,0x13);
}
EnemyStateSnapshot key(void* a){
    EnemyStateSnapshot k{};k.type=field<uint16_t>(a,0x10);k.params=field<uint32_t>(a,0xc);k.params2=field<uint32_t>(a,0x12c);k.placement=field<uint16_t>(a,0x136);
    std::memcpy(k.pos,static_cast<uint8_t*>(a)+0x120,12);std::memcpy(k.rot,static_cast<uint8_t*>(a)+0x130,6);
    k.health=field<uint16_t>(a,0x42e);k.generation=1;return k;
}
Record* observe(void* a){
    if(!enabled||!local.enabled||!actorSupported(a)||!mp_enemy_selected(selection,field<uint16_t>(a,0x10)))return nullptr;
    // Only actors belonging to this room; never match adjacent loaded rooms.
    uint32_t spawnRoom=field<uint8_t>(a,0x138),currentRoom=field<uint8_t>(a,0x17c);
    if(spawnRoom!=room && !(spawnRoom==255 && currentRoom==room))return nullptr;
    auto k=key(a);uint32_t id=field<uint32_t>(a,8);Record* r=nullptr;
    for(unsigned i=0;i<used;i++)if(mp_enemy_key_equal(&records[i].state,&k)){r=&records[i];break;}
    if(!r){if(used==MP_ENEMY_MAX){local.status|=2;return nullptr;}r=&records[used++];r->state=k;}
    else if(r->actor!=a||r->runtime!=id){
        if(r->seen==frame&&r->actor){r->ambiguous=true;return nullptr;}
        if(r->dying||r->state.health==0){if(r->state.generation==0x7fffffff){r->ambiguous=true;return nullptr;}++r->state.generation;r->state.health=k.health;}
        r->dying=false;
    }
    r->actor=a;r->runtime=id;r->seen=frame;
    if(k.health<r->state.health)r->state.health=k.health;
    if(!k.health)r->dying=true;
    return r->ambiguous?nullptr:r;
}
bool queueDeath(void* a,uint32_t type){
    const auto* adapter=native_enemy_adapter(type);if(!adapter)return false;
    size_t stateOffset=adapter->manager;uintptr_t target=adapter->state;
    void* descriptor=data(target);
    if(field<uintptr_t>(descriptor,0x18)!=base()+adapter->initialize || field<uintptr_t>(descriptor,0x28)!=base()+adapter->execute)return false;
    void* manager=static_cast<uint8_t*>(a)+stateOffset+0x28;
    uintptr_t v=field<uintptr_t>(manager,0);
    // Shared native state-manager vtable and method verified across these classes.
    if(v!=base()+0x1689080 || field<uintptr_t>(reinterpret_cast<void*>(v),0x70)!=base()+0xf2a4d8)return false;
    if(type==0x16d){
        // Same finite death-physics prerequisites as the native Keese hit path.
        field<int16_t>(a,0x114e)=5;field<uint8_t>(a,0x11ae)=60;
        field<float>(a,0x1e0)=-6.f;field<float>(a,0x1ec)=30.f;field<float>(a,0x1dc)=0.f;
        field<uint32_t>(a,0x15c)&=~1u;
    }
    if(type==0x16e){
        // Native Baba damage path owns head/stalk detachment and eventual DeadMouth.
        field<uint8_t>(a,0x16fe)=1;field<int16_t>(a,0x16c4)=0;
    }
    auto* state=data(target);
    field<void*>(a,stateOffset+0x48)=state;
    fn<void(*)(void*,void*)>(0xf2a4d8)(manager,state);
    field<uint8_t>(a,stateOffset+0x43)=1;
    return true;
}
bool sceneCurrent(){
    if(setupEpoch!=epoch||room!=field<uint8_t>(data(Room),0)||layer!=field<uint8_t>(data(Layer),0))return false;
    return std::strncmp(stage,static_cast<const char*>(data(Stage)),16)==0;
}
void apply(void* a){
    if(!sceneCurrent())return;
    Record* r=observe(a);if(!r||r->dying)return;
    uint32_t health=r->state.health;
    for(unsigned i=0;i<MR_BUS_PEERS;i++){
        if(!mergePeer[i])continue;
        const auto& f=incoming[i];
        for(unsigned j=0;j<f.count;j++){
            const auto& e=f.entries[j];
            if(mp_enemy_key_equal(&r->state,&e) && e.generation>=r->state.generation){
                r->state.generation=e.generation;if(e.health<health)health=e.health;
            }
        }
    }
    uint16_t current=field<uint16_t>(a,0x42e);if(health>=current)return;
    field<uint16_t>(a,0x42e)=static_cast<uint16_t>(health);
    if(!health && !queueDeath(a,r->state.type)){field<uint16_t>(a,0x42e)=current;return;}
    r->state.health=health;
    ++bus.enemies.applied;if(!health){r->dying=true;++bus.enemies.deaths;}
}
void begin(){
    bool changed=updateControl();char now[16]{};const char* raw=static_cast<const char*>(data(Stage));for(unsigned i=0;i<15&&raw[i];i++)now[i]=raw[i];
    uint32_t nr=field<uint8_t>(data(Room),0),nl=field<uint8_t>(data(Layer),0);
    if(changed||setupEpoch!=epoch||std::memcmp(stage,now,16)||nr!=room||nl!=layer){
        reset();std::memcpy(stage,now,16);room=nr;layer=nl;setupEpoch=epoch;lastPublished=0;
    }
    local={};local.session=session;local.epoch=enemyEpoch;local.seq=2;local.room=room;local.layer=layer;local.heartbeat=frame;
    std::memcpy(local.stage,stage,16);local.scene=mp_scene_id(stage,room,layer);local.selection[0]=selection[0];local.selection[1]=selection[1];local.catalog_version=MP_ENEMY_CATALOG_VERSION;
    void* link=field<void*>(data(PlayerPointer),0);
    local.enabled=enabled&&mp_stage_valid(stage)&&link&&field<uint8_t>(link,0x12)==1&&!field<uint8_t>(link,0x13);
    // Enumerate before any write so duplicate spawn keys are rejected for both actors.
    if(local.enabled){
        void* node=field<void*>(data(0x1821a60),0);void* previous=nullptr;
        for(unsigned n=0;node&&n<512;n++){
            if(field<void*>(node,0)!=previous){local.enabled=0;local.status|=1;break;}
            void* a=field<void*>(node,16);
            if(!a||static_cast<uint8_t*>(a)+0x410!=node){local.enabled=0;local.status|=1;break;}
            observe(a);previous=node;node=field<void*>(node,8);
            if(n==511&&node){local.enabled=0;local.status|=1;}
        }
    }
    const auto tick=modrelay::platform::ticks();
    for(unsigned i=0;i<MR_BUS_PEERS;i++){
        mergePeer[i]=false;
        mr_message message{};
        if(relay.receive(i,relaySequences[i],message,&received,sizeof(received))==modrelay::TransferStatus::ok){
            relaySequences[i]=message.sequence;
            lastReceived[i]=0;
            if(message.peer&&message.kind==enemyMessage&&message.size>=snapshotHeader&&
               received.count<=MP_ENEMY_MAX&&message.size==snapshotHeader+received.count*sizeof(EnemyStateSnapshot)&&
               mp_enemies_valid(&received)&&received.enabled){
                std::memcpy(&incoming[i],&received,message.size);
                lastReceived[i]=tick;
            }
        }
        const auto& remote=incoming[i];
        if(!local.enabled||!lastReceived[i]||tick-lastReceived[i]>500*ticksPerMillisecond||
           !mp_enemies_same_room(&local,&remote))continue;
        mp_enemies_ack(&local,i,remote.session,remote.epoch);
        mergePeer[i]=mp_enemies_acknowledges(&remote,local.session,local.epoch);
    }
}
void publish(){
    if(!sceneCurrent()){local.enabled=0;local.count=0;}
    if(local.enabled)for(unsigned i=0;i<used;i++){
        auto& r=records[i];if(r.ambiguous)continue;
        // Keep tombstones only for this room's lifetime; all leave -> all reset.
        if(local.count<MP_ENEMY_MAX)local.entries[local.count++]=r.state;
    }
    const auto tick=modrelay::platform::ticks();
    if(!lastPublished||publishedEnabled!=bool(local.enabled)||
       (local.enabled&&tick-lastPublished>=33*ticksPerMillisecond)){
        local.seq=sequence=next(sequence);
        const auto bytes=snapshotHeader+local.count*sizeof(EnemyStateSnapshot);
        if(relay.send(enemyMessage,&local,bytes)==modrelay::TransferStatus::ok){
            lastPublished=tick;publishedEnabled=local.enabled;
        }
    }
}
MODRELAY_HOOK_TRAMPOLINE(PreHook){static uintptr_t Callback(void* a){const auto result=Orig(a);if(result==1)apply(a);return result;}};
MODRELAY_HOOK_TRAMPOLINE(PostHook){static void Callback(void* a,int state){
    for(unsigned i=0;i<used;i++)if(records[i].actor==a&&records[i].runtime==field<uint32_t>(a,8)){
        uint16_t hp=field<uint16_t>(a,0x42e);if(hp<records[i].state.health)records[i].state.health=hp;if(!hp)records[i].dying=true;break;
    }
    observe(a);Orig(a,state);
}};
void install(){
    relay.initialize("zelda-ss-hd",RelayProtocol,relayLane);
    PreHook::InstallAtOffset(0x49bf78);PostHook::InstallAtOffset(0x49c2a4);
}
}
