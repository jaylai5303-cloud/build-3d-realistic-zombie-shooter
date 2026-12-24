#pragma once

#include "game/types.h"

namespace cp14 {

struct WeaponDef {
    WeaponId id = WeaponId::Pistol;
    const char* name = "Pistol";
    const char* shortName = "PISTOL";
    int magazine = 15;
    int maxLoaded = 16;
    int reserveStart = 64;
    int reserveMax = 96;
    int ammoPickup = 20;
    int pellets = 1;
    float damage = 30.0f;
    float fireInterval = 0.28f;
    float reloadTime = 1.25f;
    float spreadDeg = 0.65f;
    float bloomPerShot = 0.55f;
    float bloomMax = 2.6f;
    float bloomDecay = 3.4f;
    float falloffStart = 14.0f;
    float falloffEnd = 32.0f;
    float minFalloff = 0.45f;
    float range = 60.0f;
    float recoilPitch = 0.018f;
    float recoilYaw = 0.007f;
    float fallbackConeDeg = 0.0f;
};

const WeaponDef& weaponDef(WeaponId id);

struct WeaponState {
    WeaponId id = WeaponId::Pistol;
    int loaded = 0;
    int reserve = 0;
    float fireCooldown = 0.0f;
    float reloadRemaining = 0.0f;
    float reloadTotal = 0.0f;
    float bloom = 0.0f;
    bool reloading = false;
    bool shellByShell = false;
};

struct WeaponTick {
    bool reloadFinished = false;
    bool shellLoaded = false;
};

class Loadout {
public:
    Loadout();
    void reset();

    WeaponState& current();
    const WeaponState& current() const;
    WeaponState& slot(WeaponId id);
    const WeaponState& slot(WeaponId id) const;
    const WeaponDef& currentDef() const;
    WeaponId activeId() const;
    bool swapping() const { return swapTimer > 0.0f; }
    float swapProgress() const { return swapTimer > 0.0f ? 1.0f - swapTimer / swapTime : 1.0f; }

    WeaponTick update(float dt);
    bool canFire() const;
    bool tryFire();
    bool startReload();
    void cancelReload();
    bool swap();
    int addAmmo(int pistolAmount, int shotgunAmount);

    WeaponState slots[2];
    int activeIndex = 0;

private:
    float swapTimer = 0.0f;
    static constexpr float swapTime = 0.32f;
};

}  // namespace cp14
