#include "hub_style.hpp"
#include <modrelay/ui/game_hub.hpp>
#include <imgui_internal.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#if defined(__aarch64__)
#include <modrelay/ui/fonts.hpp>
#endif

namespace ss::hub {
namespace ui = modrelay::ui;
namespace kit = modrelay::ui::game_style;
using modrelay::ui::game_hub::tr;
namespace {

// The game's palette.
constexpr ImU32 Ink = IM_COL32(74, 52, 30, 255), Cream = IM_COL32(255, 248, 228, 255),
                Gold = IM_COL32(232, 196, 98, 255), GoldDeep = IM_COL32(150, 116, 58, 255),
                Shadow = IM_COL32(40, 24, 8, 150);

ImU32 mix(ImU32 a, ImU32 b, float t) {
    const ImVec4 x = ImGui::ColorConvertU32ToFloat4(a), y = ImGui::ColorConvertU32ToFloat4(b);
    return ImGui::ColorConvertFloat4ToU32({x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t, x.z + (y.z - x.z) * t,
                                           x.w + (y.w - x.w) * t});
}
ImU32 alpha(ImU32 c, float a) { return (c & ~IM_COL32_A_MASK) | (ImU32(((c >> IM_COL32_A_SHIFT) & 0xff) * a) << IM_COL32_A_SHIFT); }

// A rounded rectangle shaded from top to bottom.
void gradient(ImDrawList* d, ImVec2 a, ImVec2 b, ImU32 top, ImU32 bottom, float rounding, ImDrawFlags flags = 0) {
    const int start = d->VtxBuffer.Size;
    d->AddRectFilled(a, b, IM_COL32_WHITE, rounding, flags);
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(d, start, d->VtxBuffer.Size, a, {a.x, b.y}, top, bottom);
    // ShadeVerts keeps the vertices' alpha: give them the colours' own.
    const float alpha_top = float((top >> IM_COL32_A_SHIFT) & 0xff) / 255.f;
    for (int i = start; i < d->VtxBuffer.Size; ++i) {
        ImU32& c = d->VtxBuffer[i].col;
        c = alpha(c, alpha_top);
    }
}
// A soft shadow under a rounded rectangle.
void soft_shadow(ImDrawList* d, ImVec2 a, ImVec2 b, float rounding, float size, ImU32 color) {
    for (int i = 4; i >= 1; --i) {
        const float grow = size * float(i) / 4.f;
        d->AddRectFilled({a.x - grow * .5f, a.y + grow * .35f}, {b.x + grow * .5f, b.y + grow}, alpha(color, .22f / float(i)),
                         rounding + grow);
    }
}
// Text up to "###" (an ImGui id suffix).
const char* text_end(const char* text) {
    const char* id = strstr(text, "###");
    return id ? id : text + strlen(text);
}
ImVec2 measure(ImFont* font, float size, const char* text, float wrap = 0) {
    return font->CalcTextSizeA(size, 100000.f, wrap, text, text_end(text));
}
void text(ImDrawList* d, ImFont* font, float size, ImVec2 p, ImU32 color, const char* s, float wrap = 0) {
    d->AddText(font, size, p, color, s, text_end(s), wrap);
}
// Light text on wood: a soft dark edge, as the game draws it.
void engraved(ImDrawList* d, ImFont* font, float size, ImVec2 p, ImU32 color, const char* s, float k) {
    const float o = k * 1.2f;
    const ImVec2 offsets[] = {{0, o}, {o, o}};
    for (const ImVec2& off : offsets)
        d->AddText(font, size, {p.x + off.x, p.y + off.y}, alpha(Shadow, .55f), s, text_end(s));
    d->AddText(font, size, p, color, s, text_end(s));
}
// Title lettering: gold-cream with a dark outline.
void outlined(ImDrawList* d, ImFont* font, float size, ImVec2 p, ImU32 color, ImU32 outline, const char* s, float width) {
    for (int i = 0; i < 12; ++i) {
        const float angle = float(i) * 3.14159265f / 6.f;
        d->AddText(font, size, {p.x + cosf(angle) * width, p.y + sinf(angle) * width}, outline, s, text_end(s));
    }
    d->AddText(font, size, p, color, s, text_end(s));
}
// The game's coil ornament.
void spiral(ImDrawList* d, ImVec2 c, float radius, float turns, ImU32 color, float thickness, float start = 0) {
    const int steps = int(turns * 28);
    for (int i = 0; i <= steps; ++i) {
        const float t = float(i) / float(steps);
        const float angle = start + t * turns * 6.2831853f;
        const float r = radius * (1.f - t * .85f);
        d->PathLineTo({c.x + cosf(angle) * r, c.y + sinf(angle) * r});
    }
    d->PathStroke(color, 0, thickness);
}
// The curved gold brackets the game puts at the corners of the chosen item.
void brackets(ImDrawList* d, ImVec2 a, ImVec2 b, float k, float t) {
    if (t <= 0.f) return;
    const float pulse = .5f + .5f * sinf(float(ImGui::GetTime()) * 4.f);
    const float out = k * (5.f + 3.f * pulse) * t, r = k * 15.f, w = k * 4.f;
    const ImU32 color = alpha(Gold, t);
    const ImVec2 corners[4] = {{a.x - out, a.y - out}, {b.x + out, a.y - out}, {b.x + out, b.y + out}, {a.x - out, b.y + out}};
    const float angles[4] = {3.14159265f, 4.71238898f, 0.f, 1.57079633f};
    for (int i = 0; i < 4; ++i) {
        const ImVec2 c{corners[i].x + (i == 1 || i == 2 ? -r : r), corners[i].y + (i >= 2 ? -r : r)};
        d->PathArcTo(c, r, angles[i] + .25f, angles[i] + 1.32f, 12);
        d->PathStroke(alpha(Shadow, .35f * t), 0, w + k * 2.f);
        d->PathArcTo(c, r, angles[i] + .25f, angles[i] + 1.32f, 12);
        d->PathStroke(color, 0, w);
    }
}
// Hot-state easing kept per item: 0 at rest, 1 when chosen.
float ease(ImGuiID id, bool hot) {
    ImGuiStorage* storage = ImGui::GetStateStorage();
    float t = storage->GetFloat(id, 0.f);
    t += (hot ? 1.f : -1.f) * ImGui::GetIO().DeltaTime * 9.f;
    t = t < 0.f ? 0.f : t > 1.f ? 1.f : t;
    storage->SetFloat(id, t);
    return t;
}
// A pad button as the game shows it: a light disc with its letter.
float pad_glyph(ImDrawList* d, ImFont* font, ImVec2 p, float k, const char* letter) {
    const float r = k * 13.f;
    d->AddCircleFilled({p.x + r, p.y + r}, r + k, alpha(Shadow, .45f), 24);
    d->AddCircleFilled({p.x + r, p.y + r}, r, IM_COL32(236, 236, 232, 255), 24);
    d->AddCircle({p.x + r, p.y + r}, r, IM_COL32(150, 150, 146, 255), 24, k * 1.2f);
    const ImVec2 size = measure(font, k * 15.f, letter);
    d->AddText(font, k * 15.f, {p.x + r - size.x * .5f, p.y + r - size.y * .5f}, IM_COL32(90, 90, 88, 255), letter);
    return 2.f * r;
}

}

void Style::load_fonts() {
    if (title_font && body_font) return;
#if defined(__aarch64__)
    ImFontConfig config;
    config.FontDataOwnedByAtlas = false;
    const auto cinzel = ui::fonts::cinzel(), manrope = ui::fonts::manrope();
    ImGuiIO& io = ImGui::GetIO();
    title_font = io.Fonts->AddFontFromMemoryTTF(const_cast<void*>(cinzel.data), int(cinzel.size), 30.f, &config);
    body_font = io.Fonts->AddFontFromMemoryTTF(const_cast<void*>(manrope.data), int(manrope.size), 20.f, &config);
#endif
    if (!title_font) title_font = ImGui::GetFont();
    if (!body_font) body_font = ImGui::GetFont();
}

void Style::frame(ui::Frame& f) {
    load_fonts();
    const float W = f.width, H = f.height, k = k_ = (H / 720.f < W / 1280.f ? H / 720.f : W / 1280.f);
    description_[0] = 0;
    section_[0] = 0;
    reset_hint_ = false;
    chat_index_ = 0;
    static char shown[64];
    bool turned = strcmp(shown, f.active) != 0;
    snprintf(shown, sizeof shown, "%s", f.active);

    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize({W, H});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {k * 10.f, k * 12.f});
    ImGui::PushStyleColor(ImGuiCol_NavCursor, IM_COL32(0, 0, 0, 0));
    ImGui::Begin("##SkywardHub", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse);
    // Opening the Hub puts the choice on the page's first row, as turning a page does.
    turned |= ImGui::IsWindowAppearing();
    ImDrawList* d = ImGui::GetWindowDrawList();

    // The game shows through a warm, bright veil, as behind its own menus.
    d->AddRectFilledMultiColor({0, 0}, {W, H}, IM_COL32(255, 248, 228, 212), IM_COL32(255, 248, 228, 212),
                               IM_COL32(247, 234, 200, 232), IM_COL32(247, 234, 200, 232));
    d->AddRectFilledMultiColor({0, 0}, {W * .18f, H}, IM_COL32(214, 196, 150, 60), 0, 0, IM_COL32(214, 196, 150, 60));
    d->AddRectFilledMultiColor({W * .82f, 0}, {W, H}, 0, IM_COL32(214, 196, 150, 60), IM_COL32(214, 196, 150, 60), 0);

    // Gold frieze, top and bottom.
    auto frieze = [&](float y0, float y1) {
        gradient(d, {0, y0}, {W, y1}, IM_COL32(236, 220, 168, 255), IM_COL32(205, 179, 116, 255), 0);
        // One stroke for the whole wave: a stroke per curve took thousands of vertices.
        const float mid = (y0 + y1) * .5f, step = k * 26.f;
        d->PathLineTo({-step, mid});
        for (float x = -step; x < W + step; x += step)
            d->PathBezierCubicCurveTo({x + step * .25f, y0 + k * 1.f}, {x + step * .5f, y1 - k * 1.f}, {x + step, mid}, 4);
        d->PathStroke(IM_COL32(168, 138, 80, 220), 0, k * 1.6f);
        // The beads are too small to need smooth edges.
        const ImDrawListFlags flags = d->Flags;
        d->Flags &= ~ImDrawListFlags_AntiAliasedFill;
        for (float x = -step; x < W + step; x += step) {
            const float cx = x + step * .5f, r = k * 1.8f;
            d->AddQuadFilled({cx, mid - r}, {cx + r, mid}, {cx, mid + r}, {cx - r, mid}, IM_COL32(168, 138, 80, 200));
        }
        d->Flags = flags;
        d->AddLine({0, y0}, {W, y0}, IM_COL32(150, 120, 64, 255), k);
        d->AddLine({0, y1}, {W, y1}, IM_COL32(150, 120, 64, 255), k);
    };
    frieze(0, k * 13.f);
    frieze(H - k * 13.f, H);

    // The teal band with its triangles.
    const float band0 = k * 13.f, band1 = k * 76.f;
    d->AddRectFilledMultiColor({0, band1}, {W, band1 + k * 16.f}, IM_COL32(40, 70, 60, 70), IM_COL32(40, 70, 60, 70), 0, 0);
    gradient(d, {0, band0}, {W, band1}, IM_COL32(110, 205, 196, 255), IM_COL32(58, 160, 154, 255), 0);
    d->PushClipRect({0, band0}, {W, band1}, true);
    const float tri = k * 46.f, high = band0 + k * 12.f, low = band1 - k * 12.f;
    for (float x = -tri; x < W + tri; x += tri) {
        d->AddTriangle({x, low}, {x + tri * .5f, high}, {x + tri, low}, IM_COL32(220, 255, 248, 95), k * 2.2f);
        d->AddTriangleFilled({x + tri * .5f, low}, {x + tri * .75f, high + k * 9.f}, {x + tri, low},
                             IM_COL32(34, 120, 116, 70));
        d->AddTriangle({x + tri * .5f, high}, {x + tri, high}, {x + tri * .75f, low - k * 9.f}, IM_COL32(30, 112, 108, 90), k * 1.6f);
    }
    d->PopClipRect();
    d->AddLine({0, band0 + k * 3.f}, {W, band0 + k * 3.f}, IM_COL32(200, 245, 236, 200), k * 1.2f);
    d->AddLine({0, band1 - k * 1.f}, {W, band1 - k * 1.f}, IM_COL32(32, 112, 108, 255), k * 2.f);

    // The gold plaque and its coil, with the Hub's name.
    {
        const ImVec2 a{k * 108.f, k * 3.f}, b{k * 430.f, k * 90.f};
        soft_shadow(d, a, b, k * 6.f, k * 14.f, Shadow);
        const float c = k * 12.f;
        const ImVec2 shape[8] = {{a.x + c, a.y}, {b.x - c, a.y}, {b.x, a.y + c}, {b.x, b.y - c},
                                 {b.x - c, b.y}, {a.x + c, b.y}, {a.x, b.y - c}, {a.x, a.y + c}};
        const int start = d->VtxBuffer.Size;
        d->AddConvexPolyFilled(shape, 8, IM_COL32_WHITE);
        ImGui::ShadeVertsLinearColorGradientKeepAlpha(d, start, d->VtxBuffer.Size, a, {a.x, b.y},
                                                      IM_COL32(245, 230, 184, 255), IM_COL32(204, 172, 106, 255));
        d->AddPolyline(shape, 8, IM_COL32(141, 108, 54, 255), ImDrawFlags_Closed, k * 2.5f);
        ImVec2 inner[8];
        for (int i = 0; i < 8; ++i)
            inner[i] = {shape[i].x + (shape[i].x < (a.x + b.x) * .5f ? k * 6.f : -k * 6.f),
                        shape[i].y + (shape[i].y < (a.y + b.y) * .5f ? k * 6.f : -k * 6.f)};
        d->AddPolyline(inner, 8, IM_COL32(255, 250, 225, 150), ImDrawFlags_Closed, k * 1.2f);
        // Sun rays behind the lettering, as on the game's plaques.
        for (int i = -5; i <= 5; ++i) {
            const ImVec2 o{(a.x + b.x) * .5f, b.y + k * 40.f};
            const float angle = -1.5708f + float(i) * .16f;
            d->AddLine({o.x + cosf(angle) * k * 60.f, o.y + sinf(angle) * k * 60.f},
                       {o.x + cosf(angle) * k * 140.f, o.y + sinf(angle) * k * 140.f}, IM_COL32(255, 245, 210, 60), k * 6.f);
        }
        const char* name = "Multiplayer";
        const float size = k * 40.f;
        const ImVec2 m = measure(title_font, size, name);
        outlined(d, title_font, size, {(a.x + b.x) * .5f - m.x * .5f + k * 8.f, (a.y + b.y) * .5f - m.y * .5f},
                 IM_COL32(255, 244, 196, 255), IM_COL32(122, 92, 38, 255), name, k * 2.2f);
        const ImVec2 coil{a.x + k * 2.f, b.y - k * 8.f};
        d->AddCircleFilled(coil, k * 15.f, IM_COL32(222, 196, 128, 255), 24);
        d->AddCircle(coil, k * 15.f, IM_COL32(141, 108, 54, 255), 24, k * 2.f);
        spiral(d, coil, k * 11.f, 1.6f, IM_COL32(141, 108, 54, 255), k * 2.6f, 2.4f);
    }
    // What the page is for, in the band.
    {
        const ui::Page* page = f.pages;
        for (unsigned i = 0; i < f.count; ++i)
            if (!strcmp(f.pages[i].id, f.active)) page = &f.pages[i];
        const char* hint = page->tab ? "Choisissez ce que la partie partage avec les autres joueurs."
                           : !strcmp(page->id, "chat") ? "Discutez avec les joueurs du salon."
                                                       : "Retrouvez vos amis dans une partie en ligne.";
        engraved(d, body_font, k * 24.f, {k * 462.f, band0 + (band1 - band0) * .5f - k * 15.f}, Cream, hint, k);
    }

    // The pages, as plaques: L and R turn them, a touch picks one.
    {
        float total = 0;
        for (unsigned i = 0; i < f.count; ++i) total += measure(title_font, k * 21.f, f.pages[i].label).x + k * 56.f;
        total += (f.count - 1) * k * 12.f;
        const float glyphs = k * 44.f;
        float x = (W - total) * .5f;
        const float y = k * 98.f, h = k * 46.f;
        pad_glyph(d, body_font, {x - glyphs, y + h * .5f - k * 13.f}, k, "L");
        for (unsigned i = 0; i < f.count; ++i) {
            const auto& p = f.pages[i];
            const float w = measure(title_font, k * 21.f, p.label).x + k * 56.f;
            ImGui::SetCursorScreenPos({x, y});
            ImGui::PushID(int(i));
            if (ImGui::InvisibleButton("page", {w, h})) f.active = p.id;
            const bool hovered = ImGui::IsItemHovered();
            ImGui::PopID();
            const bool selected = !strcmp(p.id, f.active);
            const ImVec2 a{x, y}, b{x + w, y + h};
            soft_shadow(d, a, b, h * .5f, k * 8.f, Shadow);
            if (selected) {
                gradient(d, a, b, IM_COL32(247, 232, 186, 255), IM_COL32(214, 182, 112, 255), h * .5f);
                d->AddRect(a, b, IM_COL32(141, 108, 54, 255), h * .5f, 0, k * 2.f);
                d->AddRect({a.x + k * 4.f, a.y + k * 4.f}, {b.x - k * 4.f, b.y - k * 4.f}, IM_COL32(255, 250, 225, 140), h * .5f, 0, k);
            } else {
                gradient(d, a, b, hovered ? IM_COL32(140, 104, 64, 240) : IM_COL32(118, 86, 52, 225),
                         hovered ? IM_COL32(102, 72, 42, 240) : IM_COL32(86, 60, 34, 225), h * .5f);
                d->AddRect(a, b, IM_COL32(200, 166, 104, 180), h * .5f, 0, k * 1.5f);
            }
            const ImVec2 m = measure(title_font, k * 21.f, p.label);
            const ImVec2 at{x + (w - m.x) * .5f, y + (h - m.y) * .5f};
            if (selected) text(d, title_font, k * 21.f, at, IM_COL32(92, 62, 22, 255), p.label);
            else engraved(d, title_font, k * 21.f, at, Cream, p.label, k);
            if (p.unread) d->AddCircleFilled({b.x - k * 10.f, a.y + k * 9.f}, k * 5.f, Gold, 12);
            x += w + k * 12.f;
        }
        pad_glyph(d, body_font, {x - k * 12.f + k * 18.f, y + h * .5f - k * 13.f}, k, "R");
    }

    // The page: a column of rows, scrolled with the choice.
    const float column = (W - k * 200.f < k * 860.f ? W - k * 200.f : k * 860.f);
    const float top = k * 160.f, bottom = H - k * 150.f;
    if (turned) ImGui::SetNextWindowFocus();
    ImGui::SetCursorScreenPos({(W - column) * .5f - k * 30.f, top});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {k * 30.f, k * 14.f});
    ImGui::BeginChild("page", {column + k * 60.f, bottom - top}, ImGuiChildFlags_AlwaysUseWindowPadding,
                      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
    if (turned) ImGui::SetKeyboardFocusHere();
    const ui::Page* page = f.pages;
    for (unsigned i = 0; i < f.count; ++i)
        if (!strcmp(f.pages[i].id, f.active)) page = &f.pages[i];
    ImGui::PushID(page->id);
    f.content(f, *page);
    ImGui::PopID();
    ImGui::Dummy({0, k * 6.f});
    ImGui::EndChild();
    ImGui::PopStyleVar();

    // The parchment box that describes the chosen row.
    {
        const ImVec2 a{(W - k * 940.f) * .5f, H - k * 140.f}, b{(W + k * 940.f) * .5f, H - k * 72.f};
        soft_shadow(d, a, b, k * 14.f, k * 12.f, Shadow);
        gradient(d, a, b, IM_COL32(250, 242, 218, 245), IM_COL32(234, 216, 172, 245), k * 14.f);
        d->AddRect(a, b, IM_COL32(176, 140, 78, 255), k * 14.f, 0, k * 2.5f);
        d->AddRect({a.x + k * 7.f, a.y + k * 7.f}, {b.x - k * 7.f, b.y - k * 7.f}, IM_COL32(176, 140, 78, 110), k * 9.f, 0, k);
        spiral(d, {a.x + k * 26.f, (a.y + b.y) * .5f}, k * 12.f, 1.4f, IM_COL32(176, 140, 78, 200), k * 2.f, 0.f);
        spiral(d, {b.x - k * 26.f, (a.y + b.y) * .5f}, k * 12.f, 1.4f, IM_COL32(176, 140, 78, 200), k * 2.f, 3.14159f);
        const char* about = description_[0] ? description_ : kit::page_about(*page);
        if (!about) about = tr("The other players see you as soon as you are connected.",
                               "Les autres joueurs vous voient dès que vous êtes connecté.");
        const float wrap = b.x - a.x - k * 120.f;
        const ImVec2 m = measure(body_font, k * 20.f, about, wrap);
        text(d, body_font, k * 20.f, {(a.x + b.x) * .5f - m.x * .5f, (a.y + b.y) * .5f - m.y * .5f}, Ink, about, wrap);
    }

    // The buttons the game names at the bottom right.
    {
        float x = W - k * 40.f;
        const float y = H - k * 54.f;
        auto hint = [&](const char* letter, const char* label, bool* pressed) {
            const ImVec2 m = measure(title_font, k * 19.f, label);
            x -= m.x + k * 34.f;
            ImGui::SetCursorScreenPos({x, y - k * 4.f});
            if (pressed && ImGui::InvisibleButton(label, {m.x + k * 32.f, k * 34.f})) *pressed = true;
            outlined(d, title_font, k * 19.f, {x, y + k * 13.f - m.y * .5f}, IM_COL32(244, 214, 120, 255), IM_COL32(92, 64, 22, 255),
                     label, k * 1.6f);
            pad_glyph(d, body_font, {x + m.x + k * 6.f, y}, k, letter);
            x -= k * 26.f;
        };
        bool close = false;
        hint("B", tr("Back", "Retour"), &close);
        if (reset_hint_) hint("X", tr("Default", "Défaut"), nullptr);
        if (close) f.close = true;
    }

    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

bool Style::row(const char* id, const char* label, bool* hot, bool interactive) {
    const float k = k_, w = ImGui::GetContentRegionAvail().x, h = k * 56.f;
    const ImVec2 a = ImGui::GetCursorScreenPos(), b{a.x + w, a.y + h};
    // A row that only shows a value takes neither a touch nor the focus: A on
    // it did nothing, though the choice seemed to be there.
    bool pressed = false;
    if (interactive) pressed = ImGui::InvisibleButton(id, {w, h}, ImGuiButtonFlags_EnableNav);
    else ImGui::Dummy({w, h});
    const bool chosen = interactive && (ImGui::IsItemHovered() || ImGui::IsItemFocused());
    const bool disabled = ImGui::GetItemFlags() & ImGuiItemFlags_Disabled;
    const float t = ease(ImGui::GetItemID(), chosen && !disabled);
    *hot = chosen;
    // Rows scrolled out of the page are not drawn: the GPU would only clip them.
    if (!ImGui::IsItemVisible()) return pressed && !disabled;
    ImDrawList* d = ImGui::GetWindowDrawList();
    const float r = k * 12.f, fade = disabled ? .55f : 1.f;
    soft_shadow(d, a, b, r, k * 10.f, alpha(Shadow, fade));
    if (interactive)
        gradient(d, a, b, alpha(mix(IM_COL32(128, 94, 58, 255), IM_COL32(150, 112, 68, 255), t), fade),
                 alpha(mix(IM_COL32(92, 64, 36, 255), IM_COL32(110, 78, 44, 255), t), fade), r);
    else
        gradient(d, a, b, IM_COL32(118, 88, 56, 170), IM_COL32(92, 66, 40, 170), r);
    // Lit edge.
    d->AddLine({a.x + r, a.y + k * 1.5f}, {b.x - r, a.y + k * 1.5f}, alpha(IM_COL32(255, 228, 180, 90), fade), k * 1.2f);
    d->AddRect(a, b, alpha(mix(IM_COL32(196, 160, 96, 200), Gold, t), fade), r, 0, k * (1.4f + 1.4f * t));
    const ImVec2 m = measure(body_font, k * 21.f, label);
    engraved(d, body_font, k * 21.f, {a.x + k * 26.f, a.y + (h - m.y) * .5f}, alpha(Cream, fade), label, k);
    brackets(d, a, b, k, t);
    return pressed && !disabled;
}

// The right part of the last row: its value, with arrows when it can be turned.
void Style::value_panel(const char* value, bool hot, bool arrows, float fill) {
    if (!ImGui::IsItemVisible()) return;
    const float k = k_;
    const ImVec2 rmin = ImGui::GetItemRectMin(), rmax = ImGui::GetItemRectMax();
    const ImVec2 a{rmin.x + (rmax.x - rmin.x) * .55f, rmin.y + k * 7.f}, b{rmax.x - k * 7.f, rmax.y - k * 7.f};
    ImDrawList* d = ImGui::GetWindowDrawList();
    gradient(d, a, b, IM_COL32(164, 126, 82, 255), IM_COL32(132, 98, 60, 255), k * 9.f);
    d->AddRect(a, b, IM_COL32(70, 46, 22, 110), k * 9.f, 0, k);
    if (fill >= 0.f) {
        const float x0 = a.x + k * 46.f, x1 = b.x - k * 46.f, y = b.y - k * 9.f;
        d->AddRectFilled({x0, y - k * 2.f}, {x1, y + k * 2.f}, IM_COL32(70, 46, 22, 150), k * 2.f);
        d->AddRectFilled({x0, y - k * 2.f}, {x0 + (x1 - x0) * fill, y + k * 2.f}, Gold, k * 2.f);
        d->AddCircleFilled({x0 + (x1 - x0) * fill, y}, k * 5.f, IM_COL32(255, 236, 170, 255), 16);
    }
    const ImVec2 m = measure(body_font, k * 21.f, value);
    engraved(d, body_font, k * 21.f, {(a.x + b.x) * .5f - m.x * .5f, (a.y + b.y) * .5f - m.y * .5f - (fill >= 0 ? k * 4.f : 0)},
             hot ? IM_COL32(255, 238, 180, 255) : Cream, value, k);
    if (!arrows) return;
    const float cy = (a.y + b.y) * .5f, s = k * 7.f;
    const ImU32 c = hot ? Gold : IM_COL32(230, 206, 150, 200);
    d->AddTriangleFilled({a.x + k * 14.f, cy}, {a.x + k * 14.f + s, cy - s}, {a.x + k * 14.f + s, cy + s}, c);
    d->AddTriangleFilled({b.x - k * 14.f, cy}, {b.x - k * 14.f - s, cy - s}, {b.x - k * 14.f - s, cy + s}, c);
}

void Style::section(const char* title) {
    const float k = k_;
    snprintf(section_, sizeof section_, "%s", title);
    ImGui::Dummy({0, k * 4.f});
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x, h = k * 36.f;
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 m = measure(title_font, k * 22.f, title);
    const float cx = p.x + w * .5f, cy = p.y + h * .5f;
    text(d, title_font, k * 22.f, {cx - m.x * .5f, cy - m.y * .5f}, IM_COL32(110, 78, 32, 255), title);
    for (int side = -1; side <= 1; side += 2) {
        const float x0 = cx + float(side) * (m.x * .5f + k * 18.f), x1 = cx + float(side) * w * .46f;
        d->AddLine({x0, cy}, {x1, cy}, IM_COL32(176, 140, 78, 200), k * 1.5f);
        const float dx = x0 + float(side) * k * -8.f;
        const ImVec2 diamond[4] = {{dx, cy - k * 5.f}, {dx + k * 5.f, cy}, {dx, cy + k * 5.f}, {dx - k * 5.f, cy}};
        d->AddConvexPolyFilled(diamond, 4, IM_COL32(200, 160, 84, 255));
    }
    ImGui::Dummy({w, h});
}
void Style::end_section() { ImGui::Dummy({0, k_ * 6.f}); }
void Style::separator() {
    const float k = k_, w = ImGui::GetContentRegionAvail().x;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* d = ImGui::GetWindowDrawList();
    const float cy = p.y + k * 10.f, cx = p.x + w * .5f;
    d->AddLine({p.x + w * .2f, cy}, {p.x + w * .8f, cy}, IM_COL32(176, 140, 78, 160), k * 1.2f);
    const ImVec2 diamond[4] = {{cx, cy - k * 6.f}, {cx + k * 6.f, cy}, {cx, cy + k * 6.f}, {cx - k * 6.f, cy}};
    d->AddConvexPolyFilled(diamond, 4, IM_COL32(200, 160, 84, 255));
    ImGui::Dummy({w, k * 20.f});
}

// Nested pages: a bar of tabs over the chosen page; ZL and ZR turn them.
bool Style::begin_pages() {
    const float k = k_;
    pages_.begin(ImGui::GetID("pages"), int(ImGui::IsKeyPressed(ImGuiKey_GamepadR2, false)) -
                                            int(ImGui::IsKeyPressed(ImGuiKey_GamepadL2, false)));
    bar_ = ImGui::GetCursorScreenPos();
    bar_x_ = bar_.x;
    // A single page needs no bar (its count is known from the last frame).
    bar_shown_ = pages_.count > 1;
    ImDrawList* d = ImGui::GetWindowDrawList();
    const float w = ImGui::GetContentRegionAvail().x;
    if (bar_shown_) {
        d->AddRectFilled(bar_, {bar_.x + w, bar_.y + k * 50.f}, IM_COL32(90, 64, 38, 60), k * 25.f);
        ImGui::Dummy({w, k * 50.f});
    }
    bar_cursor_ = ImGui::GetCursorScreenPos();
    bar_x_ = bar_.x + k * 5.f;
    return true;
}
bool Style::page(const char* label) {
    const float k = k_;
    if (!bar_shown_) return pages_.next(false);
    const ImVec2 back = pages_.index ? ImGui::GetCursorScreenPos() : bar_cursor_;
    const float w = measure(title_font, k * 19.f, label).x + k * 44.f, h = k * 40.f;
    ImGui::SetCursorScreenPos({bar_x_, bar_.y + k * 5.f});
    ImGui::PushID(pages_.index);
    const bool touched = ImGui::InvisibleButton("tab", {w, h});
    const bool hovered = ImGui::IsItemHovered();
    ImGui::PopID();
    const bool selected = pages_.next(touched);
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 a{bar_x_, bar_.y + k * 5.f}, b{bar_x_ + w, bar_.y + k * 5.f + h};
    if (selected) {
        gradient(d, a, b, IM_COL32(250, 240, 210, 255), IM_COL32(226, 204, 152, 255), h * .5f);
        d->AddRect(a, b, IM_COL32(176, 140, 78, 255), h * .5f, 0, k * 1.5f);
    } else if (hovered) {
        d->AddRectFilled(a, b, IM_COL32(255, 245, 220, 60), h * .5f);
    }
    const ImVec2 m = measure(title_font, k * 19.f, label);
    text(d, title_font, k * 19.f, {a.x + (w - m.x) * .5f, a.y + (h - m.y) * .5f},
         selected ? IM_COL32(92, 62, 22, 255) : IM_COL32(255, 246, 224, 230), label);
    bar_x_ += w + k * 6.f;
    ImGui::SetCursorScreenPos(back);
    return selected;
}
void Style::end_page() {}
void Style::end_pages() {
    pages_.end();
    ImGui::Dummy({0, 0});
}

bool Style::begin_checklist(const char* title, int columns, char*, size_t) {
    // No search here: the pad has no keyboard for it. A list under a section
    // of the same name keeps one title.
    if (*title && strcmp(title, section_)) section(title);
    const int fit = int(ImGui::GetContentRegionAvail().x / (k_ * 250.f));
    columns_ = columns < fit ? columns : fit < 1 ? 1 : fit;
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, {k_ * 6.f, k_ * 6.f});
    if (ImGui::BeginTable("choices", columns_, ImGuiTableFlags_SizingStretchSame)) return true;
    ImGui::PopStyleVar();
    return false;
}
void Style::checklist_item() { ImGui::TableNextColumn(); }
bool Style::check_tile(const char* label, bool* checked) {
    const float k = k_, w = ImGui::GetContentRegionAvail().x, h = k * 54.f;
    const ImVec2 a = ImGui::GetCursorScreenPos(), b{a.x + w, a.y + h};
    const bool pressed = ImGui::InvisibleButton(label, {w, h}, ImGuiButtonFlags_EnableNav);
    const bool disabled = ImGui::GetItemFlags() & ImGuiItemFlags_Disabled;
    const bool chosen = !disabled && (ImGui::IsItemHovered() || ImGui::IsItemFocused());
    const float t = ease(ImGui::GetItemID(), chosen);
    if (pressed && !disabled) *checked = !*checked;
    if (!ImGui::IsItemVisible()) return pressed && !disabled;
    ImDrawList* d = ImGui::GetWindowDrawList();
    const float r = k * 11.f, fade = disabled ? .5f : 1.f;
    soft_shadow(d, a, b, r, k * 7.f, alpha(Shadow, fade * .8f));
    if (*checked)
        gradient(d, a, b, alpha(IM_COL32(252, 244, 220, 255), fade), alpha(IM_COL32(236, 220, 180, 255), fade), r);
    else
        gradient(d, a, b, alpha(IM_COL32(126, 94, 60, 215), fade), alpha(IM_COL32(98, 70, 42, 215), fade), r);
    d->AddRect(a, b, alpha(mix(IM_COL32(190, 152, 90, 220), Gold, t), fade), r, 0, k * (1.3f + 1.2f * t));
    const ImVec2 c{a.x + k * 26.f, a.y + h * .5f};
    d->AddCircleFilled(c, k * 11.f, *checked ? IM_COL32(205, 162, 72, 255) : IM_COL32(70, 48, 26, 160), 20);
    d->AddCircle(c, k * 11.f, *checked ? IM_COL32(140, 104, 44, 255) : IM_COL32(210, 180, 120, 160), 20, k * 1.5f);
    if (*checked) {
        const ImVec2 mark[3] = {{c.x - k * 5.f, c.y}, {c.x - k * 1.5f, c.y + k * 4.f}, {c.x + k * 5.5f, c.y - k * 4.5f}};
        d->AddPolyline(mark, 3, IM_COL32(255, 250, 230, 255), 0, k * 2.4f);
    }
    const float x = a.x + k * 46.f, wrap = b.x - x - k * 10.f;
    const ImVec2 m = measure(body_font, k * 17.f, label, wrap);
    const ImVec2 at{x, a.y + (h - m.y) * .5f};
    if (*checked) text(d, body_font, k * 17.f, at, alpha(Ink, fade), label, wrap);
    else d->AddText(body_font, k * 17.f, at, alpha(IM_COL32(250, 238, 212, 235), fade), label, text_end(label), wrap);
    brackets(d, a, b, k * .8f, t);
    return pressed && !disabled;
}
void Style::end_checklist_item() {}
void Style::end_checklist() {
    ImGui::EndTable();
    ImGui::PopStyleVar();
}

bool Style::toggle(const char* title, bool* value) {
    bool hot;
    // Its knob goes right when on: right turns it on, left off.
    const bool changed = kit::toggle(row(title, title, &hot), value, false);
    // The value, and a switch in the game's colours.
    value_panel(*value ? kit::on_text() : kit::off_text(), hot, false);
    if (!ImGui::IsItemVisible()) return changed;
    const float k = k_;
    const ImVec2 rmax = ImGui::GetItemRectMax(), rmin = ImGui::GetItemRectMin();
    const ImVec2 a{rmax.x - k * 70.f, (rmin.y + rmax.y) * .5f - k * 11.f}, b{rmax.x - k * 24.f, (rmin.y + rmax.y) * .5f + k * 11.f};
    ImDrawList* d = ImGui::GetWindowDrawList();
    const float on = ease(ImGui::GetItemID() + 1, *value);
    d->AddRectFilled(a, b, mix(IM_COL32(70, 48, 26, 200), IM_COL32(96, 176, 166, 255), on), k * 11.f);
    d->AddRect(a, b, IM_COL32(40, 26, 12, 120), k * 11.f, 0, k);
    d->AddCircleFilled({a.x + k * 11.f + (b.x - a.x - k * 22.f) * on, (a.y + b.y) * .5f}, k * 9.f, IM_COL32(252, 242, 214, 255), 20);
    return changed;
}

ui::SliderResult Style::slider(const ui::Slider& s, mr_config_value* value) {
    bool hot;
    const bool pressed = row(s.title, s.title, &hot);
    auto result = ui::SliderResult::None;
    int direction = kit::pad_direction();
    if (s.reset && ImGui::IsItemFocused()) {
        reset_hint_ = true;
        if (kit::pad_pressed(ImGuiKey_GamepadFaceUp)) result = ui::SliderResult::Reset;
    }
    if (pressed) {
        // A touch on the left or right of the value turns it down or up.
        const float x = ImGui::GetIO().MousePos.x, mid = (ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) * .5f;
        if (x > mid) direction = x > ImGui::GetItemRectMax().x - k_ * 160.f ? 1 : -1;
    }
    if (kit::slider(s, value, direction) == ui::SliderResult::Changed) result = ui::SliderResult::Changed;
    const kit::SliderValue shown = kit::slider_value(s, *value);
    value_panel(shown.text, hot, true, s.gauge ? shown.fill : -1.f);
    return result;
}

bool Style::select(const char* title, const ui::SelectOption* options, unsigned count, int32_t* value) {
    bool hot;
    unsigned at;
    const bool changed = kit::select(row(title, title, &hot), options, count, value, &at);
    value_panel(count ? options[at].label : "", hot, true);
    return changed;
}

bool Style::input(const char* title, char* text_value, size_t size) {
    bool hot;
    ImGui::SetNextItemAllowOverlap();
    row(title, title, &hot, false);
    // Typed on a keyboard (emulators); the pad has none.
    const float k = k_;
    const ImVec2 rmin = ImGui::GetItemRectMin(), rmax = ImGui::GetItemRectMax();
    ImGui::SetCursorScreenPos({rmin.x + (rmax.x - rmin.x) * .55f, rmin.y + k * 9.f});
    ImGui::SetNextItemWidth((rmax.x - rmin.x) * .45f - k * 9.f);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(164, 126, 82, 255));
    ImGui::PushStyleColor(ImGuiCol_Text, Cream);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, k * 9.f);
    ImGui::PushFont(body_font, 0);
    const bool changed = ImGui::InputText("##value", text_value, size);
    ImGui::PopFont();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
    ImGui::SetCursorScreenPos({rmin.x, rmax.y + ImGui::GetStyle().ItemSpacing.y});
    ImGui::Dummy({0, 0});
    return changed;
}

// A plaque button, as the game's own (Options, New Adventure).
bool Style::button(const char* title) {
    const float k = k_, avail = ImGui::GetContentRegionAvail().x;
    const float w = measure(title_font, k * 24.f, title).x + k * 120.f, h = k * 60.f;
    const ImVec2 start = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos({start.x + (avail - w) * .5f, start.y + k * 4.f});
    const ImVec2 a = ImGui::GetCursorScreenPos(), b{a.x + w, a.y + h};
    const bool pressed = ImGui::InvisibleButton(title, {w, h}, ImGuiButtonFlags_EnableNav);
    const bool disabled = ImGui::GetItemFlags() & ImGuiItemFlags_Disabled;
    const bool chosen = !disabled && (ImGui::IsItemHovered() || ImGui::IsItemFocused());
    const float t = ease(ImGui::GetItemID(), chosen), fade = disabled ? .5f : 1.f;
    if (!ImGui::IsItemVisible()) {
        ImGui::SetCursorScreenPos({start.x, b.y + k * 10.f});
        ImGui::ItemSize(ImVec2{0, 0});
        return pressed && !disabled;
    }
    ImDrawList* d = ImGui::GetWindowDrawList();
    const float r = k * 14.f;
    soft_shadow(d, a, b, r, k * 12.f, alpha(Shadow, fade));
    gradient(d, a, b, alpha(mix(IM_COL32(112, 84, 54, 255), IM_COL32(136, 102, 64, 255), t), fade),
             alpha(mix(IM_COL32(70, 50, 30, 255), IM_COL32(88, 62, 36, 255), t), fade), r);
    d->AddRect(a, b, alpha(mix(IM_COL32(212, 182, 120, 255), Gold, t), fade), r, 0, k * 3.f);
    d->AddRect({a.x + k * 6.f, a.y + k * 6.f}, {b.x - k * 6.f, b.y - k * 6.f}, alpha(IM_COL32(230, 204, 146, 120), fade), r * .7f, 0, k);
    spiral(d, {a.x + k * 26.f, (a.y + b.y) * .5f}, k * 11.f, 1.3f, alpha(IM_COL32(230, 204, 146, 200), fade), k * 1.8f, 0.f);
    spiral(d, {b.x - k * 26.f, (a.y + b.y) * .5f}, k * 11.f, 1.3f, alpha(IM_COL32(230, 204, 146, 200), fade), k * 1.8f, 3.14159f);
    const ImVec2 m = measure(title_font, k * 24.f, title);
    engraved(d, title_font, k * 24.f, {(a.x + b.x) * .5f - m.x * .5f, (a.y + b.y) * .5f - m.y * .5f},
             alpha(mix(Cream, IM_COL32(255, 236, 170, 255), t), fade), title, k);
    brackets(d, a, b, k, t);
    // Spacing without an item of its own: the description still reads the button.
    ImGui::SetCursorScreenPos({start.x, b.y + k * 10.f});
    ImGui::ItemSize(ImVec2{0, 0});
    return pressed && !disabled;
}

void Style::readout(const char* title, mr_config_type type, const mr_config_value& value) {
    bool hot;
    row(title, title, &hot, false);
    char shown[64];
    kit::value_text(type, value, shown, sizeof shown);
    value_panel(shown, false, false);
}

// A readout to choose: a row like the others, its value lit when chosen.
bool Style::readout_button(const char* title, mr_config_type type, const mr_config_value& value) {
    bool hot;
    const bool pressed = row(title, title, &hot);
    char shown[64];
    kit::value_text(type, value, shown, sizeof shown);
    value_panel(shown, hot, false);
    return pressed;
}

// A chat line as a parchment note: the name in gold lettering over the text,
// the player's own lines to the right, in a lighter paper.
void Style::chat_line(const char* name, const char* message, bool own) {
    const float k = k_, avail = ImGui::GetContentRegionAvail().x;
    const float w = name ? avail * .78f : avail, pad = k * 16.f, wrap = w - pad * 2.f;
    // A message is shown whole: no "###" id suffix is cut from it.
    const ImVec2 text_size = body_font->CalcTextSizeA(k * 19.f, 100000.f, wrap, message);
    const float name_h = name ? k * 24.f : 0.f, h = text_size.y + name_h + pad * 1.3f;
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const ImVec2 a{own ? start.x + avail - w : start.x, start.y}, b{a.x + w, a.y + h};
    ImGui::SetCursorScreenPos(a);
    // Reached with the pad, to read back.
    ImGui::PushID(chat_index_++);
    ImGui::InvisibleButton("line", {w, h}, ImGuiButtonFlags_EnableNav);
    ImGui::PopID();
    const bool chosen = ImGui::IsItemHovered() || ImGui::IsItemFocused();
    const float t = ease(ImGui::GetItemID(), chosen);
    if (ImGui::IsItemVisible()) {
        ImDrawList* d = ImGui::GetWindowDrawList();
        const float r = k * 12.f;
        if (!name) {
            d->AddText(body_font, k * 19.f, {a.x + (w - text_size.x) * .5f, a.y + pad * .65f}, alpha(Ink, .75f), message, nullptr, wrap);
        } else {
            soft_shadow(d, a, b, r, k * 6.f, alpha(Shadow, .7f));
            if (own)
                gradient(d, a, b, IM_COL32(253, 248, 232, 250), IM_COL32(240, 228, 196, 250), r);
            else
                gradient(d, a, b, IM_COL32(244, 230, 196, 250), IM_COL32(226, 206, 160, 250), r);
            d->AddRect(a, b, alpha(mix(IM_COL32(186, 150, 88, 220), Gold, t), 1.f), r, 0, k * (1.3f + t));
            d->AddText(title_font, k * 17.f, {a.x + pad, a.y + pad * .55f}, own ? IM_COL32(60, 120, 114, 255) : IM_COL32(140, 98, 32, 255), name);
            d->AddText(body_font, k * 19.f, {a.x + pad, a.y + pad * .55f + name_h}, Ink, message, nullptr, wrap);
            brackets(d, a, b, k * .7f, t);
        }
    }
    ImGui::SetCursorScreenPos({start.x, b.y + k * 8.f});
    ImGui::Dummy({0, 0});
}

void Style::description(const char* text_value) {
    if (*text_value && (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) || ImGui::IsItemFocused()))
        snprintf(description_, sizeof description_, "%s", text_value);
}

}
