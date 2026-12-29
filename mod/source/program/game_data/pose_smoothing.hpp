#pragma once
#include <modrelay/matrix_blend.h>
#include "protocol.h"
#include <modrelay/pose_playout.hpp>
#include <cstring>

// Only populated fields are consumed by rendering and the interpolator.
inline void copyActivePose(PoseChannel& target, const PoseChannel& source) {
    std::memcpy(&target, &source, offsetof(PoseChannel, parts));
    for (unsigned i = 0; i < source.part_count; ++i) {
        auto& out = target.parts[i];
        const auto& in = source.parts[i];
        std::memcpy(&out, &in, offsetof(ModelPose, matrices));
        std::memcpy(out.matrices, in.matrices, in.matrix_count * sizeof(in.matrices[0]));
        std::memcpy(out.matrix_attributes, in.matrix_attributes,
                    in.matrix_count * sizeof(in.matrix_attributes[0]));
        std::memcpy(out.node_visible, in.node_visible, in.node_count);
        if (in.has_tex_srt)
            std::memcpy(out.material_tex_srt, in.material_tex_srt,
                        in.material_count * sizeof(in.material_tex_srt[0]));
        if (in.state_mask)
            std::memcpy(out.material_state, in.material_state,
                        in.material_count * sizeof(in.material_state[0]));
    }
}

// Keep the SDK's bounded adaptive delay and allow a 15 Hz update its
// full segment (~67 ms) when a delayed packet has emptied the queue.
struct PoseSmoother : modrelay::PosePlayout<PoseChannel, PoseSmoother> {
    static constexpr uint64_t initial_frame_ticks=NominalFrameTicks;
    static constexpr bool adaptive_delay=true, short_underrun=false;
    static void copy(PoseChannel& to,const PoseChannel& from){copyActivePose(to,from);}
    static bool compatible(const ModelPose& a,const ModelPose& b){
        return !std::strcmp(a.archive,b.archive)&&!std::strcmp(a.name,b.name)&&
            a.matrix_count==b.matrix_count&&a.node_count==b.node_count&&
            a.material_count==b.material_count&&a.has_tex_srt==b.has_tex_srt;
    }
    static bool follows(const PoseChannel& previous,const PoseChannel& p){
        if(!p.valid||!previous.valid||p.source_epoch!=previous.source_epoch||
           p.outfit!=previous.outfit||p.scene!=previous.scene||p.room!=previous.room||
           p.layer!=previous.layer||p.part_count!=previous.part_count||
           std::memcmp(p.stage,previous.stage,16))return false;
        float distance=0;
        for(unsigned i=0;i<3;i++){
            float d=mr_float(p.position_bits[i])-mr_float(previous.position_bits[i]);
            distance+=d*d;
        }
        if(distance>500.0f*500.0f)return false;
        for(unsigned i=0;i<p.part_count;i++)if(!compatible(previous.parts[i],p.parts[i]))return false;
        return true;
    }
    static uint32_t frames(const PoseChannel& previous,const PoseChannel& p){return p.heartbeat-previous.heartbeat;}
    static void blend(PoseChannel& display,const PoseChannel& b,float t){
        for(unsigned i=0;i<display.part_count;i++){
            auto& d=display.parts[i];const auto& s=b.parts[i];
            mr_blend_rows(d.render_matrix,s.render_matrix,t);
            for(unsigned j=0;j<d.matrix_count;j++)mr_blend_rows(d.matrices[j],s.matrices[j],t);
            for(unsigned j=0;j<3;j++)d.scale[j]=mr_bits(mr_float(d.scale[j])+(mr_float(s.scale[j])-mr_float(d.scale[j]))*t);
        }
        for(unsigned i=0;i<3;i++)display.position_bits[i]=mr_bits(mr_float(display.position_bits[i])+
            (mr_float(b.position_bits[i])-mr_float(display.position_bits[i]))*t);
    }
};
