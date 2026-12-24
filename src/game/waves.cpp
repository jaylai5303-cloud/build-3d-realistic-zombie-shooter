#include "game/waves.h"

#include <algorithm>

namespace cp14 {

const WaveDef& waveDef(int waveIndex) {
    static const WaveDef kWaves[kWaveCount] = {
        {6, 0, 1.55f, 4.0f},
        {8, 1, 1.35f, 4.0f},
        {10, 3, 1.15f, 3.5f},
        {12, 4, 1.00f, 3.5f},
        {14, 6, 0.88f, 3.0f},
        {16, 8, 0.76f, 3.0f},
    };
    const int clamped = std::clamp(waveIndex, 0, kWaveCount - 1);
    return kWaves[clamped];
}

void WaveDirector::reset() {
    index = 0;
    remaining = 0;
    spawnTimer = 0.0f;
    intermissionRemaining = 0.0f;
    currentPhase = WavePhase::Idle;
    pendingStart = false;
}

void WaveDirector::begin() {
    reset();
    startWave(0);
    pendingStart = true;
}

void WaveDirector::startWave(int wave) {
    index = wave;
    const WaveDef& def = waveDef(index);
    remaining = def.walkers + def.runners;
    spawnTimer = 0.6f;
    currentPhase = WavePhase::Active;
    intermissionRemaining = 0.0f;
}

WaveTick WaveDirector::update(float dt, int aliveCount) {
    WaveTick tick;
    if (pendingStart) {
        pendingStart = false;
        tick.waveStarted = true;
        tick.waveCleared = false;
        return tick;
    }
    if (currentPhase == WavePhase::Active) {
        if (remaining > 0) spawnTimer = std::max(0.0f, spawnTimer - dt);
        if (aliveCount == 0 && remaining == 0) {
            tick.waveCleared = true;
            if (index >= kWaveCount - 1) {
                currentPhase = WavePhase::Extraction;
                tick.allWavesCleared = true;
            } else {
                currentPhase = WavePhase::Intermission;
                intermissionRemaining = waveDef(index).intermission;
            }
        }
    } else if (currentPhase == WavePhase::Intermission) {
        intermissionRemaining -= dt;
        if (intermissionRemaining <= 0.0f) {
            startWave(index + 1);
            tick.waveStarted = true;
        }
    }
    return tick;
}

bool WaveDirector::canSpawn(int aliveCount) const {
    return currentPhase == WavePhase::Active && remaining > 0 && aliveCount < kMaxLiveZombies && spawnTimer <= 0.0f;
}

bool WaveDirector::takeSpawn(int aliveCount) {
    if (!canSpawn(aliveCount)) return false;
    --remaining;
    spawnTimer = waveDef(index).spawnInterval;
    return true;
}

bool WaveDirector::runnerDue(float roll) const {
    const WaveDef& def = waveDef(index);
    const int total = def.walkers + def.runners;
    if (total <= 0 || def.runners <= 0) return false;
    return roll * static_cast<float>(total) < static_cast<float>(def.runners);
}

}  // namespace cp14
