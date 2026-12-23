#include <modrelay/switch.hpp>
#include "visual_clone.hpp"
#include <modrelay/imgui.hpp>

extern "C" void modrelay_main(void*, void*) {
    static constexpr char message[] = "[ZeldaSS_Online] ModRelay loaded.\n";
    modrelay::platform::log(message, sizeof(message) - 1);
    ss::visual::Install();
    // The game's Hub draws with ImGui (title_connection.cpp).
    modrelay::imgui::install();
}

extern "C" [[noreturn]] void modrelay_exception_entry() {
    modrelay::platform::abort("ZeldaSS_Online exception handler called!");
}
