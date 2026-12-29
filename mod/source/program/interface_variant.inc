// Included in visual_clone.cpp alongside the other game hooks.
namespace local_ui {
using namespace ss::interface_variant;
using Context=modrelay::platform::InlineContext;
constexpr uintptr_t AddImage=0xb88330, DropImage=0xb88c70, MaterialTexture=0x10084e0;
constexpr uintptr_t OpenMessages=0xf2ab50, MessageManager=0x192e040, EventManager=0x192fb48;
// The localized archives and the layout textures use separate resident heaps.
// Match only the two 1.0.1 allocation sizes, before their archives load.
// English dialogue plus the two bodies can otherwise exhaust the file heap.
constexpr uintptr_t CreateHeap=0xed9554;
MODRELAY_HOOK_INLINE(ReserveSpace) {
    static void Callback(Context* ctx) {
        if (ctx->W[2]!=4) return;
        if (ctx->W[0]==0x03385000) ctx->X[0]=0x03385000+0x200000;
        if (ctx->W[0]==0x054e7000) ctx->X[0]=0x054e7000+0x100000;
    }
};
// Archive uploads and draws can run on different threads. Keep the cache
// critical section independent of game calls. Skip substitution if a draw
// coincides with a cache update.
Icons icons;
bool busy=false;
void registerImage(uintptr_t stock, Icon pair) {
    while (__atomic_test_and_set(&busy,__ATOMIC_ACQUIRE)) {}
    if (pair.stock) icons.add(pair);
    else icons.remove(stock);
    __atomic_clear(&busy,__ATOMIC_RELEASE);
}
bool enabled=false, installed=false;

// x19 is the unpacked TPL and w20 is the image index in both native loops.
// Each image is uploaded and released normally by the game.
MODRELAY_HOOK_INLINE(Upload) {
    static void Callback(Context* ctx) {
        if (ctx->W[20]) return;
        const auto pair=icon(reinterpret_cast<const uint8_t*>(ctx->X[19]));
        if (pair.stock) registerImage(pair.stock,pair);
    }
};
MODRELAY_HOOK_INLINE(Release) {
    static void Callback(Context* ctx) {
        if (!ctx->W[20]) registerImage(ctx->X[19]+128,{});
    }
};
MODRELAY_HOOK_TRAMPOLINE(Texture) {
    static void Callback(void* material, uint8_t* gx) {
        Orig(material,gx);
        if (__atomic_load_n(&enabled,__ATOMIC_ACQUIRE) &&
            !__atomic_test_and_set(&busy,__ATOMIC_ACQUIRE)) {
            icons.apply(gx);
            __atomic_clear(&busy,__ATOMIC_RELEASE);
        }
    }
};

struct Section {
    uint8_t* payload;
    char tag[4];
    uint32_t size;
    uint64_t reserved;
};
static_assert(sizeof(Section)==24);
void select(void* archive) {
    if (!archive) return;
    const auto count=field<uint16_t>(archive,0x12);
    auto* sections=field<Section*>(archive,0x18);
    const auto index=field<uint32_t>(archive,0x24);
    if (!sections || count<2 || count>16 || index>=unsigned(count-1)) return;
    auto& txt=sections[index];
    const auto& links=sections[index+1];
    if (std::memcmp(txt.tag,"TXT2",4) || std::memcmp(links.tag,"LNK2",4)) return;
    selectRows(txt.payload,txt.size,links.payload,links.size,__atomic_load_n(&enabled,__ATOMIC_ACQUIRE));
}
MODRELAY_HOOK_TRAMPOLINE(Messages) {
    static void* Callback(void* file) {
        auto* archive=Orig(file);
        select(archive);
        return archive;
    }
};

// The game caches common and area messages across character setup. Revisit
// the two live tables on a toggle, without retaining pointers across unloads.
void update() {
    if (!installed || __atomic_load_n(&enabled,__ATOMIC_ACQUIRE)==settings::linkle) return;
    __atomic_store_n(&enabled,settings::linkle,__ATOMIC_RELEASE);
    auto refresh=[](void* owner, unsigned offset) {
        if (!owner) return;
        for (unsigned i=0;i<84;++i) select(field<void*>(owner,offset+8*i));
    };
    refresh(field<void*>(data(MessageManager),0),0xc0);
    refresh(field<void*>(data(EventManager),0),0x770);
}
void install() {
    using modrelay::platform::main_matches;
    if (!main_matches(CreateHeap,0xf100003f) || !main_matches(0xe30bf0,0x72a06700) ||
        !main_matches(0xe30c3c,0x115b7e60) ||
        !main_matches(AddImage,0x394123e8) || !main_matches(DropImage,0xb9405be0) ||
        !main_matches(MaterialTexture,0xb9402008) || !main_matches(OpenMessages,0xa9be4ff4) ||
        !main_matches(0xdb139c,0xf10a839f) || !main_matches(0xdb1d0c,0xf943bb34)) {
        log("[ZeldaSS_Online] Unexpected UI layout. Skipping interface variants.\n");
        return;
    }
    ReserveSpace::InstallAtOffset(CreateHeap);
    Upload::InstallAtOffset(AddImage);
    Release::InstallAtOffset(DropImage);
    Texture::InstallAtOffset(MaterialTexture);
    Messages::InstallAtOffset(OpenMessages);
    installed=true;
}
}
