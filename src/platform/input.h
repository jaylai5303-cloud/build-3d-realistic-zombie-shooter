#pragma once

#include "game/player.h"
#include "platform/settings.h"
#include "raylib.h"

namespace cp14::platform {

struct MenuInput {
    bool click = false;
    Vector2 mouse{};
    bool up = false;
    bool down = false;
    bool left = false;
    bool right = false;
    bool confirm = false;
    bool back = false;
    bool restart = false;
    bool pause = false;
    bool settings = false;
    bool toTitle = false;
};

struct GameplayInput {
    StepInput step;
    bool pausePressed = false;
    bool firePressed = false;
    bool fireHeld = false;
};

class Input {
public:
    void init();
    void beginFrame();
    void pollMenu(MenuInput& out) const;
    void pollGameplay(float dt, const Settings& settings, GameplayInput& out);
    void clearStep();

private:
    Vector2 mouse_{};
    bool mouseDown_ = false;
    float frameWheel_ = 0.0f;
    bool reloadLatched_ = false;
    bool swapLatched_ = false;
    bool slot1Latched_ = false;
    bool slot2Latched_ = false;
    bool firePressedLatched_ = false;
    bool fireHeld_ = false;
    bool pauseLatched_ = false;
    float padRightX_ = 0.0f;
    float padRightY_ = 0.0f;
    float padLeftX_ = 0.0f;
    float padLeftY_ = 0.0f;
    bool usingPad_ = false;
};

}  // namespace cp14::platform
