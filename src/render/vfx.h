#pragma once

#include "game/types.h"

#include <array>
#include <cstdint>

namespace cp14::render {

struct Particle {
    bool active = false;
    Vec3 position{};
    Vec3 velocity{};
    float life = 0.0f;
    float maxLife = 1.0f;
    float size = 0.05f;
    float gravity = 9.0f;
    float drag = 0.0f;
    float spin = 0.0f;
    float angle = 0.0f;
    int kind = 0;  // 0 spark, 1 blood, 2 dust, 3 casing, 4 muzzle, 5 pickup, 6 ember
    unsigned char r = 255, g = 255, b = 255;
    bool bounce = false;
};

struct Tracer {
    bool active = false;
    Vec3 from{};
    Vec3 to{};
    float life = 0.0f;
    float maxLife = 0.07f;
    float width = 0.015f;
    unsigned char r = 255, g = 200, b = 120;
};

struct Decal {
    bool active = false;
    Vec3 position{};
    Vec3 normal{0.0f, 1.0f, 0.0f};
    float life = 0.0f;
    float maxLife = 14.0f;
    float size = 0.06f;
    int kind = 0;  // 0 bullet hole, 1 blood splat
};

class Vfx {
public:
    static constexpr int kMaxParticles = 768;
    static constexpr int kMaxTracers = 64;
    static constexpr int kMaxDecals = 160;

    void reset();
    void update(float dt);
    void handleEvent(const GameEvent& ev, Vec3 playerEye, float yaw, bool reducedMotion, int activeWeapon);
    void addShake(float amount) { shake = shake > amount ? shake : amount; }

    std::array<Particle, kMaxParticles> particles{};
    std::array<Tracer, kMaxTracers> tracers{};
    std::array<Decal, kMaxDecals> decals{};

    float shake = 0.0f;
    float muzzleFlash = 0.0f;
    Vec3 muzzlePos{};
    Vec3 muzzleDir{};

private:
    Particle& allocParticle();
    Tracer& allocTracer();
    Decal& allocDecal();
    void burst(Vec3 pos, Vec3 dir, int count, int kind, float speed, float size,
               unsigned char r, unsigned char g, unsigned char b, float life, float spread);

    int particleCursor_ = 0;
    int tracerCursor_ = 0;
    int decalCursor_ = 0;
    std::uint32_t rng_ = 0x9E3779B9u;

    float next01();
};

}  // namespace cp14::render
