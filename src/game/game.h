#pragma once

#include "game/collision.h"
#include "game/player.h"
#include "game/types.h"
#include "game/waves.h"
#include "game/weapons.h"
#include "game/zombies.h"
#include "world/checkpoint14.h"

#include <cstdint>
#include <vector>

namespace cp14 {

struct Pickup {
    Vec2 position{};
    PickupKind kind = PickupKind::Health;
    bool active = true;
    float respawn = 0.0f;
};

struct GameStats {
    int kills = 0;
    int headshots = 0;
    int shotsFired = 0;
    int wavesCleared = 0;
    int score = 0;
    float time = 0.0f;
};

class Game {
public:
    explicit Game(std::uint64_t seed = 0x14C0FFEE12345678ull);

    void configure(const world::LevelLayout& layout);
    void setCollisionWorld(CollisionWorld* collisionWorld) { collisionWorld_ = collisionWorld; }

    void reset();
    void startRun();
    void restart() { startRun(); }
    void toTitle() { reset(); }
    void togglePause();
    bool pauseIfPlaying();
    bool resumeIfPaused();

    void step(const StepInput& input);

    GameState state() const { return state_; }
    Player& player() { return player_; }
    const Player& player() const { return player_; }
    Loadout& loadout() { return loadout_; }
    const Loadout& loadout() const { return loadout_; }
    ZombiePool& zombies() { return zombies_; }
    const ZombiePool& zombies() const { return zombies_; }
    WaveDirector& waves() { return waves_; }
    const WaveDirector& waves() const { return waves_; }
    const world::LevelLayout& layout() const { return layout_; }
    const world::FlowField& flowField() const { return flowField_; }
    const std::vector<Pickup>& pickups() const { return pickups_; }
    const GameStats& stats() const { return stats_; }
    GameStats& stats() { return stats_; }
    const std::vector<GameEvent>& events() const { return events_; }
    std::vector<GameEvent> takeEvents();
    void clearEvents() { events_.clear(); }
    std::uint64_t rngState() const { return rngState_; }

private:
    void stepPlaying(const StepInput& input);
    void updateFlowField(float dt, bool force);
    void spawnZombie();
    void updateZombies(float dt);
    void updatePickups(float dt);
    void fireWeapon();
    void applyZombieDamage(int index, float damage, bool headshot, Vec3 point);
    void damagePlayer(float damage, Vec2 from);
    void emit(EventType type, Vec3 position = {}, float value = 0.0f);
    float nextFloat();
    std::uint64_t nextU64();
    Vec3 aimDirection(float yaw, float pitch) const;

    world::LevelLayout layout_;
    world::FlowField flowField_;
    FlatCollisionWorld fallbackCollision_;
    CollisionWorld* collisionWorld_ = nullptr;

    Player player_;
    Loadout loadout_;
    ZombiePool zombies_;
    WaveDirector waves_;
    std::vector<Pickup> pickups_;
    std::vector<GameEvent> events_;
    GameStats stats_;

    GameState state_ = GameState::Title;
    std::uint64_t initialSeed_ = 0x14C0FFEE12345678ull;
    std::uint64_t rngState_ = 0x14C0FFEE12345678ull;
    float flowTimer_ = 0.0f;
    float emptyClickCooldown_ = 0.0f;
    int lastFlowCellX_ = -999;
    int lastFlowCellZ_ = -999;
};

}  // namespace cp14
