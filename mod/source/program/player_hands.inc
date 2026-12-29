// Hand variants share the same 14 shapes. Visibility belongs to the
// individual draw, whereas the MDL0 is shared with local and remote actors.
namespace hands {
void capture(void* leaf,ModelPose& m){
    if(!variant::hands(m))return;
    void* callback=field<void*>(leaf,0xe0);
    void* table=callback?field<void*>(callback,0):nullptr;
    void* actor=table&&field<uintptr_t>(table,0x28)==base()+0xddd830?
        field<void*>(callback,0x18):nullptr;
    const auto shape=[&](unsigned side){
        const unsigned index=actor?field<uint8_t>(actor,0x1a28+side):
            field<uint8_t>(data(0x2d03205c),4*side);
        return index<14?unsigned(field<uint8_t>(data(0x19397cc),index)):index;
    };
    variant::tag(m,variant::Hands,shape(0)|(shape(1)<<8));
}
struct Draw;
using Method=void(*)(Draw*,unsigned,void*);
struct Draw {
    const Method* vtable;
    unsigned mask;
    void* leaf;
    void* active;
    uint8_t saved[14];

    static void ignore(Draw*,unsigned,void*){}
    static void opaque(Draw* self,unsigned phase,void* leaf){
        if(self->leaf!=leaf||(phase!=1&&phase!=4))return;
        void* model=field<void*>(leaf,0xf8);
        if(!model||(phase==4?self->active!=model:self->active!=nullptr))return;
        const int32_t offset=field<int32_t>(model,0x38);
        if(!offset)return;
        auto* shapes=static_cast<uint8_t*>(model)+offset;
        if(field<uint32_t>(shapes,4)!=14)return;
        self->active=phase==1?model:nullptr;
        for(unsigned i=0;i<14;++i){
            const auto delta=field<int32_t>(shapes,0x24+16*i);
            if(!delta)continue;
            auto& flags=field<uint8_t>(shapes+delta,0x34);
            if(phase==1){
                self->saved[i]=flags;
                flags=(flags&~2u)|((self->mask&(1u<<i))?0:2);
            }else flags=self->saved[i];
        }
    }
    void apply(void* instance,const ModelPose& m){
        if(!variant::hands(m))return;
        auto& callback=field<void*>(instance,0xe0);
        if(callback&&callback!=this)return;
        static constexpr Method methods[]={ignore,ignore,ignore,ignore,ignore,opaque,ignore,ignore};
        vtable=methods;
        mask=variant::handMask(variant::read(m,variant::Hands,0xffffffff));
        leaf=instance;
        callback=this;
        field<uint8_t>(leaf,0xe8)|=5;
        field<uint16_t>(leaf,0xea)|=0x10;
    }
};
}
