#pragma once
#include "protocol.h"
#include <cstring>

namespace ss::variant {
// The archive itself identifies the model. Keep character names out of the
// selector protocol: each client only resolves resources installed locally.
inline const char* stockArchive(const char* name){
    if(!std::strcmp(name,"Flink"))return "Alink";
    if(!std::strcmp(name,"FLSiren"))return "PLSiren";
    return nullptr;
}
inline bool bodyArchive(const char* name){
    return stockArchive(name)||!std::strcmp(name,"Alink")||!std::strcmp(name,"PLSiren");
}
inline bool hands(const ModelPose& m){
    return m.material_count==14&&bodyArchive(m.archive)&&
        (!std::strcmp(m.name,"al_hands")||!std::strcmp(m.name,"pl_hands")||!std::strcmp(m.name,"Sl_hands"));
}

// Protocol 2 transports the entire 32-byte archive field. The optional
// DoubleLink v1 tags live strictly after the NUL and do not change the ABI.
constexpr uint32_t Voice=0x31534c56, Hands=0x31444e48, Shield=0x31524753;
inline void tag(ModelPose& m,uint32_t type,uint32_t value){
    if(!std::memchr(m.archive,0,16))return;
    std::memcpy(m.archive+16,&type,4);
    std::memcpy(m.archive+20,&value,4);
}
inline uint32_t read(const ModelPose& m,uint32_t type,uint32_t fallback=0){
    uint32_t key,value;
    std::memcpy(&key,m.archive+16,4);
    std::memcpy(&value,m.archive+20,4);
    return key==type&&std::memchr(m.archive,0,16)?value:fallback;
}
inline uint32_t handMask(uint32_t pair){
    if(pair>0xffff)return 0x81;
    uint32_t mask=0;
    for(unsigned i=0;i<2;++i,pair>>=8){
        unsigned shape=pair&255;
        if(shape==0xfe)continue;
        if(shape>=14)return 0x81;
        mask|=1u<<shape;
    }
    return mask;
}

// WZSound dual bank. Entries 1030 and 1031 are local-only dialogue.
constexpr uint32_t ExtendedCount=7962, FirstVoice=532, LastAction=1029, LastLocal=1031;
inline uint32_t localVoice(uint32_t sound,bool female){
    return female&&sound>=FirstVoice&&sound<=LastLocal?sound+5934:sound;
}
inline uint32_t remoteVoice(const ModelPose& body,uint32_t event){
    const uint32_t sound=event&0xffff;
    if(!bodyArchive(body.archive)||sound<FirstVoice||sound>LastAction)return 0;
    return (stockArchive(body.archive)?7464:6966)+(sound-FirstVoice);
}
}
