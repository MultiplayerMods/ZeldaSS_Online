#pragma once
#include <modrelay/matrix_blend.h>
#include "protocol.h"
#include <cstring>

static inline bool mp_is_loftwing(const ModelPose& m){
    return !std::strcmp(m.archive,"Bird_Link")&&!std::strcmp(m.name,"BirdLink");
}
static inline bool mp_same_visual_scene(const PoseChannel& a,const PoseChannel& b){
    return a.scene==b.scene&&a.room==b.room&&a.layer==b.layer&&
        !std::memcmp(a.stage,b.stage,sizeof(a.stage));
}
// Called once at the end of a native frame, after both actors had their draw
// opportunity. The caller verifies the live rider relationship. Preserve the
// output's odd write sequence until the caller atomically publishes it.
static inline bool mp_compose_visual_frame(PoseChannel& output,
        const PoseChannel& link,const PoseChannel* bird){
    if(!link.valid||!link.part_count||link.part_count>MP_MAX_VISUAL_MODELS){
        output.valid=0;output.part_count=0;return false;
    }
    std::memcpy(reinterpret_cast<unsigned char*>(&output)+sizeof(output.seq),
                reinterpret_cast<const unsigned char*>(&link)+sizeof(link.seq),offsetof(PoseChannel,parts)-sizeof(link.seq)+link.part_count*sizeof(ModelPose));
    if(bird&&bird->valid&&bird->part_count==1&&bird->heartbeat==link.heartbeat&&
       bird->source_epoch==link.source_epoch&&mp_same_visual_scene(link,*bird)&&
       mp_is_loftwing(bird->parts[0])&&output.part_count<MP_MAX_VISUAL_MODELS){
        std::memcpy(&output.parts[output.part_count++],&bird->parts[0],sizeof(ModelPose));
    }
    return true;
}

static inline bool mp_hold_crawl(bool crawling,bool liveBody,bool previousInScene){
    return crawling&&!liveBody&&previousInScene;
}

// Keep the cached joint pose while moving its world-space matrices with Link.
// Both the actor root and all model/skin matrices use the same world space.
static inline void mp_move_held_pose(PoseChannel& output,const PoseChannel& held,
                                    const uint32_t* liveRoot){
    const auto* heldRoot=held.parts[0].render_matrix;
    const float ax=mr_float(heldRoot[2]),az=mr_float(heldRoot[10]);
    const float bx=mr_float(liveRoot[2]),bz=mr_float(liveRoot[10]);
    const float headingLength=(ax*ax+az*az)*(bx*bx+bz*bz);
    if(!(headingLength>1e-8f&&headingLength<1e8f)||
       !mp_finite(liveRoot[3])||!mp_finite(liveRoot[7])||!mp_finite(liveRoot[11]))return;
    const float inv=mr_inverse_sqrt(headingLength);
    const float cosine=(ax*bx+az*bz)*inv,sine=(az*bx-ax*bz)*inv;
    const float ox=mr_float(heldRoot[3]),oy=mr_float(heldRoot[7]),oz=mr_float(heldRoot[11]);
    const float nx=mr_float(liveRoot[3]),ny=mr_float(liveRoot[7]),nz=mr_float(liveRoot[11]);
    const auto moveMatrix=[&](uint32_t* out,const uint32_t* in){
        for(unsigned i=0;i<3;i++){
            const float x=mr_float(in[i]),z=mr_float(in[8+i]);
            out[i]=mr_bits(cosine*x+sine*z);
            out[4+i]=in[4+i];
            out[8+i]=mr_bits(cosine*z-sine*x);
        }
        const float dx=mr_float(in[3])-ox,dz=mr_float(in[11])-oz;
        out[3]=mr_bits(nx+cosine*dx+sine*dz);
        out[7]=mr_bits(ny+(mr_float(in[7])-oy));
        out[11]=mr_bits(nz+cosine*dz-sine*dx);
    };
    for(unsigned i=0;i<held.part_count;i++){
        auto& out=output.parts[i];const auto& in=held.parts[i];
        moveMatrix(out.render_matrix,in.render_matrix);
        for(unsigned bone=0;bone<in.matrix_count;bone++)moveMatrix(out.matrices[bone],in.matrices[bone]);
    }
    for(unsigned i=0;i<3;i++)output.position_bits[i]=liveRoot[i*4+3];
}
