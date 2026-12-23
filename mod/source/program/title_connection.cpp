#include "title_connection.hpp"
#include "relay_settings.hpp"
#include "hub_style.hpp"
#include <modrelay/switch.hpp>
#include <modrelay/imgui.hpp>
#include <modrelay/ui/game_hub.hpp>
#include <modrelay/link.h>
#include <modrelay/native.h>
#include <modrelay/settings.h>
#include <cstdint>
#include <cstring>

namespace ss::connection {
namespace {
constexpr uintptr_t layoutLoad = 0xc30ce8, layoutBuild = 0xb9b388, loadLayoutResource = 0xb9c268;
constexpr uintptr_t pauseWait = 0xd68338, pauseSelect = 0xd6bce8, pauseOut = 0xd6e934;
constexpr uintptr_t pauseOptionsRequested = 0xd5e298;
constexpr uintptr_t pauseOptionsBounds = 0x17f90, pauseSelection = 0x17fa0;
constexpr int pauseOptionsIndex = 38;
constexpr uintptr_t menuUpdate = 0xc14ad0, menuLeave = 0xc1a9e4;
constexpr uintptr_t controls = 0x2bfea68;
constexpr uintptr_t nativeSelect = 0xc2740c, moveCursor = 0xbed97c;
constexpr uintptr_t directionWord = 0x2bf9ea0, cursorManager = 0x1827380;
constexpr int lastSave = 2, optionsIndex = 5, connectionIndex = 6;
constexpr unsigned accept = 0x800, back = 0x400;
constexpr char paneName[] = "N_mrConnect";
constexpr char targetName[] = "B_mrConnect";
constexpr char artName[] = "N_mrButtonArt";
constexpr char lightName[] = "N_mrButtonLight";
// Use private pane names so the game's T_ label localization skips them.
constexpr unsigned captionStates = 2;
constexpr const char* captionNames[captionStates][2] = {
    {"MR_ConnectS", "MR_Connect"},
    {"MR_DisconnectS", "MR_Disconnect"},
};
// The game mounts its save data as "nand" (dNandMgr_c), not "save".
constexpr char saveMount[] = "nand";
// The entry opens the game's Hub (ui/game_hub.hpp): connecting is done there.
constexpr char16_t connectCaption[] = u"Multiplayer";
constexpr char16_t disconnectCaption[] = u"Multiplayer";

#ifdef MODRELAY_NATIVE_TRANSPORT
mr_transport session{};
mr_transport_driver driver{};
mr_link link{};
#endif
// Last server address and settings, in the game's save data.
mr_settings saved{};
bool ready{}, waitRelease{}, enabled{};
// The Hub drawn in the game, in Skyward Sword's look.
hub::Style hubStyle;
bool hubReady{};
bool keyboardDue() {
#ifdef MODRELAY_NATIVE_TRANSPORT
    return mr_link_keyboard_due(&link);
#else
    return false;
#endif
}
void* layoutOwner{};
void* pauseLayout{};
struct PauseButton {
    void* owner{};
    void* pane{};
    void* target{};
    void* art{};
    void* light{};
    void* optionArt{};
    void* optionLight{};
    void* captions[captionStates][2]{};
    float progress{};
    bool focused{};
    unsigned confirmGuardFrames{};
    int consumedDirection{};
} pause;
void* button{};
void* target{};
void* buttonArt{};
void* buttonLight{};
void* captions[captionStates][2]{};
float focusProgress{};
int consumedDirection{};
struct PatchedLayout {
    alignas(16) unsigned char data[0x40000];
    bool ready{};
};
PatchedLayout titleResource{}, pauseResource{};

using modrelay::platform::field;
template<typename T> T load(const unsigned char* bytes) {
    T result{};
    std::memcpy(&result, bytes, sizeof(result));
    return result;
}
template<typename T> void store(unsigned char* bytes, T value) {
    std::memcpy(bytes, &value, sizeof(value));
}
bool tag(const unsigned char* section, const char* name) {
    return std::memcmp(section, name, 4) == 0;
}
bool named(const unsigned char* section, size_t size, const char* name) {
    return size >= 28 && std::strncmp(reinterpret_cast<const char*>(section + 12), name, 16) == 0;
}
void namePane(unsigned char* section, const char* name) {
    std::memset(section + 12, 0, 16);
    std::memcpy(section + 12, name, std::strlen(name));
}

template<size_t Count>
size_t copyCaption(unsigned char* destination, const unsigned char* source, size_t size,
                   const char* name, const char16_t (&text)[Count], bool visible) {
    std::memcpy(destination, source, size);
    namePane(destination, name);
    destination[8] = static_cast<unsigned char>((destination[8] & ~1u) | visible);
    store(destination + 4, static_cast<uint32_t>(size + sizeof(text)));
    store(destination + 0x44, 180.0f);
    store(destination + 0x4c, static_cast<uint16_t>(sizeof(text)));
    store(destination + 0x4e, static_cast<uint16_t>(sizeof(text)));
    std::memcpy(destination + size, text, sizeof(text));
    return size + sizeof(text);
}

// Duplicate the complete Options pane branch within the same layout so its
// materials, font and parent clipping stay owned by the normal layout loader.
const unsigned char* addButton(const unsigned char* original, bool pauseMenu) {
    const char* sourcePane = pauseMenu ? "N_options_00" : "N_titleOptn_00";
    const char* sourceTarget = pauseMenu ? "B_options_00" : "B_titleOptn_00";
    const char* sourceArt = pauseMenu ? "N_btn_00" : "N_btn_05";
    const char* sourceShadow = pauseMenu ? "T_optionsS_00" : "T_titleOptnS_00";
    if (!original || !tag(original, "TYLR") || load<uint16_t>(original + 4) != 0xfeff)
        return original;
    auto& resource = pauseMenu ? pauseResource : titleResource;
    auto& layoutBuffer = resource.data;
    const size_t size = load<uint32_t>(original + 8);
    const size_t header = load<uint16_t>(original + 12);
    const unsigned count = load<uint16_t>(original + 14);
    if (header != 16 || size < header || size > sizeof(layoutBuffer)) return original;
    // Native panes retain references to sections in the layout after Build.
    // Once handed to the game, this resource must stay intact across reloads.
    if (resource.ready) return layoutBuffer;
    size_t start = 0, finish = 0, pos = header;
    unsigned depth = 0;
    for (unsigned i = 0; i < count && pos + 8 <= size; ++i) {
        const auto* part = original + pos;
        const size_t length = load<uint32_t>(part + 4);
        if (length < 8 || length > size - pos) return original;
        if (!start && tag(part, "1nap") && named(part, length, sourcePane)) {
            start = pos;
        } else if (start && tag(part, "1sap")) {
            ++depth;
        } else if (start && tag(part, "1eap") && depth && --depth == 0) {
            finish = pos + length;
            break;
        }
        pos += length;
    }
    if (!finish) return original;

    std::memcpy(layoutBuffer, original, finish);
    size_t out = finish;
    unsigned added = 0, labels = 0;
    for (pos = start; pos < finish;) {
        const auto* part = original + pos;
        const size_t length = load<uint32_t>(part + 4);
        pos += length;
        if (tag(part, "1dsu")) continue; // The original caption uses localization metadata.
        if (tag(part, "1txt")) {
            if (labels >= 2 || length < 0x74 || load<uint32_t>(part + 0x58) != length ||
                captionStates * length + sizeof(connectCaption) + sizeof(disconnectCaption) >
                sizeof(layoutBuffer) - out)
                return original;
            const unsigned layer = named(part, length, sourceShadow) ? 0 : 1;
            out += copyCaption(layoutBuffer + out, part, length, captionNames[0][layer],
                               connectCaption, true);
            out += copyCaption(layoutBuffer + out, part, length, captionNames[1][layer],
                               disconnectCaption, false);
            ++labels;
            added += captionStates;
            continue;
        }
        if (length > sizeof(layoutBuffer) - out) return original;
        auto* copy = layoutBuffer + out;
        std::memcpy(copy, part, length);
        if (part == original + start) {
            if (length < 0x4c) return original;
            namePane(copy, paneName);
            copy[10] = 255;
            store(copy + 0x24, 0.0f);
            copy[8] &= ~1u;
        } else if (named(part, length, sourceTarget)) {
            namePane(copy, targetName);
            if (pauseMenu && length >= 0x4c) store(copy + 0x24, 0.0f);
        } else if (named(part, length, sourceArt)) {
            namePane(copy, artName);
            if (pauseMenu && length >= 0x4c) store(copy + 0x24, 0.0f);
        } else if (named(part, length, "N_on_03")) {
            namePane(copy, lightName);
        } else if (tag(part, "1nap") || tag(part, "1cip") || tag(part, "1dnb")) {
            char name[] = "MR_Pane_00";
            name[8] = static_cast<char>('0' + added / 10);
            name[9] = static_cast<char>('0' + added % 10);
            if (length < 28 || added >= 100) return original;
            namePane(copy, name);
        }
        out += length;
        ++added;
    }
    if (labels != 2 || count + added > 0xffff || size - finish > sizeof(layoutBuffer) - out) return original;
    std::memcpy(layoutBuffer + out, original + finish, size - finish);
    store(layoutBuffer + 8, static_cast<uint32_t>(out + size - finish));
    store(layoutBuffer + 14, static_cast<uint16_t>(count + added));
    resource.ready = true;
    return layoutBuffer;
}

void* findPane(void* root, const char* name) {
    if (!root) return nullptr;
    using FindPane = void* (*)(void*, const char*, bool);
    return field<FindPane>(field<void*>(root, 0), 0x70)(root, name, true);
}
void* pane(void* menu, const char* name) {
    return findPane(field<void*>(menu, 0xb8), name);
}
void show(void* p, bool visible) {
    if (!p) return;
    auto& flags = field<uint8_t>(p, 0xeb);
    flags = static_cast<uint8_t>((flags & ~1u) | visible);
}
template<typename T> T& mainField(uintptr_t offset) {
    return *reinterpret_cast<T*>(modrelay::platform::main_base() + offset);
}
void updateCaptions(void* (&labels)[captionStates][2]) {
    // The Multiplayer caption, even while connected.
    for (unsigned layer = 0; layer < 2; ++layer)
        for (unsigned state = 0; state < captionStates; ++state)
            show(labels[state][layer], state == 0);
}
void animateFocus(void* art, void* light, float& progress, bool selected,
                  float width = 1.0f, float height = 1.0f) {
    constexpr float step = 0.2f;
    progress += selected ? step : -step;
    if (progress < 0.0f) progress = 0.0f;
    if (progress > 1.0f) progress = 1.0f;

    const float scale = 1.0f + 0.1f * progress;
    if (art) {
        field<float>(art, 0x70) = width * scale;
        field<float>(art, 0x74) = height * scale;
    }
    if (light)
        field<uint8_t>(light, 0xe8) = static_cast<uint8_t>(255.0f * progress);
}
void selectNativePane(void* menu, void* bounds) {
    auto* cursor = mainField<void*>(cursorManager);
    if (!cursor || !bounds) return;
    field<uint8_t>(cursor, 0xa48) = field<uint8_t>(menu, 0x125);
    field<void*>(cursor, 0xa40) = bounds;
    using Move = void (*)(void*);
    modrelay::platform::main_function<Move>(moveCursor)(
        static_cast<unsigned char*>(cursor) + 0x360);
}
// Without the game's Hub (no ImGui: no NVN found), the Hub DLL alone
// connects and the entries stay hidden.
bool hubConnected() {
    return !hubReady;
}
void restoreTitleSelection(void* menu, void* option) {
    auto& selected = field<int32_t>(menu, 0x5de4);
    if (selected != connectionIndex) return;
    selected = field<int32_t>(menu, 0x5de0) = optionsIndex;
    selectNativePane(menu, option);
    consumedDirection = 0;
    waitRelease = false;
    animateFocus(buttonArt, buttonLight, focusProgress, false);
}
void activate() {
    if (hubReady) {
        modrelay::ui::game_hub::open();
        return;
    }
}

MODRELAY_HOOK_TRAMPOLINE(BuildLayout) {
    static bool Callback(void* self, const unsigned char* data, void* accessor) {
        const bool titleMenu = layoutOwner && self == static_cast<unsigned char*>(layoutOwner) + 0x98;
        const bool pauseMenu = self == pauseLayout;
        return Orig(self, titleMenu || pauseMenu ? addButton(data, pauseMenu) : data, accessor);
    }
};
MODRELAY_HOOK_TRAMPOLINE(LoadLayoutResource) {
    static bool Callback(void* self, const char* resource, void* archive) {
        if (!resource || std::strcmp(resource, "pause_00.brlyt") != 0)
            return Orig(self, resource, archive);
        auto* old = pauseLayout;
        pauseLayout = static_cast<unsigned char*>(self) + 0x20;
        const auto result = Orig(self, resource, archive);
        pauseLayout = old;
        return result;
    }
};
void hidePauseButton(void* self) {
    if (self != pause.owner) return;
    show(pause.pane, false);
    if (pause.focused)
        selectNativePane(self, field<void*>(self, pauseOptionsBounds));
    pause = {};
}

MODRELAY_HOOK_TRAMPOLINE(PauseSelect) {
    static void Callback(void* self) {
        hidePauseButton(self);
        Orig(self);
    }
};
MODRELAY_HOOK_TRAMPOLINE(PauseOut) {
    static void Callback(void* self) {
        hidePauseButton(self);
        Orig(self);
    }
};
MODRELAY_HOOK_TRAMPOLINE(PauseOptionsRequested) {
    static bool Callback(void* manager) {
        // Reject the stock Options action before it changes the pause state.
        if (pause.owner && field<void*>(manager, 0xbf8) == pause.owner &&
            (pause.focused || pause.confirmGuardFrames))
            return false;
        return Orig(manager);
    }
};
MODRELAY_HOOK_TRAMPOLINE(PauseWait) {
    static void Callback(void* self) {
        if (pause.owner != self) {
            pause = {};
            pause.owner = self;
            pause.pane = pane(self, paneName);
            pause.target = pane(self, targetName);
            pause.art = pane(self, artName);
            pause.light = pane(self, lightName);
            auto* optionRoot = pane(self, "N_options_00");
            pause.optionArt = findPane(optionRoot, "N_btn_00");
            pause.optionLight = findPane(optionRoot, "N_on_03");
            for (unsigned state = 0; state < captionStates; ++state)
                for (unsigned layer = 0; layer < 2; ++layer)
                    pause.captions[state][layer] = pane(self, captionNames[state][layer]);
        }
        auto* option = field<void*>(self, pauseOptionsBounds);
        if (!pause.pane || !pause.target || !option) return Orig(self);
        const bool visible = !hubConnected() && (field<uint8_t>(option, 0xeb) & 1u);
        show(pause.pane, visible);
        if (!visible) {
            auto* cursor = mainField<void*>(cursorManager);
            if (pause.focused || (cursor && field<void*>(cursor, 0xa40) == pause.target))
                selectNativePane(self, option);
            pause.focused = false;
            pause.confirmGuardFrames = 0;
            pause.consumedDirection = 0;
            animateFocus(pause.art, pause.light, pause.progress, false, 0.7f, 0.73f);
            return Orig(self);
        }
        updateCaptions(pause.captions);

        auto* input = mainField<void*>(controls);
        if (!input) return Orig(self);
        auto& direction = mainField<int32_t>(directionWord);
        auto& pressed = field<unsigned>(input, 0x2c);
        const auto selection = field<int32_t>(self, pauseSelection);
        auto* cursor = mainField<void*>(cursorManager);
        if (!direction) pause.consumedDirection = 0;
        const bool freshDirection = direction && direction != pause.consumedDirection;
        const bool guardingConfirmation = pause.confirmGuardFrames != 0;

        bool suppressDirection = direction && direction == pause.consumedDirection;
        if (!guardingConfirmation && !pause.focused && freshDirection && direction == 3 &&
            (selection == pauseOptionsIndex || (cursor && field<void*>(cursor, 0xa40) == option))) {
            pause.focused = true;
            pause.consumedDirection = direction;
            suppressDirection = true;
        } else if (pause.focused && freshDirection) {
            if (direction == 7 || direction == 1 || direction == 2 || direction == 8) {
                pause.focused = false;
                if (direction == 7) {
                    pause.consumedDirection = direction;
                    suppressDirection = true;
                }
            }
        }
        const bool activateConnection = pause.focused && !guardingConfirmation && !keyboardDue() &&
                                        !modrelay::ui::game_hub::is_open() && (pressed & accept);
        if (activateConnection) {
            pause.focused = false;
            pause.confirmGuardFrames = 3;
        }
        if (pause.focused && (pressed & back)) pause.focused = false;
        if (!pause.focused && cursor && field<void*>(cursor, 0xa40) == pause.target)
            selectNativePane(self, option);

        const auto originalDirection = direction;
        const auto originalPressed = pressed;
        if (pause.focused || suppressDirection) direction = 0;
        if (activateConnection || guardingConfirmation) pressed &= ~(accept | back);
        Orig(self);
        direction = originalDirection;
        pressed = originalPressed;

        if (activateConnection) {
            activate();
        } else if (guardingConfirmation && pause.owner == self) {
            // Discard the applet's confirmation edge for a bounded number of
            // updates. Keep native input processing and animations running.
            --pause.confirmGuardFrames;
        }

        // A native state transition can clear the stored panes during Orig.
        if (pause.owner != self) return;
        animateFocus(pause.art, pause.light, pause.progress, pause.focused, 0.7f, 0.73f);
        if (!pause.focused) return;
        if (pause.optionLight) field<uint8_t>(pause.optionLight, 0xe8) = 0;
        if (pause.optionArt) {
            field<float>(pause.optionArt, 0x70) = 0.7f;
            field<float>(pause.optionArt, 0x74) = 0.73f;
        }
        selectNativePane(self, pause.target);
    }
};
MODRELAY_HOOK_TRAMPOLINE(LoadMenu) {
    static uintptr_t Callback(void* self, void* archive) {
        button = target = buttonArt = buttonLight = nullptr;
        std::memset(captions, 0, sizeof(captions));
        focusProgress = 0.0f;
        consumedDirection = 0;
        waitRelease = false;
        layoutOwner = self;
        const auto result = Orig(self, archive);
        layoutOwner = nullptr;
        return result;
    }
};
MODRELAY_HOOK_TRAMPOLINE(LeaveMenu) {
    static void Callback(void* self) {
        show(pane(self, paneName), false);
        button = target = buttonArt = buttonLight = nullptr;
        std::memset(captions, 0, sizeof(captions));
        focusProgress = 0.0f;
        consumedDirection = 0;
        waitRelease = false;
        Orig(self);
    }
};
MODRELAY_HOOK_TRAMPOLINE(SelectMenu) {
    static int Callback(void* menu) {
        if (!button) {
            button = pane(menu, paneName);
            target = pane(menu, targetName);
            buttonArt = pane(menu, artName);
            buttonLight = pane(menu, lightName);
            for (unsigned state = 0; state < captionStates; ++state)
                for (unsigned layer = 0; layer < 2; ++layer)
                    captions[state][layer] = pane(menu, captionNames[state][layer]);
        }
        if (!button || !target) return Orig(menu);
        auto* option = field<void*>(menu, 0x2678);
        const bool visible = !hubConnected() && option && (field<uint8_t>(option, 0xeb) & 1u);
        show(button, visible);
        if (!visible) {
            restoreTitleSelection(menu, option);
            return Orig(menu);
        }
        updateCaptions(captions);

        auto& selected = field<int32_t>(menu, 0x5de4);
        auto& previous = field<int32_t>(menu, 0x5de0);
        const int nativeDirection = mainField<int32_t>(directionWord);
        if (!nativeDirection) consumedDirection = 0;
        if (nativeDirection && nativeDirection == consumedDirection) {
            animateFocus(buttonArt, buttonLight, focusProgress, selected == connectionIndex);
            return selected == connectionIndex ? -1 : selected;
        }
        const int direction = nativeDirection;
        const bool down = direction >= 4 && direction <= 6;
        const bool up = direction == 1 || direction == 2 || direction == 8;
        const bool right = direction == 3;
        const bool left = direction == 7;
        if (selected == connectionIndex) {
            if (!waitRelease && (up || left)) {
                consumedDirection = direction;
                selected = previous = up ? lastSave : optionsIndex;
                animateFocus(buttonArt, buttonLight, focusProgress, false);
                selectNativePane(menu, field<void*>(menu, 0x2650 + selected * sizeof(void*)));
                return selected;
            }
            selectNativePane(menu, target);
            animateFocus(buttonArt, buttonLight, focusProgress, true);
            // The stock animation table contains only stock buttons.
            return -1;
        }
        if ((selected == lastSave && down) || (selected == optionsIndex && right)) {
            consumedDirection = direction;
            selected = previous = connectionIndex;
            animateFocus(buttonArt, buttonLight, focusProgress, true);
            selectNativePane(menu, target);
            return -1;
        }
        animateFocus(buttonArt, buttonLight, focusProgress, false);
        return Orig(menu);
    }
};
MODRELAY_HOOK_TRAMPOLINE(UpdateMenu) {
    static void Callback(void* manager) {
        auto* menu = field<void*>(manager, 0x638);
        if (hubConnected() && menu && target) {
            show(button, false);
            restoreTitleSelection(menu, field<void*>(menu, 0x2678));
            return Orig(manager);
        }
        if (!menu || !target || field<uint32_t>(manager, 0x29e8) != 0 ||
            field<int32_t>(menu, 0x5de4) != connectionIndex) return Orig(manager);
        auto* input = mainField<void*>(controls);
        if (!input) return;
        const auto pressed = field<unsigned>(input, 0x2c);
        if (waitRelease) {
            if (!(field<unsigned>(input, 0x28) & (accept | back)))
                waitRelease = false;
        } else if ((pressed & accept) && !modrelay::ui::game_hub::is_open()) {
            activate();
            waitRelease = true;
        } else if (pressed & back) {
            field<int32_t>(menu, 0x5de4) = field<int32_t>(menu, 0x5de0) = optionsIndex;
            selectNativePane(menu, field<void*>(menu, 0x2678));
        }
    }
};
}

#ifdef MODRELAY_NATIVE_TRANSPORT
mr_transport& transport() { return session; }
#endif

mr_transport_mode mode() {
#ifdef MODRELAY_NATIVE_TRANSPORT
    // The link thread changes the mode.
    return __atomic_load_n(&session.mode, __ATOMIC_ACQUIRE);
#else
    return MR_TRANSPORT_MEMORY;
#endif
}

uint32_t self() {
#ifdef MODRELAY_NATIVE_TRANSPORT
    return __atomic_load_n(&session.self, __ATOMIC_ACQUIRE);
#else
    return 0;
#endif
}

bool initialize(void* rx, void* tx, uint32_t capacity) {
    saved.storage = mr_switch_storage_driver(saveMount);
    saved.name = "modrelay.bin";
    saved.config = &settings::config;
#ifdef MODRELAY_NATIVE_TRANSPORT
    driver = mr_switch_transport_driver();
    ready = mr_transport_init(&session, &driver, rx, tx, capacity) &&
        mr_transport_set_source_title(&session, "Skyward Sword HD");
    if (ready) mr_transport_bind_nickname(&session, settings::system_nickname_slot);
#if MODRELAY_CHAT
    if (ready) mr_transport_bind_chat(&session, &settings::chat);
#endif
    // Socket calls do not block here: the game thread owns the transport.
    mr_link_init(&link, &session, settings::session_slot, nullptr);
    mr_settings_bind_link(&saved, &link);
#else
    (void)rx, (void)tx, (void)capacity;
    ready = true;
#endif
    // The game's Hub, where ImGui draws over the game.
#if defined(MODRELAY_IMGUI)
    modrelay::ui::game_hub::Setup hub{nullptr, &settings::config,
#ifdef MODRELAY_NATIVE_TRANSPORT
                                      &link,
#else
                                      nullptr,
#endif
                                      &hubStyle, "fr",
#if MODRELAY_CHAT
                                      settings::chat.magic[0] ? &settings::chat : nullptr,
#else
                                      nullptr,
#endif
                                      mr_switch_text_keyboard,
                                      settings::remote.magic[0] ? &settings::remote : nullptr};
    hubReady = ready && modrelay::ui::game_hub::initialize(hub) && modrelay::imgui::add_draw(modrelay::ui::game_hub::draw);
#endif
    return ready;
}

void install() {
    using modrelay::platform::main_matches;
#if !defined(MODRELAY_NATIVE_TRANSPORT) && !defined(MODRELAY_IMGUI)
    // Only the Hub DLL connects, and no game's Hub opens: the entries have nothing to do.
    return;
#endif
    if (!ready || !main_matches(layoutLoad, 0xd10203ffu) ||
        !main_matches(layoutBuild, 0xd10343ffu) || !main_matches(menuUpdate, 0xd10203ffu) ||
        !main_matches(menuLeave, 0xf9532808u) || !main_matches(nativeSelect, 0xf81c0ff7u) ||
        !main_matches(moveCursor, 0xd10303ffu)) return;
    BuildLayout::InstallAtOffset(layoutBuild);
    LoadMenu::InstallAtOffset(layoutLoad);
    LeaveMenu::InstallAtOffset(menuLeave);
    SelectMenu::InstallAtOffset(nativeSelect);
    UpdateMenu::InstallAtOffset(menuUpdate);
    if (main_matches(loadLayoutResource, 0xd10403ffu) && main_matches(pauseWait, 0xd10243ffu) &&
        main_matches(pauseSelect, 0xa9bb67fau) && main_matches(pauseOut, 0xa9bb67fau) &&
        main_matches(pauseOptionsRequested, 0xa9bd57f6u)) {
        LoadLayoutResource::InstallAtOffset(loadLayoutResource);
        PauseOptionsRequested::InstallAtOffset(pauseOptionsRequested);
        PauseWait::InstallAtOffset(pauseWait);
        PauseSelect::InstallAtOffset(pauseSelect);
        PauseOut::InstallAtOffset(pauseOut);
    }
    enabled = true;
}

void tick() {
    if (!enabled) return;
#ifdef MODRELAY_NATIVE_TRANSPORT
    // Keyboard here, sockets on the link thread; the game's Hub shows the outcome.
    mr_switch_link_update(&link);
#endif
    mr_settings_update(&saved);
#if defined(MODRELAY_IMGUI)
    // The keyboard the game's Hub asked for (a message, a name).
    if (hubReady) modrelay::ui::game_hub::update();
#endif
}
}
