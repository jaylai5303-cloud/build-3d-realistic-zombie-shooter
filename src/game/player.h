#pragma once

#include "game/collision.h"
#include "game/types.h"

namespace cp14 {

struct Player {
    Vec2 position{0.0f, 16.5f};
    float yaw = 0.0f;
    float pitch = 0.0f;
    float health = 100.0f;
    float maxHealth = 100.0f;
    float groundY = 0.0f;
    float eyeHeight = kStandingEyeHeight;
    float crouchBlend = 0.0f;
    float stepTime = 0.0f;
    float damageFlash = 0.0f;
    float speed = 0.0f;
    bool crouching = false;
    bool sprinting = false;
    bool aiming = false;
    float jumpHeight = 0.0f;
    float verticalVelocity = 0.0f;
    bool airborne = false;

    void reset(Vec2 start, float startYaw);
    Vec3 eyePosition() const;
    Vec2 forward2D() const;
    Vec3 forward3D() const;
};

struct StepInput {
    float moveForward = 0.0f;
    float moveRight = 0.0f;
    float yawDelta = 0.0f;
    float pitchDelta = 0.0f;
    bool fire = false;
    bool reload = false;
    bool swap = false;
    bool sprint = false;
    bool crouch = false;
    bool aim = false;
    bool jump = false;
};

constexpr float kJumpSpeed = 5.2f;
constexpr float kJumpGravity = 16.0f;

void updatePlayer(Player& player, const StepInput& input, CollisionWorld& collision, float dt);

}  // namespace cp14
