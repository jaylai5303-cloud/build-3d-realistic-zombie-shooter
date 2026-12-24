#pragma once

#include "game/game.h"
#include "platform/input.h"
#include "platform/settings.h"
#include "render/renderer.h"
#include "raylib.h"

namespace cp14::ui {

enum class MenuAction { None, Start, Resume, Restart, Settings, Back, QuitToTitle };

struct HudState {
    float hitmarker = 0.0f;
    bool hitHead = false;
    float damageFlash = 0.0f;
    bool touchActive = false;
    float scopeBlend = 0.0f;
    float time = 0.0f;
};

class Ui {
public:
    bool init();
    void shutdown();

    MenuAction drawTitle(const platform::MenuInput& in, int& focus);
    MenuAction drawPause(const platform::MenuInput& in, int& focus);
    MenuAction drawSettings(const platform::MenuInput& in, Settings& settings, int& focus, bool inGame);
    MenuAction drawResults(const platform::MenuInput& in, const Game& game, int& focus);
    void drawHud(const Game& game, const render::Renderer& renderer, const HudState& hud);
    void drawRotateHint();

private:
    float uiScale() const;
    void text(const char* str, float x, float y, float size, Color color, bool heading) const;
    void textCentered(const char* str, float cx, float y, float size, Color color, bool heading) const;
    float textWidth(const char* str, float size, bool heading) const;
    bool button(const platform::MenuInput& in, const char* label, float cx, float y, float width, bool focused,
                bool primary) const;
    void drawSettingsRow(const Settings& settings, int row, bool focused, Rectangle r) const;

    Font heading_{};
    Font body_{};
    bool customHeading_ = false;
    bool customBody_ = false;
};

}  // namespace cp14::ui
