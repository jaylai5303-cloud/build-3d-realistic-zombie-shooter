#include "game/zombies.h"

#include <cmath>
#include <limits>

namespace cp14 {

namespace {

float raySphere(Vec3 origin, Vec3 dir, Vec3 center, float radius) {
    const Vec3 oc = origin - center;
    const float b = dot(oc, dir);
    const float c = dot(oc, oc) - radius * radius;
    const float disc = b * b - c;
    if (disc < 0.0f) return -1.0f;
    const float t = -b - std::sqrt(disc);
    return t >= 0.0f ? t : -1.0f;
}

float rayCapsuleY(Vec3 origin, Vec3 dir, Vec3 base, float y0, float y1, float radius) {
    const float ox = origin.x - base.x;
    const float oz = origin.z - base.z;
    const float a = dir.x * dir.x + dir.z * dir.z;
    const float b = ox * dir.x + oz * dir.z;
    const float c = ox * ox + oz * oz - radius * radius;
    float best = -1.0f;

    if (a > 1e-8f) {
        const float disc = b * b - a * c;
        if (disc >= 0.0f) {
            const float t = (-b - std::sqrt(disc)) / a;
            if (t >= 0.0f) {
                const float y = origin.y + dir.y * t;
                if (y >= y0 && y <= y1) best = t;
            }
        }
    }

    const Vec3 top{base.x, base.y + y1, base.z};
    const Vec3 bottom{base.x, base.y + y0, base.z};
    for (const Vec3& center : {top, bottom}) {
        const float t = raySphere(origin, dir, center, radius);
        if (t >= 0.0f && (best < 0.0f || t < best)) best = t;
    }
    return best;
}

}  // namespace

const ZombieDef& zombieDef(ZombieKind kind) {
    static const ZombieDef kWalker{100.0f, 1.45f, 0.34f, 1.78f, 14.0f, 0.9f, 1.15f, 1.68f, 0.21f, 4.0f};
    static const ZombieDef kRunner{60.0f, 2.65f, 0.31f, 1.68f, 9.0f, 0.65f, 1.08f, 1.58f, 0.20f, 3.2f};
    return kind == ZombieKind::Runner ? kRunner : kWalker;
}

void ZombiePool::clear() {
    for (Zombie& zombie : zombies) zombie = Zombie{};
    nextSerial = 1;
}

int ZombiePool::spawn(ZombieKind kind, Vec2 position, float yaw) {
    for (int i = 0; i < kZombiePoolSize; ++i) {
        Zombie& zombie = zombies[static_cast<std::size_t>(i)];
        if (zombie.active || zombie.dying) continue;
        const ZombieDef& def = zombieDef(kind);
        zombie = Zombie{};
        zombie.active = true;
        zombie.kind = kind;
        zombie.position = position;
        zombie.yaw = yaw;
        zombie.health = def.maxHealth;
        zombie.attackCooldown = 0.35f;
        zombie.growlTimer = 1.0f + 0.37f * static_cast<float>(nextSerial % 5);
        zombie.serial = nextSerial++;
        return i;
    }
    return -1;
}

int ZombiePool::aliveCount() const {
    int count = 0;
    for (const Zombie& zombie : zombies) {
        if (zombie.active) ++count;
    }
    return count;
}

ZombieHit ZombiePool::raycast(Vec3 origin, Vec3 direction, float maxDistance) const {
    ZombieHit best;
    best.distance = maxDistance;
    for (int i = 0; i < kZombiePoolSize; ++i) {
        const Zombie& zombie = zombies[static_cast<std::size_t>(i)];
        if (!zombie.active) continue;
        if (zombie.spawnTime < kZombieSpawnTime * 0.6f) continue;
        const ZombieDef& def = zombieDef(zombie.kind);
        const Vec3 base{zombie.position.x, 0.0f, zombie.position.z};
        const float headDist = raySphere(origin, direction, {base.x, def.headY, base.z}, def.headRadius);
        const float bodyDist = rayCapsuleY(origin, direction, base, 0.42f, 1.27f, def.radius);
        const float legsDist = rayCapsuleY(origin, direction, base, 0.18f, 0.72f, def.radius * 0.82f);

        bool headshot = false;
        float hitDist = -1.0f;
        if (bodyDist >= 0.0f) hitDist = bodyDist;
        if (legsDist >= 0.0f && (hitDist < 0.0f || legsDist < hitDist)) hitDist = legsDist;
        if (headDist >= 0.0f && (hitDist < 0.0f || headDist <= hitDist + 0.12f)) {
            hitDist = headDist;
            headshot = true;
        }
        if (hitDist < 0.0f || hitDist >= best.distance) continue;
        best.hit = true;
        best.index = i;
        best.headshot = headshot;
        best.distance = hitDist;
        best.point = origin + direction * hitDist;
    }
    return best;
}

}  // namespace cp14
