#pragma once
#include <modrelay/config.hpp>
#include <modrelay/options.h>
#include <modrelay/nickname.h>
#include <modrelay/language.h>
#include <modrelay/remote.h>
#if MODRELAY_CHAT
#include <modrelay/chat.h>
#endif
#include <cstring>
#include "game_data/enemy_catalog.h"
#include "relay_diagnostics.hpp"

namespace ss::settings {
inline mr_config_bus config{};
inline mr_config_slot* enemy_enabled_slot{};
inline mr_config_slot* session_slot{};
// The name announced to the others, and the player's own choice of it.
inline mr_config_slot* system_nickname_slot{};
inline mr_config_slot* custom_nickname_slot{};
// The language of the game's Hub, the player's choice.
inline mr_config_slot* language_slot{};
inline mr_config_slot* raw_poses_slot{};
inline mr_config_slot* actor_slots[MP_ENEMY_CATALOG_COUNT]{};
inline bool enemy_enabled = true;
inline mr_config_slot* linkle_slot{};
inline bool linkle = false;
inline bool raw_poses = false;
inline uint32_t actor_selection = MP_ENEMY_DEFAULT_SELECTION;
inline uint32_t session = 0;
#if MODRELAY_CHAT
// The session's chat, shared with the Hub DLL through memory.
inline mr_chat chat{};
#endif
// What a remote Hub (RemoteHub) is driven through, from the game's Hub.
inline mr_remote remote{};

inline void initialize(bool compatible) {
    mr_config_init(&config, "zelda-ss-hd");
    enemy_enabled_slot = mr_config_define(&config, "enemy.sync", MR_CONFIG_BOOL, mr_config_bool(enemy_enabled));
    session_slot = mr_config_define(&config, MR_SESSION_KEY, MR_CONFIG_INT, mr_config_int(0));
    raw_poses_slot = mr_config_define(&config, "diagnostic.raw_poses", MR_CONFIG_BOOL, mr_config_bool(raw_poses));
    for (unsigned i = 0; i < MP_ENEMY_CATALOG_COUNT; ++i) {
        char key[MP_ENEMY_CONFIG_KEY_SIZE];
        mp_enemy_config_key(mp_enemy_catalog[i].type, key);
        actor_slots[i] = mr_config_define(&config, key, MR_CONFIG_BOOL,
                                         mr_config_bool(mp_enemy_catalog[i].default_enabled != 0));
    }
    linkle_slot = mr_config_define(&config, "character.linkle", MR_CONFIG_BOOL, mr_config_bool(linkle));
    diagnostics::initialize(config, compatible);
    system_nickname_slot = compatible ? mr_profile_define_custom(&config, &custom_nickname_slot) : nullptr;
    language_slot = compatible ? mr_language_define(&config, MR_LANGUAGE_ENGLISH) : nullptr;
#if MODRELAY_CHAT
    if (compatible) mr_chat_init(&chat, &config);
#endif
    if (compatible) mr_remote_init(&remote, &config);
    mr_config_seal(&config);
}

// The Hub DLL's requests and the game's Hub's changes (mr_option_take), alike.
inline void update() {
    mr_switch_publish_nickname(system_nickname_slot, custom_nickname_slot);
    mr_language_update(language_slot);
    mr_config_value value{};
    if (mr_config_take(session_slot, &value)) {
        session = value.integer > 0 ? static_cast<uint32_t>(value.integer) : 0;
        mr_config_publish(session_slot, mr_config_int(static_cast<int32_t>(session)));
    }
    if (mr_option_take(enemy_enabled_slot, &value)) {
        enemy_enabled = value.boolean != 0;
        mr_config_publish(enemy_enabled_slot, value);
    }
    if (mr_option_take(linkle_slot, &value)) {
        linkle = value.boolean != 0;
        mr_config_publish(linkle_slot, value);
    }
    if (mr_option_take(raw_poses_slot, &value)) {
        raw_poses = value.boolean != 0;
        mr_config_publish(raw_poses_slot, value);
    }
    for (unsigned i = 0; i < MP_ENEMY_CATALOG_COUNT; ++i) {
        if (!mr_option_take(actor_slots[i], &value)) continue;
        const uint32_t bit = 1u << i;
        if (value.boolean) actor_selection |= bit;
        else actor_selection &= ~bit;
        mr_config_publish(actor_slots[i], value);
    }
}
}
