#pragma once

#include <cmath>
#include <cstdint>

namespace cp14 {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kFixedDt = 1.0f / 120.0f;
constexpr float kPlayerRadius = 0.35f;
constexpr float kStandingEyeHeight = 1.65f;
constexpr float kCrouchEyeHeight = 1.08f;
constexpr int kZombiePoolSize = 16;
constexpr int kMaxLiveZombies = 12;
constexpr int kWaveCount = 6;

struct Vec2 {
    float x = 0.0f;
    float z = 0.0f;
};

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

inline Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.z + b.z}; }
inline Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.z - b.z}; }
inline Vec2 operator*(Vec2 a, float s) { return {a.x * s, a.z * s}; }
inline Vec2 operator/(Vec2 a, float s) { return {a.x / s, a.z / s}; }
inline Vec2& operator+=(Vec2& a, Vec2 b) { a.x += b.x; a.z += b.z; return a; }
inline Vec2& operator-=(Vec2& a, Vec2 b) { a.x -= b.x; a.z -= b.z; return a; }
inline float dot(Vec2 a, Vec2 b) { return a.x * b.x + a.z * b.z; }
inline float lengthSq(Vec2 v) { return dot(v, v); }
inline float length(Vec2 v) { return std::sqrt(lengthSq(v)); }
inline Vec2 normalized(Vec2 v) {
    const float len = length(v);
    return len > 1e-6f ? v / len : Vec2{0.0f, 0.0f};
}
inline Vec2 lerp(Vec2 a, Vec2 b, float t) { return a + (b - a) * t; }

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3 operator/(Vec3 a, float s) { return {a.x / s, a.y / s, a.z / s}; }
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float lengthSq(Vec3 v) { return dot(v, v); }
inline float length(Vec3 v) { return std::sqrt(lengthSq(v)); }
inline Vec3 normalized(Vec3 v) {
    const float len = length(v);
    return len > 1e-6f ? v / len : Vec3{0.0f, 0.0f, 0.0f};
}

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float moveToward(float current, float target, float maxDelta) {
    const float delta = target - current;
    if (std::fabs(delta) <= maxDelta) return target;
    return current + (delta > 0.0f ? maxDelta : -maxDelta);
}

enum class GameState { Title, Playing, Paused, Won, Lost };
enum class WeaponId { Pistol = 0, Shotgun = 1 };
enum class ZombieKind { Walker = 0, Runner = 1 };
enum class PickupKind { Health = 0, Ammo = 1 };

enum class EventType {
    Shot,
    Impact,
    Hit,
    Kill,
    Pickup,
    PlayerDamaged,
    ReloadStart,
    ReloadEnd,
    WeaponSwap,
    EmptyClick,
    WaveStart,
    WaveCleared,
    ExtractionOpen,
    ZombieAttack,
    ZombieGrowl,
    ZombieSpawn,
    Headshot,
    Win,
    Lose,
};

struct GameEvent {
    EventType type = EventType::Shot;
    Vec3 position{};
    Vec3 normal{};
    Vec3 direction{};
    float value = 0.0f;
    int weapon = -1;
    int zombie = -1;
    bool flag = false;
};

}  // namespace cp14
