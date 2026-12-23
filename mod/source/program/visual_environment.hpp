#pragma once
#include <cstddef>
#include <cstdint>

namespace ss::visual {
// HD ActorLighting value layout, verified against 14BE0 and 1F820.
// No registration in the actor lighting list; the rendering functions only use
// the value fields. This context never inherits the local player's overrides.
struct ActorLightingState {
    uintptr_t vtable,links[2];
    float direction[3],filtered_direction[3],position[3];
    float distance,ratio,blend;
    int32_t light_set;
    uint32_t colors[8];
    uint8_t flags[12];
    void reset(){
        vtable=links[0]=links[1]=0;
        for(unsigned i=0;i<3;i++)direction[i]=filtered_direction[i]=position[i]=-999999.0f;
        distance=0;ratio=1;blend=999999.0f;light_set=-1;
        for(auto& color:colors)color=0;
        for(auto& flag:flags)flag=0;
        flags[0]=15;
    }
};
static_assert(sizeof(ActorLightingState)==0x78);
static_assert(offsetof(ActorLightingState,direction)==0x18);
static_assert(offsetof(ActorLightingState,light_set)==0x48);
static_assert(offsetof(ActorLightingState,flags)==0x6c);

// The HD terrain-projection callback reads precisely these fields. This is a
// visual descriptor, never registered as an actor or passed to an actor update.
struct alignas(8) ShadowProjectionView {
    uint8_t unused0[8];uint32_t actor_id;uint8_t unusedC[4];
    uint16_t type;uint8_t unused12[0x132];
    float position[3];uint8_t unused150[0x310];uint32_t flags;
};
static_assert(sizeof(ShadowProjectionView)==0x468);
static_assert(offsetof(ShadowProjectionView,type)==0x10);
static_assert(offsetof(ShadowProjectionView,position)==0x144);
static_assert(offsetof(ShadowProjectionView,flags)==0x460);
struct ShadowCircle {uintptr_t vtable;void* child;};
static_assert(sizeof(ShadowCircle)==16);
}
