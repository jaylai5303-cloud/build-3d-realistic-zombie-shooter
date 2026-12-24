#include "audio/audio.h"
#include "game/game.h"
#include "platform/input.h"
#include "platform/physics.h"
#include "platform/settings.h"
#include "platform/touch.h"
#include "render/renderer.h"
#include "render/vfx.h"
#include "ui/theme.h"
#include "ui/ui.h"
#include "world/checkpoint14.h"

#include "raylib.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#endif

namespace {

using namespace cp14;

const char* kRunGuide = "python3 tools/import_assets.py --download --import";

const char* kRequiredAssets[] = {
    "assets/manifest.json",
    "assets/fonts/BarlowCondensed-Bold.ttf",
    "assets/fonts/Inter-Variable.ttf",
    "assets/textures/asphalt_02/asphalt_02_diff_1k.jpg",
    "assets/textures/asphalt_02/asphalt_02_nor_gl_1k.jpg",
    "assets/textures/asphalt_02/asphalt_02_rough_1k.jpg",
    "assets/textures/asphalt_02/asphalt_02_ao_1k.jpg",
    "assets/textures/concrete_floor_worn_001/concrete_floor_worn_001_diff_1k.jpg",
    "assets/textures/concrete_floor_worn_001/concrete_floor_worn_001_nor_gl_1k.jpg",
    "assets/textures/concrete_floor_worn_001/concrete_floor_worn_001_rough_1k.jpg",
    "assets/textures/concrete_floor_worn_001/concrete_floor_worn_001_ao_1k.jpg",
    "assets/textures/metal_plate/metal_plate_diff_1k.jpg",
    "assets/textures/metal_plate/metal_plate_nor_gl_1k.jpg",
    "assets/textures/metal_plate/metal_plate_rough_1k.jpg",
    "assets/textures/metal_plate/metal_plate_ao_1k.jpg",
    "assets/audio/weapons/pistol_shot.wav",
    "assets/audio/weapons/magnum_shot.wav",
    "assets/audio/ambience/rain_01.ogg",
    "assets/audio/zombie/zombie-01.wav",
};

int showMissingAssets(const std::vector<std::string>& missing) {
    while (!WindowShouldClose()) {
        BeginDrawing();
        ClearBackground(cp14::ui::theme::bg);
        DrawText("CHECKPOINT 14 - MISSING ASSETS", 60, 56, 34, cp14::ui::theme::amber);
        DrawText("Required game files were not found. Run this from the project root:", 60, 108, 20,
                 cp14::ui::theme::text);
        DrawText(kRunGuide, 60, 140, 20, cp14::ui::theme::text);
        int y = 192;
        for (const std::string& path : missing) {
            if (y > GetScreenHeight() - 96) {
                DrawText("...", 60, y, 18, cp14::ui::theme::danger);
                break;
            }
            DrawText(TextFormat("missing: %s", path.c_str()), 60, y, 18, cp14::ui::theme::danger);
            y += 24;
        }
        DrawText("Press Esc to quit.", 60, y + 18, 18, cp14::ui::theme::textMuted);
        EndDrawing();
        if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_ENTER)) {
#if defined(__EMSCRIPTEN__)
            emscripten_force_exit(1);
#else
            return 1;
#endif
        }
    }
    return 0;
}

class App {
public:
    bool init() {
        layout_ = cp14::world::makeCheckpoint14();
        physics_ = std::make_unique<cp14::platform::PhysicsWorld>(layout_);
        game_.configure(layout_);
        game_.setCollisionWorld(physics_.get());
        game_.reset();

        if (!renderer_.init(GetScreenWidth(), GetScreenHeight(), settings_.highQuality)) {
            return false;
        }
        vfx_.reset();
        audio_.init();
        audio_.applySettings(settings_);
        input_.init();
        ui_.init();
        cp14::platform::touchInstallShell();
        resetVisual();
        lastW_ = GetScreenWidth();
        lastH_ = GetScreenHeight();
        return true;
    }

    void shutdown() {
        ui_.shutdown();
        audio_.shutdown();
        renderer_.shutdown();
        physics_.reset();
    }

    void requestFocusLost() {
        if (game_.state() == cp14::GameState::Playing && !showSettings_) {
            if (game_.pauseIfPlaying()) {
                pausedByFocus_ = true;
                pauseFocus_ = 0;
                accumulator_ = 0.0f;
            }
        }
    }

    void requestRestart() {
        if (game_.state() != cp14::GameState::Title) {
            startRun();
        }
    }

    void requestResume() {
        if (game_.state() == cp14::GameState::Paused && !showSettings_) {
            game_.resumeIfPaused();
            pausedByFocus_ = false;
            pauseFocus_ = 0;
        }
    }

    void frame() {
        using namespace cp14;
        const float frameDt = clampf(GetFrameTime(), 0.0f, 0.1f);
        time_ += frameDt;
        const int sw = GetScreenWidth();
        const int sh = GetScreenHeight();
        if ((sw != lastW_ || sh != lastH_) && sw > 0 && sh > 0) {
            lastW_ = sw;
            lastH_ = sh;
            renderer_.resize(sw, sh);
        }

        input_.beginFrame();
        platform::MenuInput menu{};
        input_.pollMenu(menu);

#if !defined(__EMSCRIPTEN__)
        if (game_.state() == GameState::Playing && !showSettings_ && !IsWindowFocused()) {
            requestFocusLost();
        }
#endif

        if (game_.state() == GameState::Playing && !showSettings_ && !pausedByFocus_) {
            accumulator_ += frameDt;
            int steps = 0;
            while (accumulator_ >= kFixedDt && steps < 8) {
                platform::GameplayInput gi{};
                input_.pollGameplay(kFixedDt, settings_, gi);
                if (gi.pausePressed) {
                    if (game_.pauseIfPlaying()) {
                        pauseFocus_ = 0;
                    }
                    accumulator_ = 0.0f;
                    break;
                }
                if (gi.firePressed) fireKick_ = 1.0f;
                savePrevious();
                game_.step(gi.step);
                consumeEvents();
                accumulator_ -= kFixedDt;
                ++steps;
                if (game_.state() != GameState::Playing) {
                    accumulator_ = 0.0f;
                    break;
                }
            }
            if (steps >= 8) accumulator_ = 0.0f;
            renderAlpha_ = game_.state() == GameState::Playing ? clampf(accumulator_ / kFixedDt, 0.0f, 1.0f) : 1.0f;
        } else {
            accumulator_ = 0.0f;
            input_.clearStep();
            renderAlpha_ = 1.0f;
        }

#if !defined(__EMSCRIPTEN__)
        const bool wantCapture = game_.state() == GameState::Playing && !showSettings_ && IsWindowFocused();
        if (wantCapture && !IsCursorHidden()) DisableCursor();
        if (!wantCapture && IsCursorHidden()) EnableCursor();
#endif

        fireKick_ = std::max(0.0f, fireKick_ - frameDt * 7.5f);
        hitmarker_ = std::max(0.0f, hitmarker_ - frameDt * 3.2f);
        damageFlash_ = std::max(0.0f, damageFlash_ - frameDt * 2.4f);
        const float swapTarget = game_.loadout().swapping()
                                     ? std::sin(clampf(game_.loadout().swapProgress(), 0.0f, 1.0f) * kPi)
                                     : 0.0f;
        swapAnim_ += (swapTarget - swapAnim_) * clampf(frameDt * 22.0f, 0.0f, 1.0f);
        {
            const bool pistolScope = game_.state() == GameState::Playing &&
                                     game_.loadout().activeId() == WeaponId::Pistol && game_.player().aiming &&
                                     !game_.player().crouching && !game_.loadout().current().reloading &&
                                     !game_.loadout().swapping();
            const float scopeTarget = pistolScope ? 1.0f : 0.0f;
            scopeBlend_ += (scopeTarget - scopeBlend_) * clampf(frameDt * 15.0f, 0.0f, 1.0f);
            if (std::fabs(scopeTarget - scopeBlend_) < 0.004f) scopeBlend_ = scopeTarget;
        }

        vfx_.update(frameDt);
        audio_.applySettings(settings_);
        audio_.update(frameDt, game_);
        renderer_.setQuality(settings_.highQuality);

        fillRenderState();

        BeginDrawing();
        renderer_.render(game_, rs_, vfx_);
        ui::MenuAction action = ui::MenuAction::None;
        switch (game_.state()) {
            case GameState::Title:
                action = showSettings_ ? ui_.drawSettings(menu, settings_, settingsFocus_, false)
                                       : ui_.drawTitle(menu, titleFocus_);
                break;
            case GameState::Playing:
                if (showSettings_) {
                    action = ui_.drawSettings(menu, settings_, settingsFocus_, true);
                } else {
                    ui::HudState hud{};
                    hud.hitmarker = clampf(hitmarker_, 0.0f, 1.0f);
                    hud.hitHead = hitHead_;
                    hud.damageFlash = damageFlash_;
                    hud.touchActive = platform::touchCoarse();
                    hud.scopeBlend = scopeBlend_;
                    hud.time = time_;
                    ui_.drawHud(game_, renderer_, hud);
                }
                break;
            case GameState::Paused:
                action = showSettings_ ? ui_.drawSettings(menu, settings_, settingsFocus_, true)
                                       : ui_.drawPause(menu, pauseFocus_);
                break;
            case GameState::Won:
            case GameState::Lost:
                action = ui_.drawResults(menu, game_, resultsFocus_);
                break;
        }
        EndDrawing();

        handleAction(action);
    }

private:
    void savePrevious() {
        const Player& p = game_.player();
        rs_.prevPlayerPos = p.position;
        rs_.prevYaw = p.yaw;
        rs_.prevPitch = p.pitch;
        rs_.prevJump = p.jumpHeight;
        for (int i = 0; i < kZombiePoolSize; ++i) {
            rs_.prevZombiePos[static_cast<std::size_t>(i)] = game_.zombies().at(i).position;
        }
    }

    void resetVisual() {
        accumulator_ = 0.0f;
        renderAlpha_ = 1.0f;
        fireKick_ = 0.0f;
        swapAnim_ = 0.0f;
        scopeBlend_ = 0.0f;
        hitmarker_ = 0.0f;
        hitHead_ = false;
        damageFlash_ = 0.0f;
        vfx_.reset();
        input_.clearStep();
        savePrevious();
    }

    void startRun() {
        game_.startRun();
        game_.clearEvents();
        showSettings_ = false;
        pausedByFocus_ = false;
        titleFocus_ = 0;
        pauseFocus_ = 0;
        resultsFocus_ = 0;
        resetVisual();
    }

    void consumeEvents() {
        const std::vector<GameEvent> events = game_.takeEvents();
        if (events.empty()) return;
        const Vec3 eye = game_.player().eyePosition();
        const float yaw = game_.player().yaw;
        const int weapon = static_cast<int>(game_.loadout().activeId());
        for (const GameEvent& ev : events) {
            audio_.handleEvent(ev, eye, yaw);
            vfx_.handleEvent(ev, eye, yaw, settings_.reducedMotion, weapon);
            switch (ev.type) {
                case EventType::Shot:
                    fireKick_ = 1.0f;
                    break;
                case EventType::Hit:
                    hitmarker_ = 1.0f;
                    hitHead_ = false;
                    break;
                case EventType::Headshot:
                    hitmarker_ = 1.0f;
                    hitHead_ = true;
                    break;
                case EventType::PlayerDamaged:
                    damageFlash_ = 1.0f;
                    break;
                default:
                    break;
            }
        }
    }

    void fillRenderState() {
        using namespace cp14;
        rs_.alpha = renderAlpha_;
        rs_.time = time_;
        rs_.fireKick = fireKick_;
        const WeaponState& weapon = game_.loadout().current();
        rs_.reloading = weapon.reloading;
        rs_.reloadProgress = (weapon.reloading && weapon.reloadTotal > 0.0f)
                                 ? clampf(1.0f - weapon.reloadRemaining / weapon.reloadTotal, 0.0f, 1.0f)
                                 : 0.0f;
        rs_.swapAnim = swapAnim_;
        rs_.hitmarker = clampf(hitmarker_, 0.0f, 1.0f);
        rs_.hitmarkerHead = hitHead_;
        rs_.damageFlash = std::max(damageFlash_, game_.player().damageFlash * 0.7f);
        rs_.highQuality = settings_.highQuality;
        rs_.reducedMotion = settings_.reducedMotion;
        rs_.rainAmount = 0.65f;
        rs_.extractionGlow = game_.waves().extractionOpen() ? 0.6f + 0.4f * std::sin(time_ * 4.0f) : 0.0f;
        if (game_.state() == GameState::Title) {
            savePrevious();
            renderAlpha_ = 1.0f;
            rs_.alpha = 1.0f;
            rs_.showViewmodel = false;
            rs_.fadeToBlack = 0.0f;
        } else if (game_.state() == GameState::Won || game_.state() == GameState::Lost) {
            rs_.showViewmodel = false;
            rs_.fadeToBlack = 0.3f;
        } else {
            rs_.showViewmodel = true;
            rs_.fadeToBlack = 0.0f;
        }
    }

    void handleAction(ui::MenuAction action) {
        using ui::MenuAction;
        switch (action) {
            case MenuAction::Start:
            case MenuAction::Restart:
                startRun();
                break;
            case MenuAction::Resume:
                if (showSettings_) {
                    showSettings_ = false;
                } else if (game_.state() == cp14::GameState::Paused) {
                    game_.resumeIfPaused();
                    pausedByFocus_ = false;
                }
                break;
            case MenuAction::Settings:
                showSettings_ = true;
                settingsFocus_ = 0;
                break;
            case MenuAction::Back:
                showSettings_ = false;
                break;
            case MenuAction::QuitToTitle:
                game_.toTitle();
                game_.clearEvents();
                showSettings_ = false;
                pausedByFocus_ = false;
                titleFocus_ = 0;
                resetVisual();
                break;
            case MenuAction::None:
                break;
        }
    }

    cp14::Settings settings_{};
    cp14::world::LevelLayout layout_{};
    std::unique_ptr<cp14::platform::PhysicsWorld> physics_{};
    cp14::Game game_{};
    cp14::render::Renderer renderer_{};
    cp14::render::Vfx vfx_{};
    cp14::audio::Audio audio_{};
    cp14::platform::Input input_{};
    cp14::ui::Ui ui_{};
    cp14::render::RenderState rs_{};

    bool showSettings_ = false;
    bool pausedByFocus_ = false;
    int titleFocus_ = 0;
    int settingsFocus_ = 0;
    int pauseFocus_ = 0;
    int resultsFocus_ = 0;

    float accumulator_ = 0.0f;
    float renderAlpha_ = 1.0f;
    float time_ = 0.0f;
    float fireKick_ = 0.0f;
    float swapAnim_ = 0.0f;
    float scopeBlend_ = 0.0f;
    float hitmarker_ = 0.0f;
    bool hitHead_ = false;
    float damageFlash_ = 0.0f;
    int lastW_ = 0;
    int lastH_ = 0;
};

App* gApp = nullptr;

#if defined(__EMSCRIPTEN__)
void webFrame() {
    if (gApp != nullptr) gApp->frame();
}
#endif

}  // namespace

#if defined(__EMSCRIPTEN__)
extern "C" {
EMSCRIPTEN_KEEPALIVE void cp14_focus_lost() {
    if (gApp != nullptr) gApp->requestFocusLost();
}
EMSCRIPTEN_KEEPALIVE void cp14_restart() {
    if (gApp != nullptr) gApp->requestRestart();
}
EMSCRIPTEN_KEEPALIVE void cp14_resume() {
    if (gApp != nullptr) gApp->requestResume();
}
EMSCRIPTEN_KEEPALIVE void cp14_resize(int width, int height) {
    if (width > 0 && height > 0) {
        SetWindowSize(std::min(width, 1920), std::min(height, 1080));
    }
}
}
#endif

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT);
    InitWindow(1280, 720, "Checkpoint 14");
    if (!IsWindowReady()) {
        TraceLog(LOG_WARNING, "CP14: no display available, the game window was not opened");
        return 0;
    }
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);

    std::vector<std::string> missing;
    for (const char* path : kRequiredAssets) {
        if (!FileExists(path)) missing.emplace_back(path);
    }
    if (!missing.empty()) {
        showMissingAssets(missing);
        CloseWindow();
        return 1;
    }

    App app;
    if (!app.init()) {
        app.shutdown();
        CloseWindow();
        return 1;
    }

    gApp = &app;
#if defined(__EMSCRIPTEN__)
    emscripten_set_main_loop(webFrame, 0, 1);
#else
    while (!WindowShouldClose()) {
        app.frame();
    }
#endif
    gApp = nullptr;
    app.shutdown();
    CloseWindow();
    return 0;
}
