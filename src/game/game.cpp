#include "game/game.h"

#include <algorithm>
#include <cmath>

namespace cp14 {

namespace {

constexpr float kHealthPickupAmount = 35.0f;
constexpr float kPickupRadius = 1.35f;
constexpr float kPickupRespawnTime = 28.0f;
constexpr int kPistolPickupAmount = 24;
constexpr int kShotgunPickupAmount = 8;

float falloffMultiplier(const WeaponDef& def, float distance) {
    if (distance <= def.falloffStart) return 1.0f;
    if (distance >= def.falloffEnd) return def.minFalloff;
    const float t = (distance - def.falloffStart) / (def.falloffEnd - def.falloffStart);
    return 1.0f - (1.0f - def.minFalloff) * t;
}

}  // namespace

Game::Game(std::uint64_t seed) : initialSeed_(seed == 0 ? 1ull : seed) {
    configure(world::makeCheckpoint14());
}

void Game::configure(const world::LevelLayout& layout) {
    layout_ = layout;
    reset();
}

void Game::reset() {
    state_ = GameState::Title;
    rngState_ = initialSeed_;
    player_.reset(layout_.playerStart, layout_.playerStartYaw);
    loadout_.reset();
    zombies_.clear();
    waves_.reset();
    stats_ = GameStats{};
    events_.clear();
    flowTimer_ = 0.0f;
    emptyClickCooldown_ = 0.0f;
    lastFlowCellX_ = -999;
    lastFlowCellZ_ = -999;

    pickups_.clear();
    pickups_.reserve(layout_.pickupSpots.size());
    for (const world::PickupSpot& spot : layout_.pickupSpots) {
        Pickup pickup;
        pickup.position = spot.position;
        pickup.kind = spot.kind;
        pickup.active = true;
        pickup.respawn = 0.0f;
        pickups_.push_back(pickup);
    }
    flowField_.build(layout_, player_.position);
    if (collisionWorld_ != nullptr) {
        player_.groundY = collisionWorld_->groundHeight(player_.position, false);
    } else {
        player_.groundY = layout_.floorHeight(player_.position);
    }
}

void Game::startRun() {
    reset();
    state_ = GameState::Playing;
    waves_.begin();
    updateFlowField(0.0f, true);
}

void Game::togglePause() {
    if (state_ == GameState::Playing) state_ = GameState::Paused;
    else if (state_ == GameState::Paused) state_ = GameState::Playing;
}

bool Game::pauseIfPlaying() {
    if (state_ != GameState::Playing) return false;
    state_ = GameState::Paused;
    return true;
}

bool Game::resumeIfPaused() {
    if (state_ != GameState::Paused) return false;
    state_ = GameState::Playing;
    return true;
}

std::vector<GameEvent> Game::takeEvents() {
    std::vector<GameEvent> out;
    out.swap(events_);
    return out;
}

void Game::step(const StepInput& input) {
    if (state_ != GameState::Playing) return;
    stepPlaying(input);
}

void Game::stepPlaying(const StepInput& input) {
    CollisionWorld& collision = collisionWorld_ ? *collisionWorld_ : fallbackCollision_;
    const float dt = kFixedDt;

    updatePlayer(player_, input, collision, dt);
    updateFlowField(dt, false);

    emptyClickCooldown_ = std::max(0.0f, emptyClickCooldown_ - dt);
    const WeaponTick tick = loadout_.update(dt);
    if (tick.reloadFinished) {
        GameEvent ev;
        ev.type = EventType::ReloadEnd;
        ev.weapon = static_cast<int>(loadout_.activeId());
        ev.position = player_.eyePosition();
        events_.push_back(ev);
    }

    if (input.swap) {
        if (loadout_.swap()) {
            GameEvent ev;
            ev.type = EventType::WeaponSwap;
            ev.weapon = static_cast<int>(loadout_.activeId());
            ev.position = player_.eyePosition();
            events_.push_back(ev);
        }
    }
    if (input.reload && !input.swap) {
        if (loadout_.startReload()) {
            GameEvent ev;
            ev.type = EventType::ReloadStart;
            ev.weapon = static_cast<int>(loadout_.activeId());
            ev.position = player_.eyePosition();
            events_.push_back(ev);
        }
    }
    if (input.fire) {
        WeaponState& current = loadout_.current();
        bool blockedByReload = false;
        if (current.reloading) {
            if (current.shellByShell && current.loaded > 0) {
                loadout_.cancelReload();
            } else {
                blockedByReload = true;
            }
        }
        if (!blockedByReload) {
            if (loadout_.canFire()) {
                fireWeapon();
            } else if (current.fireCooldown <= 0.0f && !loadout_.swapping() && current.loaded == 0 &&
                       emptyClickCooldown_ <= 0.0f) {
                emptyClickCooldown_ = 0.28f;
                GameEvent ev;
                ev.type = EventType::EmptyClick;
                ev.weapon = static_cast<int>(loadout_.activeId());
                ev.position = player_.eyePosition();
                events_.push_back(ev);
            }
        }
    }

    {
        const WeaponState& cur = loadout_.current();
        if (cur.loaded == 0 && !cur.reloading && !loadout_.swapping() && cur.reserve > 0) {
            if (loadout_.startReload()) {
                GameEvent ev;
                ev.type = EventType::ReloadStart;
                ev.weapon = static_cast<int>(loadout_.activeId());
                ev.position = player_.eyePosition();
                events_.push_back(ev);
            }
        }
    }

    const WaveTick waveTick = waves_.update(dt, zombies_.aliveCount());
    if (waveTick.waveStarted) {
        GameEvent ev;
        ev.type = EventType::WaveStart;
        ev.value = static_cast<float>(waves_.waveNumber());
        ev.position = player_.eyePosition();
        events_.push_back(ev);
    }
    if (waveTick.waveCleared) {
        ++stats_.wavesCleared;
        stats_.score += 250 * waves_.waveNumber();
        GameEvent ev;
        ev.type = EventType::WaveCleared;
        ev.value = static_cast<float>(waves_.waveNumber());
        ev.position = {player_.position.x, player_.groundY + 1.0f, player_.position.z};
        events_.push_back(ev);
    }
    if (waveTick.allWavesCleared) {
        GameEvent ev;
        ev.type = EventType::ExtractionOpen;
        ev.position = {0.0f, 1.0f, -22.0f};
        events_.push_back(ev);
    }

    if (waves_.canSpawn(zombies_.aliveCount())) spawnZombie();
    updateZombies(dt);
    if (state_ != GameState::Playing) return;
    updatePickups(dt);

    if (waves_.extractionOpen() && layout_.inExtractionZone(player_.position)) {
        state_ = GameState::Won;
        stats_.score += 1000;
        GameEvent ev;
        ev.type = EventType::Win;
        ev.position = player_.eyePosition();
        events_.push_back(ev);
        return;
    }

    stats_.time += dt;
}

void Game::updateFlowField(float dt, bool force) {
    flowTimer_ -= dt;
    const float cell = flowField_.cellSize > 0.0f ? flowField_.cellSize : 1.0f;
    const int cx = static_cast<int>(std::floor((player_.position.x - flowField_.origin.x) / cell));
    const int cz = static_cast<int>(std::floor((player_.position.z - flowField_.origin.z) / cell));
    if (!force && flowTimer_ > 0.0f && cx == lastFlowCellX_ && cz == lastFlowCellZ_) return;
    flowTimer_ = 0.25f;
    lastFlowCellX_ = cx;
    lastFlowCellZ_ = cz;
    flowField_.build(layout_, player_.position);
}

void Game::spawnZombie() {
    if (zombies_.aliveCount() >= kZombiePoolSize) return;
    if (!waves_.takeSpawn(zombies_.aliveCount())) return;

    struct Candidate { Vec2 pos; float dist; };
    std::vector<Candidate> candidates;
    for (Vec2 spawn : layout_.spawnPoints) {
        if (!flowField_.reachable(spawn)) continue;
        const float dist = length(spawn - player_.position);
        if (dist < 5.5f) continue;
        candidates.push_back({spawn, dist});
    }
    if (candidates.empty()) {
        for (Vec2 spawn : layout_.spawnPoints) {
            if (flowField_.reachable(spawn)) candidates.push_back({spawn, length(spawn - player_.position)});
        }
    }
    Vec2 spawn = layout_.playerStart;
    if (!candidates.empty()) {
        const int pick = static_cast<int>(nextFloat() * static_cast<float>(candidates.size())) %
                         static_cast<int>(candidates.size());
        spawn = candidates[static_cast<std::size_t>(pick)].pos;
    }
    const bool runner = waves_.runnerDue(nextFloat());
    const float yaw = std::atan2(player_.position.x - spawn.x, -(player_.position.z - spawn.z));
    const int index = zombies_.spawn(runner ? ZombieKind::Runner : ZombieKind::Walker, spawn, yaw);
    if (index < 0) return;
    Zombie& spawned = zombies_.at(index);
    spawned.spawnTime = 0.0f;
    spawned.deathTime = 0.0f;
    spawned.dying = false;
    spawned.velocity = {0.0f, 0.0f};
    spawned.attackCooldown = 0.35f;
    emit(EventType::ZombieSpawn, {spawn.x, 0.05f, spawn.z}, 0.0f);
}

void Game::updateZombies(float dt) {
    for (int i = 0; i < kZombiePoolSize && state_ == GameState::Playing; ++i) {
        Zombie& zombie = zombies_.at(i);
        if (!zombie.active) {
            if (zombie.dying) {
                zombie.deathTime += dt;
                zombie.hitFlash = std::max(0.0f, zombie.hitFlash - dt * 4.5f);
                if (zombie.deathTime >= kZombieDeathTime) {
                    zombie.dying = false;
                    zombie.deathTime = 0.0f;
                    zombie.velocity = {0.0f, 0.0f};
                }
            }
            continue;
        }
        const ZombieDef& def = zombieDef(zombie.kind);
        zombie.attackCooldown = std::max(0.0f, zombie.attackCooldown - dt);
        zombie.hitFlash = std::max(0.0f, zombie.hitFlash - dt * 4.5f);
        if (zombie.spawnTime < kZombieSpawnTime) {
            zombie.spawnTime = std::min(kZombieSpawnTime, zombie.spawnTime + dt);
            zombie.velocity = {0.0f, 0.0f};
            const Vec2 toward = player_.position - zombie.position;
            if (lengthSq(toward) > 1e-6f) zombie.yaw = std::atan2(toward.x, -toward.z);
            continue;
        }
        zombie.animPhase += dt * (2.0f + def.speed * 1.4f);
        zombie.growlTimer -= dt;
        if (zombie.growlTimer <= 0.0f) {
            zombie.growlTimer = def.growlInterval * (0.75f + nextFloat() * 0.6f);
            GameEvent ev;
            ev.type = EventType::ZombieGrowl;
            ev.zombie = i;
            ev.position = {zombie.position.x, 1.3f, zombie.position.z};
            events_.push_back(ev);
        }

        const Vec2 toPlayer = player_.position - zombie.position;
        const float distance = length(toPlayer);
        const Vec2 direct = distance > 1e-4f ? toPlayer / distance : Vec2{1.0f, 0.0f};
        Vec2 flowDir = flowField_.sampleDirection(zombie.position);
        if (lengthSq(flowDir) < 0.01f) flowDir = direct;

        Vec2 separation{0.0f, 0.0f};
        for (int j = 0; j < kZombiePoolSize; ++j) {
            if (j == i) continue;
            const Zombie& other = zombies_.at(j);
            if (!other.active) continue;
            const Vec2 diff = zombie.position - other.position;
            const float d = length(diff);
            if (d > 1e-4f && d < 0.9f) {
                separation += diff / d * ((0.9f - d) / 0.9f);
            }
        }
        Vec2 moveDir = normalized(flowDir + separation * 0.85f);
        if (lengthSq(moveDir) < 0.01f) moveDir = direct;

        if (distance > def.attackRange * 0.82f) {
            zombie.velocity = moveDir * def.speed;
            zombie.position = layout_.resolveCircle(zombie.position + zombie.velocity * dt, def.radius);
        } else {
            zombie.velocity = {0.0f, 0.0f};
        }
        zombie.yaw = std::atan2(toPlayer.x, -toPlayer.z);

        if (distance <= def.attackRange && zombie.attackCooldown <= 0.0f) {
            zombie.attackCooldown = def.attackInterval;
            damagePlayer(def.damage, zombie.position);
            GameEvent ev;
            ev.type = EventType::ZombieAttack;
            ev.zombie = i;
            ev.value = def.damage;
            ev.position = {zombie.position.x, 1.2f, zombie.position.z};
            events_.push_back(ev);
            if (state_ != GameState::Playing) break;
        }
    }
}

void Game::updatePickups(float dt) {
    for (Pickup& pickup : pickups_) {
        if (!pickup.active) {
            pickup.respawn -= dt;
            if (pickup.respawn <= 0.0f) pickup.active = true;
            continue;
        }
        if (length(pickup.position - player_.position) > kPickupRadius) continue;
        bool used = false;
        if (pickup.kind == PickupKind::Health) {
            if (player_.health < player_.maxHealth) {
                player_.health = std::min(player_.maxHealth, player_.health + kHealthPickupAmount);
                used = true;
            }
        } else {
            const int added = loadout_.addAmmo(kPistolPickupAmount, kShotgunPickupAmount);
            used = added > 0;
        }
        if (!used) continue;
        pickup.active = false;
        pickup.respawn = kPickupRespawnTime;
        GameEvent ev;
        ev.type = EventType::Pickup;
        ev.position = {pickup.position.x, 0.8f, pickup.position.z};
        ev.value = pickup.kind == PickupKind::Health ? 0.0f : 1.0f;
        events_.push_back(ev);
    }
}

Vec3 Game::aimDirection(float yaw, float pitch) const {
    const float cp = std::cos(pitch);
    return {std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp};
}

void Game::fireWeapon() {
    const WeaponId weaponId = loadout_.activeId();
    const WeaponDef& def = loadout_.currentDef();
    if (!loadout_.tryFire()) return;
    WeaponState& state = loadout_.current();
    ++stats_.shotsFired;

    const Vec3 eye = player_.eyePosition();
    const float aimFactor = player_.aiming ? 0.5f : 1.0f;
    const float spreadBase = (def.spreadDeg + state.bloom * 0.85f) * aimFactor * (kPi / 180.0f);

    GameEvent shot;
    shot.type = EventType::Shot;
    shot.weapon = static_cast<int>(weaponId);
    shot.position = eye;
    shot.value = static_cast<float>(def.pellets);
    shot.flag = player_.aiming;
    shot.direction = aimDirection(player_.yaw, player_.pitch);
    events_.push_back(shot);

    CollisionWorld& collision = collisionWorld_ ? *collisionWorld_ : fallbackCollision_;
    for (int pellet = 0; pellet < def.pellets; ++pellet) {
        const float yawOffset = (nextFloat() * 2.0f - 1.0f) * spreadBase;
        const float pitchOffset = (nextFloat() * 2.0f - 1.0f) * spreadBase;
        const Vec3 dir = aimDirection(player_.yaw + yawOffset, player_.pitch + pitchOffset);
        const RayHit wall = collision.raycast(eye, dir, def.range);
        const float maxDistance = wall.hit ? wall.distance : def.range;
        const ZombieHit zombieHit = zombies_.raycast(eye, dir, maxDistance);
        if (zombieHit.hit) {
            const float falloff = falloffMultiplier(def, zombieHit.distance);
            const float damage = def.damage * falloff * (zombieHit.headshot ? 2.5f : 1.0f);
            applyZombieDamage(zombieHit.index, damage, zombieHit.headshot, zombieHit.point);
            GameEvent impact;
            impact.type = EventType::Impact;
            impact.position = zombieHit.point;
            impact.normal = dir * -1.0f;
            impact.value = damage;
            impact.zombie = zombieHit.index;
            impact.flag = true;
            impact.direction = dir;
            events_.push_back(impact);
        } else if (wall.hit) {
            GameEvent impact;
            impact.type = EventType::Impact;
            impact.position = wall.point;
            impact.normal = wall.normal;
            impact.value = 0.0f;
            impact.flag = false;
            impact.direction = dir;
            events_.push_back(impact);
        }
    }

    const float recoilScale = player_.crouching ? 0.8f : 1.0f;
    player_.pitch = clampf(player_.pitch + def.recoilPitch * recoilScale, -1.32f, 1.32f);
    player_.yaw += (nextFloat() * 2.0f - 1.0f) * def.recoilYaw;
}

void Game::applyZombieDamage(int index, float damage, bool headshot, Vec3 point) {
    if (index < 0 || index >= kZombiePoolSize) return;
    Zombie& zombie = zombies_.at(index);
    if (!zombie.active) return;
    zombie.health -= damage;
    zombie.hitFlash = 1.0f;
    if (headshot) {
        ++stats_.headshots;
        GameEvent hs;
        hs.type = EventType::Headshot;
        hs.position = point;
        hs.zombie = index;
        events_.push_back(hs);
    }

    GameEvent hit;
    hit.type = EventType::Hit;
    hit.position = point;
    hit.value = damage;
    hit.zombie = index;
    hit.flag = headshot;
    hit.weapon = static_cast<int>(loadout_.activeId());
    events_.push_back(hit);

    if (zombie.health <= 0.0f) {
        zombie.active = false;
        zombie.dying = true;
        zombie.spawnTime = kZombieSpawnTime;
        zombie.deathTime = 0.0f;
        zombie.deathDir = (zombie.serial % 4 == 0) ? -1.0f : 1.0f;
        zombie.velocity = {0.0f, 0.0f};
        ++stats_.kills;
        stats_.score += headshot ? 150 : 100;
        GameEvent kill;
        kill.type = EventType::Kill;
        kill.position = {zombie.position.x, 1.0f, zombie.position.z};
        kill.zombie = index;
        kill.flag = headshot;
        events_.push_back(kill);
    }
}

void Game::damagePlayer(float damage, Vec2 from) {
    if (state_ != GameState::Playing) return;
    player_.health = std::max(0.0f, player_.health - damage);
    player_.damageFlash = 1.0f;
    GameEvent ev;
    ev.type = EventType::PlayerDamaged;
    ev.position = {from.x, 1.2f, from.z};
    ev.value = damage;
    events_.push_back(ev);
    if (player_.health <= 0.0f) {
        state_ = GameState::Lost;
        GameEvent lose;
        lose.type = EventType::Lose;
        lose.position = player_.eyePosition();
        events_.push_back(lose);
    }
}

void Game::emit(EventType type, Vec3 position, float value) {
    GameEvent ev;
    ev.type = type;
    ev.position = position;
    ev.value = value;
    events_.push_back(ev);
}

std::uint64_t Game::nextU64() {
    rngState_ ^= rngState_ >> 12;
    rngState_ ^= rngState_ << 25;
    rngState_ ^= rngState_ >> 27;
    return rngState_ * 2685821657736338717ull;
}

float Game::nextFloat() {
    return static_cast<float>(nextU64() >> 40) * (1.0f / 16777216.0f);
}

}  // namespace cp14
