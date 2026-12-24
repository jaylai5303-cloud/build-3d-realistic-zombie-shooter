#pragma once

#include "game/collision.h"
#include "world/checkpoint14.h"

#include <memory>

namespace cp14::platform {

class PhysicsWorld final : public CollisionWorld {
public:
    explicit PhysicsWorld(const world::LevelLayout& layout);
    ~PhysicsWorld() override;

    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    Vec2 moveCharacter(Vec2 position, Vec2 velocity, float dt, bool crouching) override;
    float groundHeight(Vec2 position, bool crouching) const override;
    RayHit raycast(Vec3 origin, Vec3 direction, float maxDistance) const override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace cp14::platform
