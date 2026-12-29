// SS HD 1.0.1. Texture descriptors and animation values are always read from
// local resources. Only a 0..2 equipment level travels in the pose.
namespace materials {
struct Shield {
    const char *archive,*model;
    unsigned size,offset,textureOffset,count;
};
constexpr Shield shields[]={
    {"SSBank19","EquipShieldWood",0x51a0,0x140,0xc040,1},
    {"SSBank18","EquipShieldIron",0x7c20,0x140,0x10b40,1},
    {"SSBank16","EquipShieldHoly",0x7260,0x180,0x110a0,2},
};
uint8_t* textures(void* leaf,const ModelPose& m){
    for(const auto& s:shields){
        if(m.material_count!=s.count||std::strcmp(m.archive,s.archive)||std::strcmp(m.name,s.model))continue;
        auto* res=field<uint8_t*>(leaf,0xf8);
        if(res&&field<uint32_t>(res,4)==s.size&&field<int32_t>(res,0xc)==-int(s.offset))
            return res+s.textureOffset;
    }
    return nullptr;
}
uint64_t descriptor(uint8_t* tex){
    if(field<uint32_t>(tex,0)!=0x30584554||field<uint32_t>(tex,4)!=0x80||
       field<uint32_t>(tex,0x10)!=0x60||!field<uint32_t>(tex,0x34))return 0;
    return field<uint64_t>(tex,0x60);
}
void captureShield(void* leaf,ModelPose& m){
    auto* base=textures(leaf,m);
    if(!base)return;
    auto* slot=field<uint8_t*>(leaf,0x1b8);
    if(!slot)return;
    const auto current=(uint64_t(field<uint32_t>(slot,4))<<32)|field<uint32_t>(slot,0x1c);
    for(unsigned i=0;i<3;++i){
        auto tex=descriptor(base+0x80*i);
        if(!tex)return;
        if(tex==current){variant::tag(m,variant::Shield,i);return;}
    }
}
void applyShield(void* leaf,const ModelPose& m){
    auto* base=textures(leaf,m);
    if(!base)return;
    auto* slot=field<uint8_t*>(leaf,0x1b8);
    auto level=variant::read(m,variant::Shield);
    auto tex=descriptor(base+0x80*(level<=2?level:0));
    if(!slot||!tex)return;
    for(unsigned i=0;i<m.material_count;++i,slot+=0x104){
        if(!(field<uint32_t>(slot,0)&1))break;
        field<uint32_t>(slot,4)=uint32_t(tex>>32);
        field<uint32_t>(slot,0x1c)=uint32_t(tex);
    }
}

bool trial(const ModelPose& m){
    return !std::strcmp(m.archive,"PLSiren")||!std::strcmp(m.archive,"FLSiren");
}
// Two local animation curves drive the Silent Realm glow. Copy texture
// transforms 2/3 into the instance, preserving eyes and non-glowing items.
struct TrialFlow {
    struct Curve { uint32_t flags; uint8_t transforms[40]; } curves[2];
    bool valid;
    void capture(void* resource,const ModelPose& m){
        valid=false;
        if(!trial(m)||std::strcmp(m.name,"Sl")||m.material_count!=7)return;
        const auto dict=field<int32_t>(resource,0x30);
        if(!dict)return;
        auto* table=static_cast<uint8_t*>(resource)+dict;
        if(field<uint32_t>(table,4)!=7)return;
        for(unsigned i=0;i<2;++i){
            const auto offset=field<int32_t>(table,0x34+16*i);
            if(!offset)return;
            auto* src=table+offset+0x1a8;
            curves[i].flags=field<uint32_t>(src,0);
            std::memcpy(curves[i].transforms,src+0x30,40);
        }
        valid=true;
    }
    void apply(void* leaf,const ModelPose& m)const{
        if(!valid||!trial(m))return;
        unsigned mask;
        if(m.material_count==7&&!std::strcmp(m.name,"Sl"))mask=0x6e;
        else if(m.material_count==14&&!std::strcmp(m.name,"Sl_hands"))mask=0x3fff;
        else if(m.material_count==2&&!std::strcmp(m.name,"Sl_head"))mask=3;
        else if(m.material_count==5&&!std::strcmp(m.name,"Sl_face"))mask=0x13;
        else return;
        auto* dst=field<uint8_t*>(leaf,0x1c8);
        if(!dst)return;
        for(unsigned i=0;i<m.material_count;i++,dst+=0x248){
            if(!(mask&(1u<<i)))continue;
            const auto& curve=curves[m.material_count==7&&i==1?0:1];
            const bool single=m.material_count==5&&i==4;
            const unsigned bits=single?0xf00:0xff00;
            auto& flags=field<uint32_t>(dst,0);
            flags=(flags&~bits)|(curve.flags&bits);
            std::memcpy(dst+0x30,curve.transforms,single?20:40);
        }
    }
};
TrialFlow flow{};
}
