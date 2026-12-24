#include "ui/ui.h"
#include "ui/theme.h"

#include <cmath>
#include <cstdio>

namespace cp14::ui {

void Ui::drawHud(const Game& game, const render::Renderer& renderer, const HudState& hud) {
    const float s = uiScale();
    const float W = static_cast<float>(GetScreenWidth());
    const float H = static_cast<float>(GetScreenHeight());
    const Player& p = game.player();
    const Loadout& loadout = game.loadout();
    const WeaponState& wpn = loadout.current();
    const WaveDirector& waves = game.waves();
    const GameStats& st = game.stats();

    auto rect = [s](float x, float y, float w, float h) {
        return Rectangle{x * s, y * s, w * s, h * s};
    };

    // ---- Pistol scope lens (drawn first so the HUD panels stay readable on top) ----
    if (hud.scopeBlend > 0.001f) {
        const float cx = W * 0.5f;
        const float cy = H * 0.5f;
        const float t = clampf(hud.scopeBlend, 0.0f, 1.0f);
        const float ease = 1.0f - (1.0f - t) * (1.0f - t);
        const float minDim = std::fmin(W, H);
        const float lensR = minDim * 0.47f;
        const float farR = std::hypot(W, H) * 1.1f;
        const float r = lensR + (farR - lensR) * (1.0f - ease);
        DrawRing(Vector2{cx, cy}, r, farR, 0.0f, 360.0f, 96, theme::bgDeep);
        const float glass = clampf((t - 0.30f) / 0.70f, 0.0f, 1.0f);
        if (glass > 0.0f) {
            DrawCircleV(Vector2{cx, cy}, r, Fade(Color{6, 16, 20, 255}, 0.10f * glass));
            const Color shade = Fade(theme::bgDeep, 0.32f * glass);
            DrawRing(Vector2{cx, cy}, r * 0.80f, r, 0.0f, 360.0f, 96, shade);
            DrawRing(Vector2{cx, cy}, r * 0.90f, r, 0.0f, 360.0f, 96, shade);
            const float bezel = minDim * 0.016f;
            DrawRing(Vector2{cx, cy}, r - bezel, r, 0.0f, 360.0f, 96, Fade(theme::borderStrong, glass));
            DrawRing(Vector2{cx, cy}, r - bezel * 1.55f, r - bezel, 0.0f, 360.0f, 96, Fade(theme::surface, glass));
            const Color line = Fade(theme::text, 0.78f * glass);
            const float th = std::fmax(1.5f, 1.5f * s);
            const float gap = 7.0f * s;
            const float arm = r * 0.52f;
            DrawRectangleRec(Rectangle{cx - th * 0.5f, cy - arm, th, arm - gap}, line);
            DrawRectangleRec(Rectangle{cx - th * 0.5f, cy + gap, th, arm - gap}, line);
            DrawRectangleRec(Rectangle{cx - arm, cy - th * 0.5f, arm - gap, th}, line);
            DrawRectangleRec(Rectangle{cx + gap, cy - th * 0.5f, arm - gap, th}, line);
            for (int i = 1; i <= 3; ++i) {
                const float y = cy + gap + arm * 0.24f * static_cast<float>(i);
                const float w = (i == 3) ? 8.0f * s : 5.0f * s;
                DrawRectangleRec(Rectangle{cx - w, y, w * 2.0f, th}, line);
            }
            DrawCircleV(Vector2{cx, cy}, 2.2f * s, Fade(theme::amber, glass));
            textCentered("1.6x SCOPE", cx, cy + r * 0.66f, 13.0f, Fade(theme::textMuted, glass * 0.9f), true);
        }
    }

    // ---- Objective panel (top-left) ----
    {
        const Rectangle panel = rect(24.0f, 24.0f, 360.0f, 82.0f);
        DrawRectangleRec(panel, Color{7, 11, 15, 205});
        DrawRectangleRec(Rectangle{panel.x, panel.y, 3.0f * s, panel.height}, theme::amber);
        DrawRectangleLinesEx(panel, 1.0f * s, theme::border);
        text("OBJECTIVE", panel.x + 16.0f * s, panel.y + 10.0f * s, 12.5f, theme::amber, false);
        char line[96] = "";
        if (waves.extractionOpen()) {
            text("EXTRACTION OPEN", panel.x + 16.0f * s, panel.y + 26.0f * s, 26.0f, theme::text, true);
            text("Reach the shutter at the north gate", panel.x + 16.0f * s, panel.y + 55.0f * s, 14.0f,
                 theme::textMuted, false);
        } else {
            std::snprintf(line, sizeof(line), "WAVE %d / %d", waves.waveNumber(), kWaveCount);
            text(line, panel.x + 16.0f * s, panel.y + 26.0f * s, 26.0f, theme::text, true);
            if (waves.phase() == WavePhase::Intermission || waves.phase() == WavePhase::IntermissionWaiting) {
                std::snprintf(line, sizeof(line), "Next wave in %.1fs", std::fmax(0.0f, waves.intermissionLeft()));
                text(line, panel.x + 16.0f * s, panel.y + 55.0f * s, 14.0f, theme::amberStrong, false);
            } else {
                std::snprintf(line, sizeof(line), "%d alive / %d incoming", game.zombies().aliveCount(),
                              waves.remainingToSpawn());
                text(line, panel.x + 16.0f * s, panel.y + 55.0f * s, 14.0f, theme::textMuted, false);
            }
        }
    }

    // ---- Timer + kills (top-right) ----
    {
        char buf[64] = "";
        const int mins = static_cast<int>(st.time) / 60;
        const int secs = static_cast<int>(st.time) % 60;
        std::snprintf(buf, sizeof(buf), "%02d:%02d", mins, secs);
        const Rectangle panel = rect(1280.0f - 24.0f - 210.0f, 24.0f, 210.0f, 58.0f);
        const Rectangle screenPanel{panel.x * (W / 1280.0f), panel.y, panel.width * (W / 1280.0f), panel.height};
        const Rectangle r{W - 24.0f * s - 210.0f * s, 24.0f * s, 210.0f * s, 58.0f * s};
        (void)screenPanel;
        DrawRectangleRec(r, Color{7, 11, 15, 205});
        DrawRectangleLinesEx(r, 1.0f * s, theme::border);
        const float tw = textWidth(buf, 30.0f, true);
        text(buf, r.x + r.width - 16.0f * s - tw, r.y + 10.0f * s, 30.0f, theme::text, true);
        char k[48] = "";
        std::snprintf(k, sizeof(k), "KILLS %d", st.kills);
        text(k, r.x + 16.0f * s, r.y + 36.0f * s, 13.0f, theme::textMuted, false);
    }

    // ---- Health (bottom-left) ----
    {
        const float px = 24.0f * s;
        const float py = H - 112.0f * s;
        const float pw = 320.0f * s;
        const float ph = 88.0f * s;
        DrawRectangleRec(Rectangle{px, py, pw, ph}, Color{7, 11, 15, 205});
        DrawRectangleLinesEx(Rectangle{px, py, pw, ph}, 1.0f * s, theme::border);
        text("HEALTH", px + 16.0f * s, py + 10.0f * s, 12.5f, theme::textMuted, false);
        const float frac = clampf(p.health / p.maxHealth, 0.0f, 1.0f);
        Color barColor = frac > 0.5f ? theme::text : (frac > 0.25f ? theme::amber : theme::danger);
        if (frac <= 0.25f && std::fmod(hud.time, 0.7f) < 0.35f) barColor = theme::amberStrong;
        const float bx = px + 16.0f * s;
        const float by = py + 58.0f * s;
        const float bw = pw - 32.0f * s;
        DrawRectangleRec(Rectangle{bx, by, bw, 10.0f * s}, theme::border);
        DrawRectangleRec(Rectangle{bx, by, bw * frac, 10.0f * s}, barColor);
        char hp[16] = "";
        std::snprintf(hp, sizeof(hp), "%d", static_cast<int>(std::ceil(p.health)));
        text(hp, px + 16.0f * s, py + 24.0f * s, 38.0f, frac > 0.25f ? theme::text : theme::danger, true);
        if (p.crouching) {
            text("CROUCHED", bx + bw - textWidth("CROUCHED", 12.5f, false), py + 36.0f * s, 12.5f, theme::amber, false);
        }
    }

    // ---- Weapon + ammo (bottom-right) ----
    {
        const float pw = 320.0f * s;
        const float ph = 108.0f * s;
        const float px = W - 24.0f * s - pw;
        const float py = H - 132.0f * s;
        DrawRectangleRec(Rectangle{px, py, pw, ph}, Color{7, 11, 15, 205});
        DrawRectangleLinesEx(Rectangle{px, py, pw, ph}, 1.0f * s, theme::border);
        const bool shotgun = loadout.activeId() == WeaponId::Shotgun;
        text(shotgun ? "SHOTGUN" : "PISTOL", px + 16.0f * s, py + 10.0f * s, 17.0f, theme::amber, true);
        text("Q SWAP", px + pw - 16.0f * s - textWidth("Q SWAP", 12.5f, false), py + 14.0f * s, 12.5f, theme::textFaint,
             false);

        char loaded[16] = "";
        std::snprintf(loaded, sizeof(loaded), "%d", wpn.loaded);
        char reserve[32] = "";
        std::snprintf(reserve, sizeof(reserve), "/ %d", wpn.reserve);
        const float lw = textWidth(loaded, 44.0f, true);
        const float rw = textWidth(reserve, 20.0f, false);
        text(loaded, px + pw - 16.0f * s - rw - 12.0f * s - lw, py + 34.0f * s, 44.0f,
             wpn.loaded == 0 ? theme::danger : theme::text, true);
        text(reserve, px + pw - 16.0f * s - rw, py + 54.0f * s, 20.0f, theme::textMuted, false);

        if (wpn.reloading) {
            const float total = wpn.reloadTotal > 0.001f ? wpn.reloadTotal : 1.0f;
            const float prog = clampf(1.0f - wpn.reloadRemaining / total, 0.0f, 1.0f);
            const float bx = px + 16.0f * s;
            const float bw = pw - 32.0f * s;
            DrawRectangleRec(Rectangle{bx, py + ph - 18.0f * s, bw, 6.0f * s}, theme::border);
            DrawRectangleRec(Rectangle{bx, py + ph - 18.0f * s, bw * prog, 6.0f * s}, theme::amber);
            text("RELOADING", px + 16.0f * s, py + 80.0f * s, 12.5f, theme::amber, false);
        } else if (wpn.loaded == 0) {
            const bool blink = std::fmod(hud.time, 0.8f) < 0.55f;
            text("PRESS R TO RELOAD", px + 16.0f * s, py + 82.0f * s, 13.5f, blink ? theme::amberStrong : theme::textMuted,
                 false);
        } else if (loadout.swapping()) {
            text("SWAPPING", px + 16.0f * s, py + 82.0f * s, 12.5f, theme::textMuted, false);
        }
    }

    // ---- Crosshair ----
    {
        const float cx = W * 0.5f;
        const float cy = H * 0.5f;
        const float gap = (p.aiming ? 5.0f : 8.0f) * s + wpn.bloom * 4.0f * s + p.speed * 0.7f * s;
        const float len = 8.0f * s;
        const float th = std::fmax(1.5f, 2.0f * s);
        const Color c{232, 238, 242, 215};
        if (hud.scopeBlend < 0.01f) {
            DrawRectangleRec(Rectangle{cx - th * 0.5f, cy - gap - len, th, len}, c);
            DrawRectangleRec(Rectangle{cx - th * 0.5f, cy + gap, th, len}, c);
            DrawRectangleRec(Rectangle{cx - gap - len, cy - th * 0.5f, len, th}, c);
            DrawRectangleRec(Rectangle{cx + gap, cy - th * 0.5f, len, th}, c);
            DrawCircle(static_cast<int>(cx), static_cast<int>(cy), 1.6f * s, c);
        }

        if (hud.hitmarker > 0.0f) {
            const float a = clampf(hud.hitmarker, 0.0f, 1.0f);
            const Color hc{hud.hitHead ? theme::amber.r : theme::text.r, hud.hitHead ? theme::amber.g : theme::text.g,
                           hud.hitHead ? theme::amber.b : theme::text.b,
                           static_cast<unsigned char>(a * 255.0f)};
            const float r0 = (9.0f + (1.0f - a) * 5.0f) * s;
            const float r1 = r0 + 8.0f * s;
            const float t = 2.4f * s;
            for (int i = 0; i < 4; ++i) {
                const float sx = (i == 0 || i == 3) ? -1.0f : 1.0f;
                const float sy = (i < 2) ? -1.0f : 1.0f;
                const float x0 = cx + sx * r0 * 0.7071f;
                const float y0 = cy + sy * r0 * 0.7071f;
                const float x1 = cx + sx * r1 * 0.7071f;
                const float y1 = cy + sy * r1 * 0.7071f;
                DrawLineEx(Vector2{x0, y0}, Vector2{x1, y1}, t, hc);
            }
        }
    }

    // ---- Extraction marker ----
    if (waves.extractionOpen()) {
        Vector2 sp{};
        if (renderer.projectToScreen({0.0f, 1.6f, -22.6f}, sp)) {
            const float pulse = 0.6f + 0.4f * std::sin(hud.time * 5.0f);
            const Color c{255, 176, 0, static_cast<unsigned char>(pulse * 255.0f)};
            const float d = 14.0f * s;
            DrawLineEx(Vector2{sp.x, sp.y - d}, Vector2{sp.x + d, sp.y}, 2.5f * s, c);
            DrawLineEx(Vector2{sp.x + d, sp.y}, Vector2{sp.x, sp.y + d}, 2.5f * s, c);
            DrawLineEx(Vector2{sp.x, sp.y + d}, Vector2{sp.x - d, sp.y}, 2.5f * s, c);
            DrawLineEx(Vector2{sp.x - d, sp.y}, Vector2{sp.x, sp.y - d}, 2.5f * s, c);
            textCentered("EXTRACTION", sp.x, sp.y + d + 6.0f * s, 16.0f, theme::amber, true);
        }
    }

    // ---- First-run control hint ----
    if (!hud.touchActive && st.time < 9.0f && game.state() == GameState::Playing) {
        const float alpha = clampf((9.0f - st.time) / 1.5f, 0.0f, 1.0f);
        const char* hint = "WASD move  /  Space jump  /  LMB fire  /  RMB aim  /  R reload  /  Q swap  /  Shift sprint  /  C crouch";
        const Color c{147, 164, 178, static_cast<unsigned char>(alpha * 220.0f)};
        textCentered(hint, W * 0.5f, H - 44.0f * s, 13.5f, c, false);
    }
}

void Ui::drawRotateHint() {
    const float W = static_cast<float>(GetScreenWidth());
    const float H = static_cast<float>(GetScreenHeight());
    DrawRectangle(0, 0, static_cast<int>(W), static_cast<int>(H), Color{4, 7, 10, 225});
    textCentered("ROTATE YOUR DEVICE", W * 0.5f, H * 0.42f, 32.0f, theme::text, true);
    textCentered("Checkpoint 14 plays best in landscape", W * 0.5f, H * 0.42f + 46.0f * uiScale(), 16.0f,
                 theme::textMuted, false);
}

}  // namespace cp14::ui
