#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "game/game.h"
#include "platform/physics.h"
#include "world/checkpoint14.h"

#include <cmath>
#include <vector>

using namespace cp14;
using Catch::Approx;

namespace {

void settle(Game& game, float seconds) {
    const int steps = static_cast<int>(std::ceil(seconds / kFixedDt));
    for (int i = 0; i < steps; ++i) game.step({});
}

void drainRemainingSpawns(Game& game) {
    while (game.waves().remainingToSpawn() > 0) {
        if (game.waves().takeSpawn(0)) continue;
        game.waves().update(2.0f, 0);
    }
}

}  // namespace

TEST_CASE("pistol fire rate and ammo bounds", "[weapons]") {
    Game game(7);
    game.startRun();
    game.waves().reset();
    game.step({});
    Loadout& loadout = game.loadout();
    CHECK(loadout.current().loaded == 16);
    CHECK(loadout.current().reserve == 64);

    StepInput fire;
    fire.fire = true;
    game.step(fire);
    CHECK(loadout.current().loaded == 15);
    game.step(fire);
    CHECK(loadout.current().loaded == 15);

    settle(game, 0.30f);
    game.step(fire);
    CHECK(loadout.current().loaded == 14);

    while (loadout.canFire() || loadout.current().loaded > 0) {
        if (loadout.tryFire()) continue;
        loadout.update(kFixedDt);
    }
    CHECK(loadout.current().loaded == 0);
    CHECK(loadout.current().reserve == 64);
    CHECK_FALSE(loadout.tryFire());
    CHECK(loadout.current().loaded >= 0);

    REQUIRE(loadout.startReload());
    loadout.update(1.30f);
    CHECK(loadout.current().loaded == 16);
    CHECK(loadout.current().reserve == 48);
    CHECK_FALSE(loadout.current().reloading);

    const int added = loadout.addAmmo(1000, 1000);
    CHECK(added > 0);
    CHECK(loadout.slot(WeaponId::Pistol).reserve == weaponDef(WeaponId::Pistol).reserveMax);
    CHECK(loadout.slot(WeaponId::Shotgun).reserve == weaponDef(WeaponId::Shotgun).reserveMax);
    CHECK(loadout.addAmmo(10, 10) == 0);
}

TEST_CASE("reload timing and shotgun shells", "[weapons]") {
    Game game(11);
    game.startRun();
    game.waves().reset();
    game.clearEvents();

    Loadout& loadout = game.loadout();
    loadout.slot(WeaponId::Pistol).loaded = 3;
    REQUIRE(loadout.startReload());
    settle(game, 1.20f);
    CHECK(loadout.current().reloading);
    CHECK(loadout.current().loaded == 3);
    bool reloadFinished = false;
    for (const GameEvent& event : game.events()) {
        if (event.type == EventType::ReloadEnd) reloadFinished = true;
    }
    CHECK_FALSE(reloadFinished);

    settle(game, 0.10f);
    CHECK_FALSE(loadout.current().reloading);
    CHECK(loadout.current().loaded == 16);

    REQUIRE(loadout.swap());
    settle(game, 0.40f);
    CHECK(loadout.activeId() == WeaponId::Shotgun);
    CHECK(loadout.current().loaded == 7);
    REQUIRE(loadout.tryFire());
    settle(game, 0.95f);
    REQUIRE(loadout.tryFire());
    CHECK(loadout.current().loaded == 5);

    REQUIRE(loadout.startReload());
    loadout.update(0.40f);
    CHECK(loadout.current().loaded == 5);
    CHECK(loadout.current().reloading);
    loadout.update(0.10f);
    CHECK(loadout.current().loaded == 6);
    CHECK(loadout.current().reloading);
    loadout.update(0.45f);
    CHECK(loadout.current().loaded == 7);
    CHECK_FALSE(loadout.current().reloading);
}

TEST_CASE("hit zones and headshot multiplier", "[combat]") {
    Game game(23);
    game.startRun();
    game.waves().reset();
    game.step({});

    Player& player = game.player();
    player.yaw = 0.0f;
    player.pitch = 0.0f;

    const int bodyIndex = game.zombies().spawn(ZombieKind::Walker, {0.0f, 11.5f}, 0.0f);
    REQUIRE(bodyIndex >= 0);
    player.pitch = std::atan2(1.0f - player.eyePosition().y, 5.0f);
    StepInput fire;
    fire.fire = true;
    game.step(fire);
    CHECK(game.zombies().at(bodyIndex).health == Approx(70.0f).margin(0.01f));

    game.waves().reset();
    game.zombies().clear();
    const int headIndex = game.zombies().spawn(ZombieKind::Walker, {0.0f, 11.5f}, 0.0f);
    REQUIRE(headIndex >= 0);
    player.pitch = 0.0f;
    settle(game, 0.35f);
    game.step(fire);
    CHECK(game.zombies().at(headIndex).health == Approx(25.0f).margin(0.01f));
    CHECK(game.stats().headshots == 1);

    settle(game, 0.35f);
    game.waves().reset();
    player.pitch = 0.0f;
    game.step(fire);
    CHECK_FALSE(game.zombies().at(headIndex).active);
    CHECK(game.stats().kills == 1);
}

TEST_CASE("deterministic replay for identical inputs", "[replay]") {
    Game first(12345);
    Game second(12345);
    first.startRun();
    second.startRun();

    for (int i = 0; i < 1500; ++i) {
        StepInput input;
        input.moveForward = (i % 500 < 220) ? 1.0f : ((i % 500 < 330) ? -0.6f : 0.0f);
        input.moveRight = (i % 400 < 90) ? 0.8f : ((i % 400 < 180) ? -0.8f : 0.0f);
        input.yawDelta = (i % 600 < 120) ? 0.004f : ((i % 600 < 240) ? -0.003f : 0.0f);
        input.pitchDelta = (i % 700 < 60) ? 0.0015f : 0.0f;
        input.fire = (i % 37 == 0) || (i % 37 == 1);
        input.reload = (i % 700 == 250);
        input.swap = (i % 900 == 500);
        input.crouch = (i % 600 < 100);
        input.sprint = (i % 600 > 300 && i % 600 < 380);
        first.step(input);
        second.step(input);
    }

    CHECK(first.state() == second.state());
    CHECK(first.player().position.x == Approx(second.player().position.x).margin(1e-5f));
    CHECK(first.player().position.z == Approx(second.player().position.z).margin(1e-5f));
    CHECK(first.player().health == Approx(second.player().health).margin(1e-5f));
    CHECK(first.rngState() == second.rngState());
    CHECK(first.stats().kills == second.stats().kills);
    CHECK(first.stats().shotsFired == second.stats().shotsFired);
    CHECK(first.zombies().aliveCount() == second.zombies().aliveCount());
    for (int i = 0; i < kZombiePoolSize; ++i) {
        CHECK(first.zombies().at(i).active == second.zombies().at(i).active);
        CHECK(first.zombies().at(i).position.x == Approx(second.zombies().at(i).position.x).margin(1e-5f));
        CHECK(first.zombies().at(i).position.z == Approx(second.zombies().at(i).position.z).margin(1e-5f));
        CHECK(first.zombies().at(i).health == Approx(second.zombies().at(i).health).margin(1e-5f));
    }
    CHECK(first.waves().waveIndex() == second.waves().waveIndex());
    CHECK(first.waves().remainingToSpawn() == second.waves().remainingToSpawn());
}

TEST_CASE("wave director sequences six waves into extraction", "[waves]") {
    WaveDirector waves;
    waves.begin();
    WaveTick tick = waves.update(kFixedDt, 0);
    CHECK(tick.waveStarted);
    CHECK(waves.waveNumber() == 1);
    waves.update(2.0f, 0);
    CHECK_FALSE(waves.takeSpawn(kMaxLiveZombies));

    int expectedSpawned = 0;
    for (int wave = 0; wave < kWaveCount; ++wave) {
        expectedSpawned += waveDef(wave).walkers + waveDef(wave).runners;
    }
    int totalSpawned = 0;
    for (int wave = 0; wave < kWaveCount; ++wave) {
        while (waves.remainingToSpawn() > 0) {
            if (waves.takeSpawn(0)) {
                ++totalSpawned;
                continue;
            }
            waves.update(2.0f, 0);
        }
        CHECK_FALSE(waves.canSpawn(0));
        CHECK_FALSE(waves.extractionOpen());
        tick = waves.update(kFixedDt, 3);
        CHECK_FALSE(tick.waveCleared);
        tick = waves.update(kFixedDt, 0);
        CHECK(tick.waveCleared);
        if (wave < kWaveCount - 1) {
            CHECK(waves.phase() == WavePhase::Intermission);
            CHECK(waves.intermissionLeft() > 0.0f);
            tick = waves.update(10.0f, 0);
            CHECK(tick.waveStarted);
            CHECK(waves.waveNumber() == wave + 2);
        } else {
            CHECK(tick.allWavesCleared);
            CHECK(waves.extractionOpen());
        }
    }
    CHECK(totalSpawned == expectedSpawned);
}

TEST_CASE("game wave clear, extraction win and restart", "[game]") {
    Game game(31);
    game.startRun();
    game.step({});
    for (int wave = 0; wave < kWaveCount; ++wave) {
        drainRemainingSpawns(game);
        game.step({});
        if (wave < kWaveCount - 1) {
            CHECK_FALSE(game.waves().extractionOpen());
            CHECK(game.state() == GameState::Playing);
            game.waves().update(10.0f, 0);
        }
    }
    CHECK(game.waves().extractionOpen());
    CHECK(game.stats().wavesCleared == kWaveCount);
    CHECK(game.state() == GameState::Playing);

    game.player().position = {0.0f, -22.4f};
    game.step({});
    CHECK(game.state() == GameState::Won);

    game.restart();
    CHECK(game.state() == GameState::Playing);
    CHECK(game.player().health == 100.0f);
    CHECK(game.stats().kills == 0);
    CHECK(game.stats().shotsFired == 0);
    CHECK(game.stats().wavesCleared == 0);
    CHECK(game.loadout().current().loaded == 16);
    CHECK(game.zombies().aliveCount() == 0);
    CHECK(game.waves().waveNumber() == 1);
    CHECK_FALSE(game.waves().extractionOpen());
    CHECK(game.rngState() == 31ull);
    for (const Pickup& pickup : game.pickups()) CHECK(pickup.active);
}

TEST_CASE("loss when health reaches zero and restart resets everything", "[game]") {
    Game game(41);
    game.startRun();
    game.step({});
    game.waves().reset();
    game.zombies().spawn(ZombieKind::Walker, game.player().position + Vec2{0.7f, 0.0f}, 0.0f);
    game.player().health = 5.0f;

    for (int i = 0; i < 80 && game.state() == GameState::Playing; ++i) game.step({});
    CHECK(game.state() == GameState::Lost);
    CHECK(game.player().health == 0.0f);

    game.restart();
    CHECK(game.state() == GameState::Playing);
    CHECK(game.player().health == 100.0f);
    CHECK(game.stats().kills == 0);
    CHECK(game.loadout().current().loaded == 16);
    CHECK(game.zombies().aliveCount() == 0);
    CHECK(game.waves().waveNumber() == 1);
    CHECK(game.rngState() == 41ull);
}

TEST_CASE("pickups restore health and ammo and respawn", "[pickups]") {
    Game game(53);
    game.startRun();
    game.step({});
    game.waves().reset();
    const auto& pickups = game.pickups();
    REQUIRE(pickups.size() >= 4);

    game.player().health = 40.0f;
    game.player().position = pickups[0].position;
    game.step({});
    CHECK(game.player().health == Approx(75.0f).margin(0.01f));
    CHECK_FALSE(game.pickups()[0].active);

    game.player().position = pickups[1].position;
    game.loadout().slot(WeaponId::Pistol).reserve = 0;
    game.loadout().slot(WeaponId::Shotgun).reserve = 0;
    game.step({});
    CHECK(game.loadout().slot(WeaponId::Pistol).reserve == 24);
    CHECK(game.loadout().slot(WeaponId::Shotgun).reserve == 8);
    CHECK_FALSE(game.pickups()[1].active);
}

TEST_CASE("crouch lowers the eye and slows movement", "[player]") {
    Game game(61);
    game.startRun();
    game.waves().reset();
    StepInput crouch;
    crouch.crouch = true;
    for (int i = 0; i < 60; ++i) game.step(crouch);
    CHECK(game.player().eyeHeight < 1.25f);
    CHECK(game.player().crouching);
    for (int i = 0; i < 80; ++i) game.step({});
    CHECK(game.player().eyeHeight == Approx(1.65f).margin(0.06f));
}

TEST_CASE("layout spawns are reachable and outside geometry", "[world]") {
    const world::LevelLayout layout = world::makeCheckpoint14();
    world::FlowField field;
    field.build(layout, layout.playerStart);
    REQUIRE(field.reachable(layout.playerStart));

    for (Vec2 spawn : layout.spawnPoints) {
        INFO("spawn " << spawn.x << ", " << spawn.z);
        CHECK_FALSE(layout.pointBlocked(spawn, 0.35f));
        CHECK(field.reachable(spawn));
        CHECK(std::isfinite(field.distanceAt(spawn)));
    }
    for (const world::PickupSpot& pickup : layout.pickupSpots) {
        INFO("pickup " << pickup.position.x << ", " << pickup.position.z);
        CHECK_FALSE(layout.pointBlocked(pickup.position, 0.25f));
        CHECK(field.reachable(pickup.position));
    }
    CHECK(field.reachable({0.0f, -22.3f}));
    CHECK(field.reachable({0.0f, 16.5f}));
}

TEST_CASE("jolt physics blocks walls and stops shots", "[physics]") {
    const world::LevelLayout layout = world::makeCheckpoint14();
    platform::PhysicsWorld physics(layout);

    const RayHit barrier = physics.raycast({0.0f, 0.8f, 16.5f}, {0.0f, 0.0f, -1.0f}, 20.0f);
    REQUIRE(barrier.hit);
    CHECK(barrier.distance == Approx(7.55f).margin(0.12f));
    CHECK(barrier.point.z > 8.8f);
    CHECK(barrier.point.z < 9.2f);

    const RayHit container = physics.raycast({-4.0f, 1.4f, 9.0f}, {0.0f, 0.0f, -1.0f}, 20.0f);
    REQUIRE(container.hit);
    CHECK(container.distance == Approx(3.25f).margin(0.15f));

    const RayHit open = physics.raycast({13.0f, 1.5f, 20.0f}, {0.0f, 0.0f, -1.0f}, 3.0f);
    CHECK_FALSE(open.hit);

    Vec2 pos{0.0f, 16.5f};
    for (int i = 0; i < 360; ++i) pos = physics.moveCharacter(pos, {0.0f, -4.0f}, kFixedDt, false);
    CHECK(pos.z > 9.15f);
    CHECK(pos.z < 9.5f);

    Vec2 right{0.0f, 18.0f};
    for (int i = 0; i < 300; ++i) right = physics.moveCharacter(right, {4.0f, 0.0f}, kFixedDt, false);
    CHECK(right.x == Approx(10.0f).margin(0.05f));
    for (int i = 0; i < 900; ++i) right = physics.moveCharacter(right, {4.0f, 0.0f}, kFixedDt, false);
    CHECK(right.x < 17.9f);
    CHECK(right.x > 17.1f);
}

TEST_CASE("jolt physics steps onto the loading dock and crouch moves", "[physics]") {
    const world::LevelLayout layout = world::makeCheckpoint14();
    platform::PhysicsWorld physics(layout);
    Vec2 pos{0.0f, -17.8f};
    for (int i = 0; i < 120; ++i) pos = physics.moveCharacter(pos, {0.0f, -4.0f}, kFixedDt, false);
    CHECK(pos.z < -19.0f);
    CHECK(physics.groundHeight(pos, false) == Approx(0.25f).margin(0.02f));

    const Vec2 crouchStart{-12.0f, 18.0f};
    const Vec2 crouchEnd = physics.moveCharacter(crouchStart, {2.0f, 0.0f}, 0.5f, true);
    CHECK(crouchEnd.x > crouchStart.x);
    CHECK(physics.groundHeight(crouchEnd, true) == Approx(0.0f).margin(0.02f));
}

TEST_CASE("player jumps and lands", "[player]") {
    Game game(5);
    game.startRun();
    game.waves().reset();
    game.step({});

    StepInput jump;
    jump.jump = true;
    game.step(jump);
    CHECK(game.player().airborne);
    CHECK(game.player().jumpHeight > 0.0f);

    settle(game, 0.14f);
    CHECK(game.player().jumpHeight > 0.3f);
    CHECK(game.player().eyePosition().y > 1.6f);

    settle(game, 0.9f);
    CHECK_FALSE(game.player().airborne);
    CHECK(game.player().jumpHeight == Approx(0.0f).margin(1e-4f));
}

TEST_CASE("auto reload starts when the pistol magazine empties", "[weapons]") {
    Game game(9);
    game.startRun();
    game.waves().reset();
    game.step({});
    Loadout& loadout = game.loadout();
    loadout.slot(WeaponId::Pistol).loaded = 1;
    loadout.slot(WeaponId::Pistol).reserve = 10;

    StepInput fire;
    fire.fire = true;
    game.step(fire);
    CHECK(loadout.current().loaded == 0);
    CHECK(loadout.current().reloading);

    settle(game, 1.35f);
    CHECK_FALSE(loadout.current().reloading);
    CHECK(loadout.current().loaded == 10);
    CHECK(loadout.current().reserve == 0);
}

TEST_CASE("zombies emerge before chasing and play a timed death animation", "[zombies][animation]") {
    Game game(23);
    game.startRun();
    settle(game, 0.75f);

    int index = -1;
    for (int i = 0; i < kZombiePoolSize; ++i) {
        if (game.zombies().at(i).active) {
            index = i;
            break;
        }
    }
    REQUIRE(index >= 0);
    const float initialSpawnTime = game.zombies().at(index).spawnTime;
    const Vec2 spawnPos = game.zombies().at(index).position;
    CHECK(initialSpawnTime < kZombieSpawnTime);

    settle(game, 0.3f);
    CHECK(game.zombies().at(index).spawnTime > initialSpawnTime + 0.2f);
    CHECK(game.zombies().at(index).spawnTime < kZombieSpawnTime);
    CHECK(game.zombies().at(index).position.x == Approx(spawnPos.x).margin(1e-4f));
    CHECK(game.zombies().at(index).position.z == Approx(spawnPos.z).margin(1e-4f));

    settle(game, 0.7f);
    CHECK(game.zombies().at(index).spawnTime == Approx(kZombieSpawnTime));
    const Vec2 emergedPos = game.zombies().at(index).position;
    settle(game, 0.25f);
    CHECK(length(game.zombies().at(index).position - emergedPos) > 0.05f);

    game.zombies().clear();
    const int target = game.zombies().spawn(ZombieKind::Walker, {0.0f, 11.5f}, 0.0f);
    REQUIRE(target >= 0);
    game.zombies().at(target).health = 1.0f;
    Player& player = game.player();
    player.yaw = 0.0f;
    player.pitch = std::atan2(1.0f - player.eyePosition().y, 5.0f);
    StepInput fire;
    fire.fire = true;
    game.step(fire);
    CHECK_FALSE(game.zombies().at(target).active);
    CHECK(game.zombies().at(target).dying);
    CHECK(game.zombies().at(target).deathTime < 0.05f);

    settle(game, 0.45f);
    CHECK(game.zombies().at(target).dying);
    CHECK(game.zombies().at(target).deathTime > 0.35f);
    CHECK(game.zombies().at(target).deathTime < kZombieDeathTime);

    settle(game, 0.6f);
    CHECK_FALSE(game.zombies().at(target).dying);
    CHECK(game.zombies().at(target).deathTime == Approx(0.0f).margin(1e-5f));
}
