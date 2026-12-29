#include "game_data/player_variant.hpp"
#include "game_data/pose_smoothing.hpp"
#include <cassert>

// Minimal in-memory fixture for the same local-only material routines.
using namespace ss;
template<class T> T& field(void* object,size_t offset){
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(object)+offset);
}
#include "player_materials.inc"

alignas(16) static uint8_t leaf[0x200],mdl[0x12000],slots[0x300],srt[14*0x248];
static ModelPose m{};
static PoseSmoother smoother;
static PoseChannel sample;
int main(){
    field<uint8_t*>(leaf,0xf8)=mdl;
    field<uint8_t*>(leaf,0x1b8)=slots;
    slots[0]=slots[0x104]=1;
    for(const auto& s:materials::shields){
        std::memset(mdl,0,sizeof mdl);
        std::strcpy(m.name,s.model);
        std::strcpy(m.archive,s.archive);
        m.material_count=s.count;
        field<uint32_t>(mdl,4)=s.size;
        field<int32_t>(mdl,12)=-int(s.offset);
        for(unsigned level=0;level<3;++level){
            auto* tex=mdl+s.textureOffset+level*0x80;
            std::memcpy(tex,"TEX0",4);
            tex[4]=0x80;
            tex[0x10]=0x60;
            tex[0x34]=1;
            field<uint64_t>(tex,0x60)=(uint64_t(7)<<32)|(42+level);
            field<uint32_t>(slots,4)=7;
            field<uint32_t>(slots,0x1c)=42+level;
            materials::captureShield(leaf,m);
            assert(variant::read(m,variant::Shield,99)==level);
            field<uint32_t>(slots,0x1c)=0;
            materials::applyShield(leaf,m);
            for(unsigned i=0;i<s.count;++i)
                assert(field<uint32_t>(slots,0x1c+i*0x104)==42+level);
        }
        variant::tag(m,variant::Shield,3);
        materials::applyShield(leaf,m);
        assert(field<uint32_t>(slots,0x1c)==42);
    }
    field<uint8_t*>(leaf,0x1c8)=srt;
    std::strcpy(m.archive,"PLSiren");
    std::strcpy(m.name,"Sl");
    m.material_count=7;
    field<int32_t>(mdl,0x30)=0x100;
    auto* dict=mdl+0x100;
    field<uint32_t>(dict,4)=7;
    for(unsigned i=0;i<2;i++){
        field<int32_t>(dict,0x34+i*16)=0x100+i*0x300;
        dict[0x100+i*0x300+0x1a8+0x30]=uint8_t(i+1);
    }
    materials::flow.capture(mdl,m);
    std::strcpy(m.archive,"FLSiren");
    materials::flow.apply(leaf,m);
    assert(srt[0x30]==0&&srt[0x248+0x30]==1&&srt[2*0x248+0x30]==2);
    // A 4-frame step after an underrun should retain its full duration.
    sample.source_seq=2;
    sample.valid=1;
    smoother.accept(sample,19200000);
    for(uint64_t now=19520000;now<=24000000;now+=320000)smoother.advance(sample,now);
    sample.source_seq+=2;
    sample.heartbeat+=4;
    smoother.accept(sample,24000000);
    assert(smoother.count==2);
    assert(smoother.times[smoother.latest()]-smoother.playback==4*PoseSmoother::NominalFrameTicks);
}
