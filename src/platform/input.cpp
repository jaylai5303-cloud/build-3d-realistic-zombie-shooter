#include "platform/input.h"

#include <cmath>

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>

EM_JS(float, cp14TouchMoveX, (), {
    return (window.Checkpoint14Shell && window.Checkpoint14Shell.touch) ? window.Checkpoint14Shell.touch.moveX : 0;
});
EM_JS(float, cp14TouchMoveY, (), {
    return (window.Checkpoint14Shell && window.Checkpoint14Shell.touch) ? window.Checkpoint14Shell.touch.moveY : 0;
});
EM_JS(bool, cp14TouchFire, (), {
    return !!(window.Checkpoint14Shell && window.Checkpoint14Shell.touch && window.Checkpoint14Shell.touch.fire);
});
EM_JS(bool, cp14TouchAim, (), {
    return !!(window.Checkpoint14Shell && window.Checkpoint14Shell.touch && window.Checkpoint14Shell.touch.aim);
});
EM_JS(int, cp14TouchConsumeAction, (const char* name), {
    return (window.Checkpoint14Shell && window.Checkpoint14Shell.consumeAction)
        ? window.Checkpoint14Shell.consumeAction(UTF8ToString(name))
        : 0;
});
EM_JS(void, cp14TouchConsumeLook, (float* dx, float* dy), {
    var r = (window.Checkpoint14Shell && window.Checkpoint14Shell.consumeLook)
        ? window.Checkpoint14Shell.consumeLook()
        : { dx: 0, dy: 0 };
    HEAPF32[dx >> 2] = r.dx || 0;
    HEAPF32[dy >> 2] = r.dy || 0;
});
#else
static float cp14TouchMoveX() { return 0.0f; }
static float cp14TouchMoveY() { return 0.0f; }
static bool cp14TouchFire() { return false; }
static bool cp14TouchAim() { return false; }
static int cp14TouchConsumeAction(const char*) { return 0; }
static void cp14TouchConsumeLook(float* dx, float* dy) {
    *dx = 0.0f;
    *dy = 0.0f;
}
#endif

namespace cp14::platform {

namespace {
bool padAvailable() {
    return IsGamepadAvailable(0);
}
}  // namespace

void Input::init() {
    mouse_ = GetMousePosition();
}

void Input::beginFrame() {
    mouse_ = GetMousePosition();
    mouseDown_ = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    frameWheel_ = GetMouseWheelMove();
    if (IsKeyPressed(KEY_R) || (padAvailable() && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT))) {
        reloadLatched_ = true;
    }
    if (IsKeyPressed(KEY_Q) || IsKeyPressed(KEY_TAB) || (padAvailable() && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_UP))) {
        swapLatched_ = true;
    }
    if (IsKeyPressed(KEY_ONE)) slot1Latched_ = true;
    if (IsKeyPressed(KEY_TWO)) slot2Latched_ = true;
    if (std::fabs(frameWheel_) > 0.01f) swapLatched_ = true;
    if (cp14TouchConsumeAction("reload") > 0) reloadLatched_ = true;
    if (cp14TouchConsumeAction("swap") > 0) swapLatched_ = true;

    bool fireDown = (mouseDown_ && IsCursorHidden()) ||
                    (padAvailable() && GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_TRIGGER) > 0.35f) || cp14TouchFire();
    if (fireDown && !fireHeld_) firePressedLatched_ = true;
    fireHeld_ = fireDown;

    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_P)) pauseLatched_ = true;
    if (padAvailable() && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT)) pauseLatched_ = true;

    usingPad_ = padAvailable() &&
                (std::fabs(GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X)) > 0.15f ||
                 std::fabs(GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y)) > 0.15f ||
                 std::fabs(GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_X)) > 0.15f ||
                 std::fabs(GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_Y)) > 0.15f ||
                 IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_UP) || IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN));
    padLeftX_ = padAvailable() ? GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X) : 0.0f;
    padLeftY_ = padAvailable() ? GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y) : 0.0f;
    padRightX_ = padAvailable() ? GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_X) : 0.0f;
    padRightY_ = padAvailable() ? GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_Y) : 0.0f;
    if (std::fabs(padRightX_) > 0.18f || std::fabs(padRightY_) > 0.18f) usingPad_ = true;
}

void Input::pollMenu(MenuInput& out) const {
    out = MenuInput{};
    out.click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || cp14TouchConsumeAction("fire") > 0;
    out.mouse = GetMousePosition();
    out.up = IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W);
    out.down = IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S);
    out.left = IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A);
    out.right = IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D);
    out.confirm = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || IsKeyPressed(KEY_SPACE);
    out.back = IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACKSPACE);
    out.restart = IsKeyPressed(KEY_R);
    out.pause = IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_P);
    out.settings = IsKeyPressed(KEY_S);
    out.toTitle = IsKeyPressed(KEY_T);
    if (padAvailable()) {
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN)) out.confirm = true;
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT)) out.back = true;
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_UP)) out.up = true;
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN)) out.down = true;
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT)) out.left = true;
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) out.right = true;
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT)) out.pause = true;
    }
}

void Input::pollGameplay(float dt, const Settings& settings, GameplayInput& out) {
    out = GameplayInput{};
    StepInput& step = out.step;

    float moveF = 0.0f;
    float moveR = 0.0f;
    if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) moveF += 1.0f;
    if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) moveF -= 1.0f;
    if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) moveR += 1.0f;
    if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) moveR -= 1.0f;

    const float touchX = cp14TouchMoveX();
    const float touchY = cp14TouchMoveY();
    if (std::fabs(touchX) > 0.01f || std::fabs(touchY) > 0.01f) {
        moveR += touchX;
        moveF -= touchY;
    }
    if (padAvailable()) {
        const float dead = 0.18f;
        const float lx = std::fabs(padLeftX_) > dead ? padLeftX_ : 0.0f;
        const float ly = std::fabs(padLeftY_) > dead ? padLeftY_ : 0.0f;
        moveR += lx;
        moveF -= ly;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_UP)) moveF += 1.0f;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN)) moveF -= 1.0f;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) moveR += 1.0f;
        if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT)) moveR -= 1.0f;
    }
    step.moveForward = clampf(moveF, -1.0f, 1.0f);
    step.moveRight = clampf(moveR, -1.0f, 1.0f);

    const float sens = 0.0022f * settings.sensitivity;
    const float invert = settings.invertY ? -1.0f : 1.0f;
    if (IsCursorHidden()) {
        const Vector2 md = GetMouseDelta();
        step.yawDelta += md.x * sens;
        step.pitchDelta -= md.y * sens * invert;
    }
    float tdx = 0.0f, tdy = 0.0f;
    cp14TouchConsumeLook(&tdx, &tdy);
    step.yawDelta += tdx * 0.0045f * settings.sensitivity;
    step.pitchDelta -= tdy * 0.0035f * settings.sensitivity * invert;
    if (padAvailable()) {
        const float dead = 0.2f;
        const float rx = std::fabs(padRightX_) > dead ? padRightX_ : 0.0f;
        const float ry = std::fabs(padRightY_) > dead ? padRightY_ : 0.0f;
        step.yawDelta += rx * 2.6f * settings.sensitivity * dt;
        step.pitchDelta -= ry * 2.0f * settings.sensitivity * invert * dt;
    }

    const bool triggerFire = padAvailable() && GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_TRIGGER) > 0.35f;
    out.fireHeld = (mouseDown_ && IsCursorHidden()) || triggerFire || cp14TouchFire();
    out.firePressed = firePressedLatched_;
    step.fire = out.fireHeld;
    step.reload = reloadLatched_;
    step.swap = swapLatched_ || slot1Latched_ || slot2Latched_;
    step.sprint = IsKeyDown(KEY_LEFT_SHIFT) || (padAvailable() && IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_THUMB)) ||
                  (std::sqrt(touchX * touchX + touchY * touchY) > 0.85f);
    step.crouch = IsKeyDown(KEY_C) || IsKeyDown(KEY_LEFT_CONTROL) ||
                  (padAvailable() && IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT));
    step.aim = IsMouseButtonDown(MOUSE_BUTTON_RIGHT) ||
               (padAvailable() && GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_TRIGGER) > 0.35f) || cp14TouchAim();
    step.jump = IsKeyDown(KEY_SPACE) ||
                (padAvailable() && IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN)) ||
                cp14TouchConsumeAction("jump") > 0;
    out.pausePressed = pauseLatched_;

    reloadLatched_ = false;
    swapLatched_ = false;
    slot1Latched_ = false;
    slot2Latched_ = false;
    firePressedLatched_ = false;
    pauseLatched_ = false;
}

void Input::clearStep() {
    reloadLatched_ = false;
    swapLatched_ = false;
    slot1Latched_ = false;
    slot2Latched_ = false;
    firePressedLatched_ = false;
    pauseLatched_ = false;
}

}  // namespace cp14::platform
