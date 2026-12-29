#pragma once
#include <cstdint>
#include <cstring>

namespace ss::interface_variant {
inline uint32_t readBE(const uint8_t* p) {
    return uint32_t(p[0])<<24 | uint32_t(p[1])<<16 | uint32_t(p[2])<<8 | p[3];
}

// TXT2 contains both versions, so the native loader processes control codes
// in both. Each LNK2 record has a public row ID and two big-endian offsets.
// Only redirect future lookups. An open message keeps its original buffer.
inline bool selectRows(uint8_t* text, uint32_t size, const uint8_t* links, uint32_t bytes, bool linkle) {
    if (!text || size<4 || !links || !bytes || bytes%12) return false;
    const uint32_t count=readBE(text), extra=bytes/12;
    if (count>(size-4)/4 || extra>=count) return false;
    const uint32_t first=4+count*4;
    for (uint32_t i=0;i<extra;++i) {
        const auto* record=links+i*12;
        const uint32_t row=readBE(record), a=readBE(record+4), b=readBE(record+8);
        if (row>=count-extra || a<first || b<first || a>size-2 || b>size-2 ||
            ((a|b)&1) || b!=readBE(text+4+4*(count-extra+i))) return false;
        const uint32_t current=readBE(text+4+row*4);
        if (current!=a && current!=b) return false;
    }
    for (uint32_t i=0;i<extra;++i) {
        const auto* record=links+i*12;
        std::memcpy(text+4+readBE(record)*4,record+(linkle?8:4),4);
    }
    return true;
}

struct Icon {
    uintptr_t stock, alternate;
    uint16_t width, height;
};

// Only the tagged, two-image TPLs produced by the builder are paired.
// The native TPL loader has already converted both descriptors to little endian.
inline Icon icon(const uint8_t* tpl) {
    auto word=[tpl](unsigned pos) {
        uint32_t value;
        std::memcpy(&value,tpl+pos,4);
        return value;
    };
    if (!tpl || word(0)!=0x20af30 || word(4)!=2 || word(8)!=12 ||
        word(12)!=32 || word(16) || word(20)!=68 || word(24) ||
        std::memcmp(tpl+28,"DLT1",4) || word(40)!=128) return {};
    const auto fmt=word(36);
    if ((fmt!=5 && fmt!=6) || fmt!=word(72)) return {};
    const uint32_t w=word(32)>>16,h=word(32)&65535,aw=word(68)>>16,ah=word(68)&65535;
    if (!w || !h || !aw || !ah || w>256 || h>256 || aw>256 || ah>256 ||
        word(76)!=128+w*h*(fmt==5?2:4)) return {};
    const auto base=reinterpret_cast<uintptr_t>(tpl);
    return {base+128,base+word(76),uint16_t(aw),uint16_t(ah)};
}

struct Icons {
    Icon pairs[32]{};
    void add(Icon pair) {
        if (!pair.stock) return;
        Icon* freeSlot=nullptr;
        for (auto& p:pairs) {
            if (p.stock==pair.stock) { p=pair; return; }
            if (!p.stock && !freeSlot) freeSlot=&p;
        }
        if (freeSlot) *freeSlot=pair;
    }
    void remove(uintptr_t stock) {
        for (auto& p:pairs) if (p.stock==stock) p={};
    }
    // A GXTexObj stores the upper and lower halves of the image address
    // separately. Change only the transient object used for this draw.
    bool apply(uint8_t* gx) const {
        uint32_t hi,lo;
        std::memcpy(&hi,gx,4);
        std::memcpy(&lo,gx+24,4);
        const auto address=(uint64_t(hi)<<32)|lo;
        if (!address) return false;
        for (const auto& p:pairs) if (address==p.stock) {
            hi=uint32_t(p.alternate>>32);
            lo=uint32_t(p.alternate);
            std::memcpy(gx,&hi,4);
            std::memcpy(gx+24,&lo,4);
            std::memcpy(gx+4,&p.width,2);
            std::memcpy(gx+6,&p.height,2);
            return true;
        }
        return false;
    }
};
}
