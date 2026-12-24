#include "game/player.h"

#include <algorithm>

namespace cp14 {

void Player::reset(Vec2 start, float startYaw) {
    position = start;
    yaw = startYaw;
    pitch = 0.0f;
    health = 100.0f;
    maxHealth = 100.0f;
    groundY = 0.0f;
    eyeHeight = kStandingEyeHeight;
    crouchBlend = 0.0f;
    stepTime = 0.0f;
    damageFlash = 0.0f;
    speed = 0.0f;
    crouching = false;
    sprinting = false;
    aiming = false;
}

Vec3 Player::eyePosition() const {
    return {position.x, groundY + eyeHeight, position.z};
}

Vec2 Player::forward2D() const {
    return {std::sin(yaw), -std::cos(yaw)};
}

Vec3 Player::forward3D() const {
    const float cp = std::cos(pitch);
    return {std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp};
}

void updatePlayer(Player& player, const StepInput& input, CollisionWorld& collision, float dt) {
    player.yaw += input.yawDelta;
    player.pitch = clampf(player.pitch + input.pitchDelta, -1.32f, 1.32f);

    player.crouching = input.crouch;
    player.aiming = input.aim && !input.sprint;
    player.sprinting = input.sprint && !input.crouch && input.moveForward > 0.1f && !input.aim;

    float moveSpeed = 4.2f;
    if (player.crouching) moveSpeed = 2.15f;
    else if (player.sprinting) moveSpeed = 5.8f;
    else if (player.aiming) moveSpeed = 2.75f;

    const Vec2 forward = player.forward2D();
    const Vec2 right{std::cos(player.yaw), std::sin(player.yaw)};
    Vec2 wish = forward * input.moveForward + right * input.moveRight;
    const float wishLen = length(wish);
    if (wishLen > 1.0f) wish = wish / wishLen;

    const Vec2 velocity = wish * moveSpeed;
    player.groundY = collision.groundHeight(player.position, player.crouching);
    player.position = collision.moveCharacter(player.position, velocity, dt, player.crouching);
    player.groundY = collision.groundHeight(player.position, player.crouching);

    player.speed = length(velocity);
    player.stepTime += player.speed * dt * 1.75f;
    player.crouchBlend = moveToward(player.crouchBlend, player.crouching ? 1.0f : 0.0f, dt * 8.0f);
    const float bob = player.crouching || player.speed < 0.1f
        ? 0.0f
        : std::sin(player.stepTime * 2.0f) * 0.025f * (player.sprinting ? 1.4f : 1.0f);
    player.eyeHeight = kStandingEyeHeight + (kCrouchEyeHeight - kStandingEyeHeight) * player.crouchBlend + bob;
    player.damageFlash = std::max(0.0f, player.damageFlash - dt * 1.6f);
}

}  // namespace cp14
