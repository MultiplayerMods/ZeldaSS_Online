#pragma once

#include <modrelay/diagnostics.hpp>
#include "game_data/pose_smoothing.hpp"

namespace ss::diagnostics {
inline modrelay::CommonDiagnostics common;
inline modrelay::Readout stage, room, layer, outfit, parts, position;
inline modrelay::Readout enemyUpdates, enemyDeaths;

inline void initialize(mr_config_bus& config, bool compatible) {
    common.define(config, compatible);
    stage.define(config, "diagnostic.stage", MR_CONFIG_STRING);
    room.define(config, "diagnostic.room", MR_CONFIG_INT);
    layer.define(config, "diagnostic.layer", MR_CONFIG_INT);
    outfit.define(config, "diagnostic.outfit", MR_CONFIG_INT);
    parts.define(config, "diagnostic.parts", MR_CONFIG_INT);
    position.define(config, "diagnostic.position", MR_CONFIG_STRING);
    enemyUpdates.define(config, "diagnostic.enemy_updates", MR_CONFIG_INT);
    enemyDeaths.define(config, "diagnostic.enemy_deaths", MR_CONFIG_INT);
}

inline void update(const VisualState& bus, uint64_t tick) {
    if (!common.due(tick, 250u * 19200u)) return;
    const auto& info = bus.info;
    common.detected.flag(info.pose_valid != 0);
    stage.text(info.stage, sizeof(info.stage));
    room.integer(static_cast<int32_t>(info.room));
    layer.integer(static_cast<int32_t>(info.layer));
    outfit.integer(static_cast<int32_t>(info.outfit));
    parts.integer(static_cast<int32_t>(info.part_count));
    modrelay::CommonDiagnostics::position(position, info.pose_valid, info.position_bits);
    for (unsigned i = 0; i < MR_BUS_PEERS; ++i)
        common.remote[i].integer(static_cast<int32_t>(info.remote[i].status));
    enemyUpdates.integer(static_cast<int32_t>(bus.enemies.applied));
    enemyDeaths.integer(static_cast<int32_t>(bus.enemies.deaths));
}
}
