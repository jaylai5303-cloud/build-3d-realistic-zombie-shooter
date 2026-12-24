#pragma once

#include "game/types.h"

#include <array>

namespace cp14 {

struct ZombieDef {
    float maxHealth = 100.0f;
    float speed = 1.45f;
    float radius = 0.34f;
    float height = 1.78f;
    float damage = 14.0f;
    float attackInterval = 0.9f;
    float attackRange = 1.15f;
    float headY = 1.68f;
    float headRadius = 0.21f;
    float growlInterval = 4.0f;
};

const ZombieDef& zombieDef(ZombieKind kind);

constexpr float kZombieSpawnTime = 0.85f;
constexpr float kZombieDeathTime = 0.9f;

struct Zombie {
    bool active = false;
    bool dying = false;
    ZombieKind kind = ZombieKind::Walker;
    Vec2 position{};
    Vec2 velocity{};
    float yaw = 0.0f;
    float health = 0.0f;
    float attackCooldown = 0.0f;
    float hitFlash = 0.0f;
    float animPhase = 0.0f;
    float growlTimer = 0.0f;
    float spawnTime = kZombieSpawnTime;
    float deathTime = 0.0f;
    float deathDir = 1.0f;
    int serial = 0;
};

struct ZombieHit {
    bool hit = false;
    int index = -1;
    bool headshot = false;
    float distance = 0.0f;
    Vec3 point{};
};

class ZombiePool {
public:
    void clear();
    int spawn(ZombieKind kind, Vec2 position, float yaw);
    int aliveCount() const;

    Zombie& at(int index) { return zombies[static_cast<std::size_t>(index)]; }
    const Zombie& at(int index) const { return zombies[static_cast<std::size_t>(index)]; }
    ZombieHit raycast(Vec3 origin, Vec3 direction, float maxDistance) const;

    std::array<Zombie, kZombiePoolSize> zombies;
    int nextSerial = 1;
};

}  // namespace cp14
