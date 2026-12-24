#include "render/vfx.h"

#include <cmath>

namespace cp14::render {

namespace {
Vec3 randomDir(std::uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    float a = static_cast<float>(state & 0xFFFF) / 65535.0f * 2.0f * kPi;
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    float z = static_cast<float>(state & 0xFFFF) / 65535.0f * 2.0f - 1.0f;
    float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
    return {std::cos(a) * r, z, std::sin(a) * r};
}
}  // namespace

float Vfx::next01() {
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return static_cast<float>(rng_ & 0xFFFFFF) / 16777215.0f;
}

void Vfx::reset() {
    for (Particle& p : particles) p.active = false;
    for (Tracer& t : tracers) t.active = false;
    for (Decal& d : decals) d.active = false;
    particleCursor_ = 0;
    tracerCursor_ = 0;
    decalCursor_ = 0;
    shake = 0.0f;
    muzzleFlash = 0.0f;
    muzzlePos = {};
    muzzleDir = {};
}

Particle& Vfx::allocParticle() {
    for (int i = 0; i < kMaxParticles; ++i) {
        Particle& p = particles[static_cast<std::size_t>((particleCursor_ + i) % kMaxParticles)];
        if (!p.active) {
            particleCursor_ = (particleCursor_ + i + 1) % kMaxParticles;
            p = Particle{};
            p.active = true;
            return p;
        }
    }
    Particle& p = particles[static_cast<std::size_t>(particleCursor_)];
    particleCursor_ = (particleCursor_ + 1) % kMaxParticles;
    p = Particle{};
    p.active = true;
    return p;
}

Tracer& Vfx::allocTracer() {
    for (int i = 0; i < kMaxTracers; ++i) {
        Tracer& t = tracers[static_cast<std::size_t>((tracerCursor_ + i) % kMaxTracers)];
        if (!t.active) {
            tracerCursor_ = (tracerCursor_ + i + 1) % kMaxTracers;
            t = Tracer{};
            t.active = true;
            return t;
        }
    }
    Tracer& t = tracers[static_cast<std::size_t>(tracerCursor_)];
    tracerCursor_ = (tracerCursor_ + 1) % kMaxTracers;
    t = Tracer{};
    t.active = true;
    return t;
}

Decal& Vfx::allocDecal() {
    for (int i = 0; i < kMaxDecals; ++i) {
        Decal& d = decals[static_cast<std::size_t>((decalCursor_ + i) % kMaxDecals)];
        if (!d.active) {
            decalCursor_ = (decalCursor_ + i + 1) % kMaxDecals;
            d = Decal{};
            d.active = true;
            return d;
        }
    }
    Decal& d = decals[static_cast<std::size_t>(decalCursor_)];
    decalCursor_ = (decalCursor_ + 1) % kMaxDecals;
    d = Decal{};
    d.active = true;
    return d;
}

void Vfx::burst(Vec3 pos, Vec3 dir, int count, int kind, float speed, float size,
                unsigned char r, unsigned char g, unsigned char b, float life, float spread) {
    for (int i = 0; i < count; ++i) {
        const Vec3 rnd = randomDir(rng_);
        Vec3 v = dir * (1.0f - spread) + rnd * spread;
        const float s = speed * (0.4f + next01() * 0.8f);
        Particle& p = allocParticle();
        p.position = pos + rnd * 0.04f;
        p.velocity = v * s + Vec3{0.0f, 0.6f, 0.0f};
        p.life = p.maxLife = life * (0.6f + next01() * 0.6f);
        p.size = size * (0.6f + next01() * 0.8f);
        p.kind = kind;
        p.gravity = kind == 0 || kind == 4 ? 2.0f : 9.0f;
        p.drag = kind == 0 ? 2.2f : 0.4f;
        p.r = r;
        p.g = g;
        p.b = b;
    }
}

void Vfx::handleEvent(const GameEvent& ev, Vec3 playerEye, float yaw, bool reducedMotion, int activeWeapon) {
    const float density = reducedMotion ? 0.5f : 1.0f;
    const Vec3 forward{std::sin(yaw), 0.0f, -std::cos(yaw)};
    const Vec3 right{std::cos(yaw), 0.0f, std::sin(yaw)};

    switch (ev.type) {
        case EventType::Shot: {
            const Vec3 dir = normalized(ev.direction);
            const Vec3 muzzle = playerEye + dir * (activeWeapon == 1 ? 0.95f : 0.62f) + right * 0.16f + Vec3{0.0f, -0.13f, 0.0f};
            muzzleFlash = 1.0f;
            muzzlePos = muzzle;
            muzzleDir = dir;
            const int pellets = static_cast<int>(ev.value);
            const int sparks = (activeWeapon == 1 ? 10 : 5) + (pellets > 1 ? 4 : 0);
            burst(muzzle, dir, static_cast<int>(sparks * density + 1), 4, 3.0f, 0.05f, 255, 190, 90, 0.07f, 0.22f);
            burst(muzzle, dir, static_cast<int>(6 * density + 1), 0, 5.0f, 0.025f, 255, 160, 70, 0.14f, 0.35f);
            Tracer& t = allocTracer();
            t.from = muzzle;
            t.to = muzzle + dir * 40.0f;
            t.life = 0.065f;
            t.maxLife = 0.065f;
            t.width = activeWeapon == 1 ? 0.022f : 0.014f;
            t.r = 255;
            t.g = 205;
            t.b = 120;
            Particle& casing = allocParticle();
            casing.position = muzzle - right * 0.18f + Vec3{0.0f, -0.05f, 0.0f};
            casing.velocity = right * (1.3f + next01() * 0.8f) + Vec3{0.0f, 2.0f + next01(), 0.0f} - dir * 0.4f;
            casing.life = casing.maxLife = 1.4f;
            casing.size = activeWeapon == 1 ? 0.03f : 0.018f;
            casing.kind = 3;
            casing.gravity = 12.0f;
            casing.bounce = true;
            casing.spin = 14.0f;
            casing.r = 214;
            casing.g = 168;
            casing.b = 82;
            addShake(activeWeapon == 1 ? 0.22f : 0.1f);
            break;
        }
        case EventType::Impact: {
            if (ev.flag) {
                burst(ev.position, ev.normal, static_cast<int>(7 * density + 2), 1, 2.4f, 0.045f, 120, 12, 10, 0.5f, 0.8f);
            } else {
                burst(ev.position, ev.normal, static_cast<int>(5 * density + 2), 2, 1.6f, 0.05f, 150, 148, 140, 0.45f, 0.9f);
                burst(ev.position, ev.normal, static_cast<int>(4 * density + 1), 0, 4.0f, 0.02f, 255, 170, 80, 0.18f, 0.7f);
                Decal& d = allocDecal();
                d.position = ev.position + ev.normal * 0.012f;
                d.normal = ev.normal;
                d.life = d.maxLife = 14.0f;
                d.size = 0.055f;
                d.kind = 0;
            }
            break;
        }
        case EventType::Hit:
        case EventType::Headshot: {
            burst(ev.position, ev.normal, static_cast<int>((ev.type == EventType::Headshot ? 10 : 6) * density + 1), 1,
                  2.6f, 0.04f, 110, 8, 8, 0.42f, 0.9f);
            break;
        }
        case EventType::ZombieSpawn: {
            burst(ev.position, {0.0f, 1.0f, 0.0f}, static_cast<int>(10 * density + 3), 2, 1.5f, 0.07f, 112, 102, 90,
                  0.75f, 1.35f);
            burst(ev.position, {0.0f, 1.0f, 0.0f}, static_cast<int>(5 * density + 1), 2, 2.4f, 0.045f, 92, 84, 74,
                  0.55f, 0.9f);
            break;
        }
        case EventType::Kill: {
            burst(ev.position + Vec3{0.0f, 0.3f, 0.0f}, {0.0f, 1.0f, 0.0f}, static_cast<int>(14 * density + 2), 1,
                  2.2f, 0.055f, 100, 8, 8, 0.6f, 1.0f);
            if (ev.flag) {
                burst(ev.position + Vec3{0.0f, 0.7f, 0.0f}, {0.0f, 1.0f, 0.0f}, static_cast<int>(10 * density), 1,
                      2.6f, 0.04f, 140, 10, 10, 0.5f, 1.0f);
            }
            break;
        }
        case EventType::Pickup: {
           burst(ev.position, {0.0f, 1.0f, 0.0f}, static_cast<int>(16 * density + 4), 5, 1.8f, 0.045f, 255, 190, 80, 0.55f, 1.0f);
            addShake(0.06f);
            break;
        }
        case EventType::PlayerDamaged: {
            addShake(0.35f + clampf(ev.value / 40.0f, 0.0f, 0.3f));
            break;
        }
        case EventType::ExtractionOpen: {
            burst({0.0f, 0.8f, -21.5f}, {0.0f, 1.0f, 0.0f}, static_cast<int>(22 * density), 6, 2.2f, 0.05f, 255, 90, 60, 1.0f, 1.0f);
            break;
        }
        case EventType::ZombieAttack: {
            burst(ev.position, forward * -1.0f, 2, 1, 1.0f, 0.03f, 110, 10, 10, 0.3f, 1.0f);
            break;
        }
        default:
            break;
    }
}

void Vfx::update(float dt) {
    for (Particle& p : particles) {
        if (!p.active) continue;
        p.life -= dt;
        if (p.life <= 0.0f) {
            p.active = false;
            continue;
        }
        p.velocity.y -= p.gravity * dt;
        if (p.drag > 0.0f) {
            const float damp = std::max(0.0f, 1.0f - p.drag * dt);
            p.velocity.x *= damp;
            p.velocity.y *= damp;
            p.velocity.z *= damp;
        }
        p.position.x += p.velocity.x * dt;
        p.position.y += p.velocity.y * dt;
        p.position.z += p.velocity.z * dt;
        p.angle += p.spin * dt;
        if (p.bounce && p.position.y < 0.025f) {
            p.position.y = 0.025f;
            p.velocity.y = -p.velocity.y * 0.35f;
            p.velocity.x *= 0.6f;
            p.velocity.z *= 0.6f;
            p.spin *= 0.6f;
            if (std::fabs(p.velocity.y) < 0.4f) {
                p.velocity.y = 0.0f;
                p.gravity = 0.0f;
            }
        }
        if (p.position.y < 0.02f && p.kind != 3) {
            p.position.y = 0.02f;
            p.velocity.y = 0.0f;
        }
    }
    for (Tracer& t : tracers) {
        if (!t.active) continue;
        t.life -= dt;
        if (t.life <= 0.0f) t.active = false;
    }
    for (Decal& d : decals) {
        if (!d.active) continue;
        d.life -= dt;
        if (d.life <= 0.0f) d.active = false;
    }
    muzzleFlash = std::max(0.0f, muzzleFlash - dt * 14.0f);
    shake = std::max(0.0f, shake - dt * 2.6f);
}

}  // namespace cp14::render
