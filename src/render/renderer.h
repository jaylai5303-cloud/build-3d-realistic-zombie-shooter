#pragma once

#include "game/game.h"
#include "render/vfx.h"
#include "raylib.h"

#include <array>
#include <string>

namespace cp14::render {

struct RenderState {
    float alpha = 1.0f;
    Vec2 prevPlayerPos{};
    float prevYaw = 0.0f;
    float prevPitch = 0.0f;
    float prevJump = 0.0f;
    std::array<Vec2, kZombiePoolSize> prevZombiePos{};
    float fireKick = 0.0f;
    bool reloading = false;
    float reloadProgress = 0.0f;
    float swapAnim = 0.0f;
    float hitmarker = 0.0f;
    bool hitmarkerHead = false;
    float damageFlash = 0.0f;
    float fadeToBlack = 0.0f;
    float time = 0.0f;
    float rainAmount = 0.65f;
    float extractionGlow = 0.0f;
    bool showViewmodel = true;
    bool highQuality = true;
    bool reducedMotion = false;
};

class Renderer {
public:
    Renderer();
    ~Renderer();

    bool init(int width, int height, bool highQuality);
    void shutdown();
    void resize(int width, int height);
    void setQuality(bool high);
    void render(const Game& game, const RenderState& rs, const Vfx& vfx);

    Camera3D camera() const { return cam_; }
    bool projectToScreen(Vec3 world, Vector2& out) const;
    bool ready() const { return ready_; }
    const std::string& lastError() const { return error_; }

private:
    struct Impl;
    Impl* impl_ = nullptr;
    Camera3D cam_{};
    std::string error_;
    bool ready_ = false;
};

}  // namespace cp14::render
