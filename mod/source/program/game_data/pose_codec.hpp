#pragma once

#include <modrelay/pose_codec.hpp>
#include "protocol.h"

namespace pose_codec {
// After the pose header: each active model's bones, visibility and material values.
struct Codec {
template<bool Write, class Model>
static bool model(modrelay::ByteBuffer<Write>& wire, Model& model) {
    auto* prefix = reinterpret_cast<typename modrelay::ByteBuffer<Write>::ValueByte*>(&model);
    if (!wire.transfer(prefix, offsetof(ModelPose, matrices)) ||
        !model.matrix_count || model.matrix_count > MP_MAX_MATRICES ||
        model.node_count > MP_MAX_NODES || model.material_count > MP_MAX_MATERIALS ||
        model.has_tex_srt > 1 || (model.state_mask & ~MP_STATE_ALL) ||
        !wire.transfer(model.matrices, model.matrix_count) ||
        !wire.transfer(model.matrix_attributes, model.matrix_count) ||
        !wire.transfer(model.node_visible, model.node_count)) return false;
    return (!model.has_tex_srt || wire.transfer(model.material_tex_srt, model.material_count)) &&
        (!model.state_mask || wire.transfer(model.material_state, model.material_count));
}

static bool valid(const PoseChannel& pose) { return mp_validate_pose(&pose); }
};

inline size_t encode(uint8_t* bytes, size_t capacity, const PoseChannel& pose) {
    return modrelay::pose_codec::encode<Codec>(bytes, capacity, pose);
}

inline bool decode(const uint8_t* bytes, size_t size, PoseChannel& pose) {
    return modrelay::pose_codec::decode<Codec>(bytes, size, pose);
}
}
