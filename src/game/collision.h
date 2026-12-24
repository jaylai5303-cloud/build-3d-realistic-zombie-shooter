#pragma once

#include "game/types.h"

namespace cp14 {

struct RayHit {
    bool hit = false;
    float distance = 0.0f;
    Vec3 point{};
    Vec3 normal{0.0f, 1.0f, 0.0f};
};

class CollisionWorld {
public:
    virtual ~CollisionWorld() = default;
    virtual Vec2 moveCharacter(Vec2 position, Vec2 velocity, float dt, bool crouching) = 0;
    virtual float groundHeight(Vec2 position, bool crouching) const = 0;
    virtual RayHit raycast(Vec3 origin, Vec3 direction, float maxDistance) const = 0;
};

class FlatCollisionWorld final : public CollisionWorld {
public:
    Vec2 moveCharacter(Vec2 position, Vec2 velocity, float dt, bool) override {
        return position + velocity * dt;
    }
    float groundHeight(Vec2, bool) const override { return 0.0f; }
    RayHit raycast(Vec3, Vec3, float) const override { return {}; }
};

}  // namespace cp14
