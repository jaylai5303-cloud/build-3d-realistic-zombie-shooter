#include "game/weapons.h"

#include <algorithm>

namespace cp14 {

const WeaponDef& weaponDef(WeaponId id) {
    static const WeaponDef kPistol{
        WeaponId::Pistol, "M9 Sidearm", "PISTOL", 15, 16, 64, 96, 20, 1, 30.0f,
        0.28f, 1.25f, 0.65f, 0.55f, 2.6f, 3.4f, 14.0f, 32.0f, 0.45f, 60.0f, 0.018f, 0.007f, 0.0f,
    };
    static const WeaponDef kShotgun{
        WeaponId::Shotgun, "Pump Shotgun", "SHOTGUN", 6, 7, 21, 30, 6, 8, 11.0f,
        0.88f, 0.46f, 4.2f, 1.05f, 4.5f, 5.5f, 8.0f, 18.0f, 0.35f, 26.0f, 0.055f, 0.014f, 0.0f,
    };
    return id == WeaponId::Shotgun ? kShotgun : kPistol;
}

Loadout::Loadout() {
    reset();
}

void Loadout::reset() {
    activeIndex = 0;
    swapTimer = 0.0f;
    for (int i = 0; i < 2; ++i) {
        const WeaponDef& def = weaponDef(static_cast<WeaponId>(i));
        WeaponState& state = slots[i];
        state.id = def.id;
        state.loaded = def.maxLoaded;
        state.reserve = def.reserveStart;
        state.fireCooldown = 0.0f;
        state.reloadRemaining = 0.0f;
        state.reloadTotal = 0.0f;
        state.bloom = 0.0f;
        state.reloading = false;
        state.shellByShell = false;
    }
}

WeaponState& Loadout::current() { return slots[activeIndex]; }
const WeaponState& Loadout::current() const { return slots[activeIndex]; }

WeaponState& Loadout::slot(WeaponId id) { return slots[static_cast<int>(id)]; }
const WeaponState& Loadout::slot(WeaponId id) const { return slots[static_cast<int>(id)]; }

const WeaponDef& Loadout::currentDef() const { return weaponDef(static_cast<WeaponId>(activeIndex)); }

WeaponId Loadout::activeId() const { return static_cast<WeaponId>(activeIndex); }

WeaponTick Loadout::update(float dt) {
    WeaponTick tick;
    swapTimer = std::max(0.0f, swapTimer - dt);
    for (WeaponState& state : slots) {
        state.fireCooldown = std::max(0.0f, state.fireCooldown - dt);
        const WeaponDef& def = weaponDef(state.id);
        state.bloom = std::max(0.0f, state.bloom - def.bloomDecay * dt);

        if (!state.reloading) continue;
        state.reloadRemaining -= dt;
        int guard = 0;
        while (state.reloading && state.reloadRemaining <= 0.0f && guard++ < 32) {
            if (state.shellByShell) {
                if (state.loaded < def.maxLoaded && state.reserve > 0) {
                    ++state.loaded;
                    --state.reserve;
                    tick.shellLoaded = true;
                }
                if (state.loaded >= def.maxLoaded || state.reserve <= 0) {
                    state.reloading = false;
                    state.reloadRemaining = 0.0f;
                    tick.reloadFinished = true;
                } else {
                    state.reloadRemaining += def.reloadTime;
                }
            } else {
                const int need = def.maxLoaded - state.loaded;
                const int take = std::min(need, state.reserve);
                state.loaded += take;
                state.reserve -= take;
                state.reloading = false;
                state.reloadRemaining = 0.0f;
                tick.reloadFinished = true;
            }
        }
    }
    return tick;
}

bool Loadout::canFire() const {
    const WeaponState& state = current();
    return swapTimer <= 0.0f && state.fireCooldown <= 0.0f && state.loaded > 0 && !state.reloading;
}

bool Loadout::tryFire() {
    if (!canFire()) return false;
    const WeaponDef& def = weaponDef(static_cast<WeaponId>(activeIndex));
    WeaponState& state = current();
    --state.loaded;
    state.fireCooldown = def.fireInterval;
    state.bloom = std::min(def.bloomMax, state.bloom + def.bloomPerShot);
    return true;
}

bool Loadout::startReload() {
    WeaponState& state = current();
    const WeaponDef& def = weaponDef(static_cast<WeaponId>(activeIndex));
    if (swapTimer > 0.0f || state.reloading) return false;
    if (state.loaded >= def.maxLoaded || state.reserve <= 0) return false;
    state.reloading = true;
    state.shellByShell = def.id == WeaponId::Shotgun;
    state.reloadTotal = state.shellByShell ? def.reloadTime : def.reloadTime;
    state.reloadRemaining = state.reloadTotal;
    return true;
}

void Loadout::cancelReload() {
    WeaponState& state = current();
    state.reloading = false;
    state.reloadRemaining = 0.0f;
}

bool Loadout::swap() {
    if (swapTimer > 0.0f) return false;
    cancelReload();
    activeIndex = 1 - activeIndex;
    swapTimer = swapTime;
    return true;
}

int Loadout::addAmmo(int pistolAmount, int shotgunAmount) {
    int added = 0;
    const int pistolBefore = slots[0].reserve;
    slots[0].reserve = std::min(weaponDef(WeaponId::Pistol).reserveMax, slots[0].reserve + pistolAmount);
    added += slots[0].reserve - pistolBefore;
    const int shotgunBefore = slots[1].reserve;
    slots[1].reserve = std::min(weaponDef(WeaponId::Shotgun).reserveMax, slots[1].reserve + shotgunAmount);
    added += slots[1].reserve - shotgunBefore;
    return added;
}

}  // namespace cp14
