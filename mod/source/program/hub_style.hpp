#pragma once
// The Hub drawn in Skyward Sword HD, in the look of the game's own menus: the
// teal band and gold plaque of the pause screens, wooden rows with their value
// on the right, gold brackets on the chosen row, and the parchment box that
// describes it.
#include <modrelay/ui/game_style.hpp>
#include <imgui.h>

namespace ss::hub {

class Style final : public modrelay::ui::Style {
public:
    // Cinzel and Manrope; loaded from the SDK's on the first frame when null.
    ImFont* title_font = nullptr;
    ImFont* body_font = nullptr;

    void frame(modrelay::ui::Frame& frame) override;
    void section(const char* title) override;
    void end_section() override;
    void separator() override;
    bool begin_pages() override;
    bool page(const char* label) override;
    void end_page() override;
    void end_pages() override;
    bool begin_checklist(const char* title, int columns, char* search, size_t search_size) override;
    void checklist_item() override;
    bool check_tile(const char* label, bool* checked) override;
    void end_checklist_item() override;
    void end_checklist() override;
    bool toggle(const char* title, bool* value) override;
    modrelay::ui::SliderResult slider(const modrelay::ui::Slider& slider, mr_config_value* value) override;
    bool select(const char* title, const modrelay::ui::SelectOption* options, unsigned count, int32_t* value) override;
    bool input(const char* title, char* text, size_t size) override;
    bool button(const char* title) override;
    void readout(const char* title, mr_config_type type, const mr_config_value& value) override;
    bool readout_button(const char* title, mr_config_type type, const mr_config_value& value) override;
    void description(const char* text) override;
    void chat_line(const char* name, const char* text, bool own) override;

private:
    void load_fonts();
    // One wooden row the width of the column: true when pressed. hot: hovered or chosen.
    bool row(const char* id, const char* label, bool* hot, bool interactive = true);
    void value_panel(const char* text, bool hot, bool arrows, float fill = -1);

    float k_ = 1;              // pixels per pixel of the 720p design
    char description_[256] = {};
    char section_[96] = {};    // the last section's title
    bool reset_hint_ = false;  // the chosen row resets with X
    // Nested pages: the bar is laid out before the pages' content.
    ImVec2 bar_{}, bar_cursor_{};
    float bar_x_ = 0;
    modrelay::ui::game_style::Pages pages_;
    bool bar_shown_ = false;
    // Checklist grid.
    int columns_ = 1;
    int chat_index_ = 0;       // chat lines drawn this frame
};

}
