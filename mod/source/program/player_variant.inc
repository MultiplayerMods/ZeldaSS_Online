// Included in visual_clone.cpp's private namespace, after the archive helpers.
// Keep all substitutions at player call sites so remote lookups of Alink
// always return the stock body, even on the guest's machine.
namespace avatars {
using Context=modrelay::platform::InlineContext;
constexpr uintptr_t OutfitResult=0xab15c0,TrialName=0xab1620,ClawBank=0xa7d5f8;
constexpr uintptr_t SoundCheck=0x101b0fc,SoundPlayer=0x2bfed40,PlaySound=0xfa40f4;

bool selected=false;
uint32_t femaleVoice=0,bankReady=0,lastAction=0;
uint32_t sentAction=0,remaining=0;

// Called at setup. Never swap a live model or write into shared game strings.
void begin(){
    selected=settings::linkle;
    __atomic_store_n(&femaleVoice,0,__ATOMIC_RELEASE);
    sentAction=__atomic_load_n(&lastAction,__ATOMIC_ACQUIRE);
    remaining=0;
}
void* alternate(const char* archive){
    if(!selected)return nullptr;
    void* brres=getBrres(rawTable(),archive);
    return brres&&field<uint32_t>(brres,0)==0x73657262u?brres:nullptr;
}
// At this point the stock BRRES has been parsed and x22 will be stored
// in the actor. Keep the stock resource if the optional pack is absent.
MODRELAY_HOOK_INLINE(OutfitHook){
    static void Callback(Context* ctx){
        auto* body=alternate("Flink");
        if(body){
            fn<void(*)(void*)>(ParseBrres)(body);
            ctx->X[22]=reinterpret_cast<uintptr_t>(body);
        }
        __atomic_store_n(&femaleVoice,uint32_t(body!=nullptr),__ATOMIC_RELEASE);
    }
};
// Here x1 still holds the name for the native archive lookup.
MODRELAY_HOOK_INLINE(TrialHook){
    static void Callback(Context* ctx){
        bool loaded=alternate("FLSiren")!=nullptr;
        if(loaded)ctx->X[1]=reinterpret_cast<uintptr_t>("FLSiren");
        __atomic_store_n(&femaleVoice,uint32_t(loaded),__ATOMIC_RELEASE);
    }
};
MODRELAY_HOOK_INLINE(ClawHook){
    static void Callback(Context* ctx){
        if(!__atomic_load_n(&femaleVoice,__ATOMIC_ACQUIRE))return;
        // The following ADD selects bank 8, at 8 * 0xa0000.
        if(auto* claw=alternate("FHook"))ctx->X[8]=reinterpret_cast<uintptr_t>(claw)-0x500000;
    }
};

// Immediately before the archive's bounds check. Stock banks and unrelated
// sounds (including the two remote ranges) pass through unchanged.
MODRELAY_HOOK_INLINE(SoundHook){
    static void Callback(Context* ctx){
        if(ctx->W[11]!=variant::ExtendedCount)return;
        __atomic_store_n(&bankReady,1,__ATOMIC_RELEASE);
        const uint32_t id=ctx->W[25];
        if(id<variant::FirstVoice||id>variant::LastLocal)return;
        if(id<=variant::LastAction){
            const uint32_t nextId=(__atomic_load_n(&lastAction,__ATOMIC_RELAXED)+0x10000)&0xffff0000;
            __atomic_store_n(&lastAction,nextId|id,__ATOMIC_RELEASE);
        }
        ctx->X[25]=variant::localVoice(id,__atomic_load_n(&femaleVoice,__ATOMIC_ACQUIRE));
    }
};
void attachVoice(ModelPose& body){
    if(!variant::bodyArchive(body.archive))return;
    uint32_t event=__atomic_load_n(&lastAction,__ATOMIC_ACQUIRE);
    if(event!=sentAction){sentAction=event;remaining=15;}
    if(remaining){variant::tag(body,variant::Voice,event);--remaining;}
}
struct VoiceReceiver {
    uint32_t sender,epoch,event;
    void receive(uint32_t peer,const PoseChannel& pose){
        if(peer!=sender||epoch!=pose.source_epoch){sender=peer;epoch=pose.source_epoch;event=0;}
        const auto& body=pose.parts[0];
        const uint32_t incoming=variant::read(body,variant::Voice);
        if(!incoming||incoming==event||!__atomic_load_n(&bankReady,__ATOMIC_ACQUIRE))return;
        const uint32_t sound=variant::remoteVoice(body,incoming);
        void* audio=field<void*>(data(SoundPlayer),0);
        if(!sound||!audio)return;
        event=incoming;
        fn<uintptr_t(*)(void*,void*,uint32_t,void*)>(PlaySound)(audio,nullptr,sound,nullptr);
    }
};
VoiceReceiver voices[MR_BUS_PEERS]{};
void install(){
    using modrelay::platform::main_matches;
    if(main_matches(OutfitResult,0xb0004401u)&&main_matches(TrialName,0xd00043e2u)&&
       main_matches(ClawBank,0xf939ea75u)&&main_matches(ClawBank+4,0x91540115u)){
        OutfitHook::InstallAtOffset(OutfitResult);
        TrialHook::InstallAtOffset(TrialName);
        ClawHook::InstallAtOffset(ClawBank);
    }else log("[ZeldaSS_Online] Unexpected player setup instructions. Skipping variant hooks.\n");
    if(main_matches(SoundCheck,0x6b19017fu)&&main_matches(PlaySound,0xf81e0ff3u))
        SoundHook::InstallAtOffset(SoundCheck);
    else log("[ZeldaSS_Online] Unexpected audio instructions. Skipping voice hooks.\n");
}
}
