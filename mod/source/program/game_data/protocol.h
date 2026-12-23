#pragma once
#include <modrelay/scene.h>
#include <stdint.h>
#include <stddef.h>
#include <modrelay/players.h>
#define MP_POSE_FORMAT 2u
#define MP_MAX_VISUAL_MODELS 16u
#define MP_MAX_MATRICES 512u
#define MP_MAX_NODES 512u
#define MP_MAX_MATERIALS 32u
#define MP_TEX_SRT_WORDS 25u
#define MP_STATE_WORDS 64u
#define MP_STATE_GEN_MODE 1u
#define MP_STATE_MISC 2u
#define MP_STATE_IND_MTX 4u
#define MP_STATE_MAT_CHAN 8u
#define MP_STATE_TEV_COLOR 16u
#define MP_STATE_DIRTY 32u
#define MP_STATE_ALL 63u
#define MP_STATE_GEN_MODE_OFFSET 0u
#define MP_STATE_MISC_OFFSET 2u
#define MP_STATE_IND_MTX_OFFSET 5u
#define MP_STATE_MAT_CHAN_OFFSET 21u
#define MP_STATE_TEV_COLOR_OFFSET 31u
#define MP_STATE_DIRTY_OFFSET 63u
#define MP_STATE_GEN_MODE_WORDS 2u
#define MP_STATE_MISC_WORDS 3u
#define MP_STATE_IND_MTX_WORDS 16u
#define MP_STATE_MAT_CHAN_WORDS 10u
#define MP_STATE_TEV_COLOR_WORDS 32u
#define MP_STATE_DIRTY_WORDS 1u
#define MP_ARMATURE_OFF 0u
#define MP_ARMATURE_APPLIED 1u
#define MP_ARMATURE_WAITING 2u
#define MP_ARMATURE_MISMATCH 3u
#define MP_ARMATURE_INVALID 4u
#define MP_ARMATURE_RESOURCE_MISSING 5u

/* Value-only, little-endian shared ABI. Resource names identify local assets;
 * guest pointers, GPU texture handles and actor callbacks never cross the wire.
 * Every sequence has one writer: odd while writing, nonzero even when complete. */
typedef struct ModelPose {
    char archive[32],name[48];
    uint32_t matrix_count,node_count,material_count,has_tex_srt,state_mask;
    uint32_t render_matrix[12],scale[3],draw_flags,priorities;
    uint32_t matrices[MP_MAX_MATRICES][12];
    uint32_t matrix_attributes[MP_MAX_MATRICES];
    uint8_t node_visible[MP_MAX_NODES];
    /* Texture SRT values are separate from MatChan lighting and TEV colors.
     * material_state packs GX material display-list bytes as LE value words:
     * GenMode[0..1], Misc[2..4], IndMtx[5..20], MatChan[21..30],
     * TevColor[31..62], and material dirtiness flags[63]. */
    uint32_t material_tex_srt[MP_MAX_MATERIALS][MP_TEX_SRT_WORDS];
    uint32_t material_state[MP_MAX_MATERIALS][MP_STATE_WORDS];
} ModelPose;
typedef struct PoseChannel {
    uint32_t seq,valid,scene,heartbeat,format,source_seq,source_epoch,part_count;
    uint32_t outfit,room,layer,reserved;
    char stage[16];
    uint32_t position_bits[3];
    ModelPose parts[MP_MAX_VISUAL_MODELS];
} PoseChannel;
typedef struct RemoteStatus {
    uint32_t status,scene,outfit;
} RemoteStatus;
typedef struct VisualDiagnostics {
    uint32_t mod_heartbeat;
    uint32_t pose_valid,scene_id,scene_valid;
    uint32_t position_bits[3],part_count,outfit,room,layer;
    char stage[16];
    RemoteStatus remote[MR_BUS_PEERS];
} VisualDiagnostics;
#include "enemy_sync.h"

typedef struct VisualState {
    VisualDiagnostics info;
    PoseChannel local_skeleton;
    struct { uint32_t applied, deaths; } enemies;
} VisualState;
static inline int mp_finite(uint32_t bits) {return (bits&0x7f800000u)!=0x7f800000u;}
static inline int mp_stage_valid(const char* text) {return mr_resource_name(text,16);}
static inline uint32_t mp_scene_id(const char* stage,uint32_t room,uint32_t layer) {
    return mr_scene_id(stage,16,room,layer);
}
static inline int mp_validate_pose(const PoseChannel* p) {
    if(p->valid>1 || p->format!=MP_POSE_FORMAT)return 0;
    if(!p->valid)return p->part_count==0;
    if(!p->source_epoch || !p->source_seq || (p->source_seq&1) || p->reserved ||
       !p->part_count || p->part_count>MP_MAX_VISUAL_MODELS || p->outfit>2 ||
       p->room>255 || p->layer>255 || !mp_stage_valid(p->stage) ||
       p->scene!=mp_scene_id(p->stage,p->room,p->layer))return 0;
    for(unsigned i=0;i<3;i++)if(!mp_finite(p->position_bits[i]))return 0;
    for(unsigned i=0;i<p->part_count;i++) {
        const ModelPose* m=&p->parts[i];
        if(!mr_resource_name(m->archive,32)||!mr_resource_name(m->name,48)||
           !m->matrix_count||m->matrix_count>MP_MAX_MATRICES||
           m->node_count>MP_MAX_NODES||m->material_count>MP_MAX_MATERIALS||m->has_tex_srt>1||(m->state_mask&~MP_STATE_ALL)||
           m->draw_flags&~0x700001ffu||m->priorities>65535)return 0;
        for(unsigned k=0;k<12;k++)if(!mp_finite(m->render_matrix[k]))return 0;
        for(unsigned k=0;k<3;k++)if(!mp_finite(m->scale[k]))return 0;
        for(unsigned j=0;j<m->matrix_count;j++)for(unsigned k=0;k<12;k++)if(!mp_finite(m->matrices[j][k]))return 0;
        for(unsigned j=0;j<m->node_count;j++)if(m->node_visible[j]>1)return 0;
    }
    return 1;
}
#ifdef __cplusplus
static_assert(MP_STATE_MAT_CHAN_OFFSET+MP_STATE_MAT_CHAN_WORDS==MP_STATE_TEV_COLOR_OFFSET,"Chan and TEV ranges contiguous");
static_assert(MP_STATE_TEV_COLOR_OFFSET+MP_STATE_TEV_COLOR_WORDS==MP_STATE_DIRTY_OFFSET,"TEV and dirty ranges contiguous");
static_assert(MP_STATE_DIRTY_OFFSET+MP_STATE_DIRTY_WORDS==MP_STATE_WORDS,"material state range complete");
static_assert(sizeof(VisualState)<4*1024*1024,"bounded visual state");
static_assert(sizeof(PoseChannel)%4==0,"word ABI");
#endif
