#include "ui/ui.h"
#include "ui/theme.h"

#include <cmath>
#include <cstdio>

namespace cp14::ui {

namespace {
int wrap(int value, int count) {
    value %= count;
    return value < 0 ? value + count : value;
}
}  // namespace

float Ui::uiScale() const {
    return clampf(static_cast<float>(GetScreenHeight()) / 720.0f, 0.62f, 2.2f);
}

float Ui::textWidth(const char* str, float size, bool heading) const {
    const Font& f = heading ? heading_ : body_;
    const float fs = size * uiScale();
    return MeasureTextEx(f, str, fs, heading ? fs * 0.02f : fs * 0.008f).x;
}

void Ui::text(const char* str, float x, float y, float size, Color color, bool heading) const {
    const Font& f = heading ? heading_ : body_;
    const float fs = size * uiScale();
    DrawTextEx(f, str, Vector2{x, y}, fs, heading ? fs * 0.02f : fs * 0.008f, color);
}

void Ui::textCentered(const char* str, float cx, float y, float size, Color color, bool heading) const {
    text(str, cx - textWidth(str, size, heading) * 0.5f, y, size, color, heading);
}

bool Ui::button(const platform::MenuInput& in, const char* label, float cx, float y, float width, bool focused,
                bool primary) const {
    const float s = uiScale();
    const float h = 52.0f * s;
    const Rectangle r{cx - width * 0.5f, y, width, h};
    const bool hover = CheckCollisionPointRec(in.mouse, r);
    const bool active = (hover && in.click) || (focused && in.confirm);
    Color fill = primary ? (focused || hover ? theme::amberStrong : theme::amber)
                         : (focused || hover ? theme::surfaceRaised : theme::surface);
    Color line = primary ? theme::amber : (focused || hover ? theme::amber : theme::borderStrong);
    Color labelColor = primary ? theme::onAmber : theme::text;
    DrawRectangleRec(r, fill);
    DrawRectangleLinesEx(r, 1.5f * s, line);
    const float fs = 22.0f * s;
    const float spacing = fs * 0.05f;
    const Vector2 ts = MeasureTextEx(heading_, label, fs, spacing);
    DrawTextEx(heading_, label, Vector2{r.x + (r.width - ts.x) * 0.5f, r.y + (h - ts.y) * 0.5f}, fs, spacing,
               labelColor);
    return active;
}

bool Ui::init() {
    heading_ = GetFontDefault();
    body_ = GetFontDefault();
    if (FileExists("assets/fonts/BarlowCondensed-Bold.ttf")) {
        Font f = LoadFontEx("assets/fonts/BarlowCondensed-Bold.ttf", 96, nullptr, 0);
        if (f.texture.id != 0 && f.glyphCount > 0) {
            heading_ = f;
            customHeading_ = true;
            SetTextureFilter(heading_.texture, TEXTURE_FILTER_BILINEAR);
        }
    }
    if (FileExists("assets/fonts/Inter-Variable.ttf")) {
        Font f = LoadFontEx("assets/fonts/Inter-Variable.ttf", 64, nullptr, 0);
        if (f.texture.id != 0 && f.glyphCount > 0) {
            body_ = f;
            customBody_ = true;
            SetTextureFilter(body_.texture, TEXTURE_FILTER_BILINEAR);
        }
    }
    return true;
}

void Ui::shutdown() {
    if (customHeading_) UnloadFont(heading_);
    if (customBody_) UnloadFont(body_);
    customHeading_ = customBody_ = false;
}

MenuAction Ui::drawTitle(const platform::MenuInput& in, int& focus) {
    const float s = uiScale();
    const float W = static_cast<float>(GetScreenWidth());
    const float H = static_cast<float>(GetScreenHeight());

    DrawRectangleGradientH(0, 0, static_cast<int>(W * 0.70f), static_cast<int>(H), Color{5, 8, 12, 240},
                           Color{5, 8, 12, 0});
    DrawRectangleGradientV(0, static_cast<int>(H * 0.60f), static_cast<int>(W), static_cast<int>(H * 0.40f),
                           Color{5, 8, 12, 0}, Color{5, 8, 12, 232});

    const float x = 72.0f * s;
    text("NIGHT SHIFT / HOLD THE PUMPS", x, H * 0.15f, 15.0f, theme::amber, false);
    text("CHECKPOINT 14", x - 4.0f * s, H * 0.185f, 104.0f, theme::text, true);
    DrawRectangle(static_cast<int>(x), static_cast<int>(H * 0.385f), static_cast<int>(64.0f * s),
                  static_cast<int>(3.0f * s), theme::amber);
    text("Ferry yard, 02:14. The dead came in with the rain.", x, H * 0.41f, 19.0f, theme::textMuted, false);
    text("Survive six waves, then reach the extraction shutter.", x, H * 0.445f, 19.0f, theme::textMuted, false);

    const int count = 2;
    if (in.up) focus = wrap(focus - 1, count);
    if (in.down) focus = wrap(focus + 1, count);
    if (in.left || in.right) focus = wrap(focus + 1, count);
    focus = focus < 0 ? 0 : (focus >= count ? count - 1 : focus);

    const float bw = 330.0f * s;
    const float bh = 52.0f * s;
    const float by = H * 0.54f;
    if (button(in, "START RUN", x + bw * 0.5f, by, bw, focus == 0, true)) return MenuAction::Start;
    if (button(in, "SETTINGS", x + bw * 0.5f, by + bh + 14.0f * s, bw, focus == 1, false)) return MenuAction::Settings;

    const float fy = H - 64.0f * s;
    text("WASD move / Space jump / Mouse aim + fire / RMB aim / R reload / Q swap / Shift sprint / C crouch / Esc pause", x, fy,
         13.5f, theme::textMuted, false);
    text("Gamepad and touch controls supported", x, fy + 20.0f * s, 13.5f, theme::textFaint, false);
    return MenuAction::None;
}

MenuAction Ui::drawPause(const platform::MenuInput& in, int& focus) {
    const float s = uiScale();
    const float W = static_cast<float>(GetScreenWidth());
    const float H = static_cast<float>(GetScreenHeight());
    DrawRectangle(0, 0, static_cast<int>(W), static_cast<int>(H), Color{4, 7, 10, 178});

    const int count = 4;
    if (in.up) focus = wrap(focus - 1, count);
    if (in.down) focus = wrap(focus + 1, count);
    focus = focus < 0 ? 0 : (focus >= count ? count - 1 : focus);

    textCentered("PAUSED", W * 0.5f, H * 0.17f, 72.0f, theme::text, true);
    textCentered("THE HORDE WAITS", W * 0.5f, H * 0.17f + 86.0f * s, 14.0f, theme::amber, false);

    const float bw = 340.0f * s;
    const float bh = 50.0f * s;
    const float gap = 12.0f * s;
    float y = H * 0.38f;
    if (button(in, "RESUME", W * 0.5f, y, bw, focus == 0, true)) return MenuAction::Resume;
    y += bh + gap;
    if (button(in, "RESTART RUN", W * 0.5f, y, bw, focus == 1, false)) return MenuAction::Restart;
    y += bh + gap;
    if (button(in, "SETTINGS", W * 0.5f, y, bw, focus == 2, false)) return MenuAction::Settings;
    y += bh + gap;
    if (button(in, "QUIT TO TITLE", W * 0.5f, y, bw, focus == 3, false)) return MenuAction::QuitToTitle;
    if (in.pause || in.back) return MenuAction::Resume;
    return MenuAction::None;
}

void Ui::drawSettingsRow(const Settings& settings, int row, bool focused, Rectangle r) const {
    static const char* labels[7] = {"MASTER VOLUME", "EFFECTS VOLUME", "AMBIENCE VOLUME", "LOOK SENSITIVITY",
                                    "QUALITY", "INVERT Y", "REDUCED MOTION"};
    const float s = uiScale();
    DrawRectangleRec(r, focused ? theme::surfaceRaised : Color{13, 20, 27, 215});
    DrawRectangleLinesEx(r, 1.5f * s, focused ? theme::amber : theme::border);
    text(labels[row], r.x + 20.0f * s, r.y + (r.height - 22.0f * s) * 0.5f, 18.0f,
         focused ? theme::text : theme::textMuted, true);

    const float tx = r.x + r.width * 0.54f;
    const float tw = r.width * 0.38f;
    char value[48] = "";
    if (row <= 2) {
        const float v = row == 0 ? settings.masterVolume : (row == 1 ? settings.sfxVolume : settings.ambienceVolume);
        const float ty = r.y + r.height * 0.5f;
        DrawRectangle(static_cast<int>(tx), static_cast<int>(ty - 3.0f * s), static_cast<int>(tw),
                      static_cast<int>(6.0f * s), theme::border);
        DrawRectangle(static_cast<int>(tx), static_cast<int>(ty - 3.0f * s), static_cast<int>(tw * clampf(v, 0.0f, 1.0f)),
                      static_cast<int>(6.0f * s), theme::amber);
        DrawCircle(static_cast<int>(tx + tw * clampf(v, 0.0f, 1.0f)), static_cast<int>(ty), 7.0f * s, theme::amberStrong);
        std::snprintf(value, sizeof(value), "%d%%", static_cast<int>(std::round(clampf(v, 0.0f, 1.0f) * 100.0f)));
    } else if (row == 3) {
        const float v = clampf((settings.sensitivity - 0.3f) / 2.2f, 0.0f, 1.0f);
        const float ty = r.y + r.height * 0.5f;
        DrawRectangle(static_cast<int>(tx), static_cast<int>(ty - 3.0f * s), static_cast<int>(tw),
                      static_cast<int>(6.0f * s), theme::border);
        DrawRectangle(static_cast<int>(tx), static_cast<int>(ty - 3.0f * s), static_cast<int>(tw * v),
                      static_cast<int>(6.0f * s), theme::amber);
        DrawCircle(static_cast<int>(tx + tw * v), static_cast<int>(ty), 7.0f * s, theme::amberStrong);
        std::snprintf(value, sizeof(value), "%.2fx", settings.sensitivity);
    } else {
        const bool on = row == 4 ? settings.highQuality : (row == 5 ? settings.invertY : settings.reducedMotion);
        std::snprintf(value, sizeof(value), "%s", row == 4 ? (on ? "HIGH" : "LOW") : (on ? "ON" : "OFF"));
    }
    if (value[0] != '\0') {
        const float wLabel = textWidth(value, 17.0f, true);
        text(value, r.x + r.width - 22.0f * s - wLabel, r.y + (r.height - 22.0f * s) * 0.5f, 17.0f,
             focused ? theme::amberStrong : theme::textMuted, true);
    }
}

MenuAction Ui::drawSettings(const platform::MenuInput& in, Settings& settings, int& focus, bool inGame) {
    const float s = uiScale();
    const float W = static_cast<float>(GetScreenWidth());
    const float H = static_cast<float>(GetScreenHeight());
    DrawRectangle(0, 0, static_cast<int>(W), static_cast<int>(H), Color{4, 7, 10, inGame ? 205 : 238});
    DrawRectangleGradientH(0, 0, static_cast<int>(W * 0.62f), static_cast<int>(H), Color{5, 8, 12, 235}, Color{5, 8, 12, 0});

    const float x = 72.0f * s;
    text("SYSTEM", x, H * 0.08f, 15.0f, theme::amber, false);
    text("SETTINGS", x - 3.0f * s, H * 0.105f, 72.0f, theme::text, true);

    const float rowX = W * 0.50f - 320.0f * s;
    const float rowW = 640.0f * s;
    const float rowH = 46.0f * s;
    const float gap = 8.0f * s;
    float y = H * 0.24f;

    const int count = 8;
    if (in.up) focus = wrap(focus - 1, count);
    if (in.down) focus = wrap(focus + 1, count);
    focus = focus < 0 ? 0 : (focus >= count ? count - 1 : focus);

    const float leftKey = focus > 0 ? 1.0f : 0.0f;
    (void)leftKey;
    for (int row = 0; row < 7; ++row) {
        const Rectangle r{rowX, y, rowW, rowH};
        const bool focused = focus == row;
        drawSettingsRow(settings, row, focused, r);

        const bool hover = CheckCollisionPointRec(in.mouse, r);
        const bool clicked = hover && in.click;
        if (clicked) focus = row;
        float dir = 0.0f;
        if (in.left) dir -= 1.0f;
        if (in.right) dir += 1.0f;
        if (row <= 3 && (focused || clicked)) {
            if (row <= 2) {
                float& v = row == 0 ? settings.masterVolume : (row == 1 ? settings.sfxVolume : settings.ambienceVolume);
                if (clicked && in.mouse.x >= rowX + rowW * 0.52f) {
                    v = clampf((in.mouse.x - (rowX + rowW * 0.54f)) / (rowW * 0.38f), 0.0f, 1.0f);
                } else if (focused && dir != 0.0f) {
                    v = clampf(v + dir * 0.05f, 0.0f, 1.0f);
                }
            } else {
                const float step = 0.1f;
                if (focused && dir != 0.0f) {
                    settings.sensitivity = clampf(settings.sensitivity + dir * step, 0.3f, 2.5f);
                } else if (clicked && in.mouse.x >= rowX + rowW * 0.52f) {
                    const float f = clampf((in.mouse.x - (rowX + rowW * 0.54f)) / (rowW * 0.38f), 0.0f, 1.0f);
                    settings.sensitivity = 0.3f + f * 2.2f;
                }
            }
        } else if (row >= 4 && row <= 6 && (focused || clicked)) {
            const bool toggle = (focused && in.confirm) || clicked;
            if (toggle) {
                if (row == 4) settings.highQuality = !settings.highQuality;
                else if (row == 5) settings.invertY = !settings.invertY;
                else settings.reducedMotion = !settings.reducedMotion;
            }
        }
        y += rowH + gap;
    }

    const bool backFocused = focus == 7;
    if (button(in, "BACK", rowX + 150.0f * s, y + 10.0f * s, 300.0f * s, backFocused, true)) return MenuAction::Back;
    if (in.back && !backFocused) return MenuAction::Back;
    if (backFocused && (in.back || in.pause)) return MenuAction::Back;
    return MenuAction::None;
}

MenuAction Ui::drawResults(const platform::MenuInput& in, const Game& game, int& focus) {
    const float s = uiScale();
    const float W = static_cast<float>(GetScreenWidth());
    const float H = static_cast<float>(GetScreenHeight());
    const bool won = game.state() == GameState::Won;
    DrawRectangle(0, 0, static_cast<int>(W), static_cast<int>(H), Color{4, 7, 10, 200});
    DrawRectangleGradientV(0, 0, static_cast<int>(W), static_cast<int>(H * 0.45f), Color{5, 8, 12, 220}, Color{5, 8, 12, 0});

    textCentered(won ? "EXTRACTION SUCCESSFUL" : "OVERRUN", W * 0.5f, H * 0.13f, 80.0f,
                 won ? theme::amber : theme::danger, true);
    textCentered(won ? "The shutter opened. You made it out." : "Checkpoint 14 is lost. The horde took the yard.",
                 W * 0.5f, H * 0.13f + 96.0f * s, 18.0f, theme::textMuted, false);

    const GameStats& st = game.stats();
    const int mins = static_cast<int>(st.time) / 60;
    const int secs = static_cast<int>(st.time) % 60;
    const float px = W * 0.5f - 270.0f * s;
    const float pw = 540.0f * s;
    float y = H * 0.34f;
    DrawRectangle(static_cast<int>(px), static_cast<int>(y - 14.0f * s), static_cast<int>(pw),
                  static_cast<int>(196.0f * s), Color{13, 20, 27, 220});
    DrawRectangleLinesEx(Rectangle{px, y - 14.0f * s, pw, 196.0f * s}, 1.0f * s, theme::border);

    struct Row { const char* label; char value[32]; };
    Row rows[5];
    rows[0] = {"TIME", {0}};
    std::snprintf(rows[0].value, sizeof(rows[0].value), "%02d:%02d", mins, secs);
    rows[1] = {"KILLS", {0}};
    std::snprintf(rows[1].value, sizeof(rows[1].value), "%d", st.kills);
    rows[2] = {"HEADSHOTS", {0}};
    std::snprintf(rows[2].value, sizeof(rows[2].value), "%d", st.headshots);
    rows[3] = {"WAVES CLEARED", {0}};
    std::snprintf(rows[3].value, sizeof(rows[3].value), "%d / %d", st.wavesCleared, kWaveCount);
    rows[4] = {"SCORE", {0}};
    std::snprintf(rows[4].value, sizeof(rows[4].value), "%d", st.score);

    for (int i = 0; i < 5; ++i) {
        text(rows[i].label, px + 24.0f * s, y, 17.0f, theme::textMuted, true);
        const float vw = textWidth(rows[i].value, 22.0f, true);
        text(rows[i].value, px + pw - 24.0f * s - vw, y - 3.0f * s, 22.0f, theme::text, true);
        y += 36.0f * s;
    }

    const int count = 2;
    if (in.up) focus = wrap(focus - 1, count);
    if (in.down) focus = wrap(focus + 1, count);
    focus = focus < 0 ? 0 : (focus >= count ? count - 1 : focus);

    const float bw = 330.0f * s;
    const float bh = 52.0f * s;
    float by = H * 0.72f;
    if (button(in, "RESTART RUN", W * 0.5f, by, bw, focus == 0, true) || in.restart) return MenuAction::Restart;
    by += bh + 14.0f * s;
    if (button(in, "TITLE", W * 0.5f, by, bw, focus == 1, false) || in.toTitle) return MenuAction::QuitToTitle;
    return MenuAction::None;
}

}  // namespace cp14::ui
