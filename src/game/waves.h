#pragma once

#include "game/types.h"

namespace cp14 {

struct WaveDef {
    int walkers = 6;
    int runners = 0;
    float spawnInterval = 1.5f;
    float intermission = 4.0f;
};

const WaveDef& waveDef(int waveIndex);

enum class WavePhase { Idle, Active, Intermission, IntermissionWaiting, Extraction };

struct WaveTick {
    bool waveStarted = false;
    bool waveCleared = false;
    bool allWavesCleared = false;
};

class WaveDirector {
public:
    void reset();
    void begin();

    WaveTick update(float dt, int aliveCount);
    bool canSpawn(int aliveCount) const;
    bool takeSpawn(int aliveCount);

    int waveIndex() const { return index; }
    int waveNumber() const { return index + 1; }
    int remainingToSpawn() const { return remaining; }
    int maxAlive() const { return kMaxLiveZombies; }
    WavePhase phase() const { return currentPhase; }
    bool extractionOpen() const { return currentPhase == WavePhase::Extraction; }
    float intermissionLeft() const { return intermissionRemaining; }
    bool runnerDue(float roll) const;

private:
    void startWave(int wave);

    int index = 0;
    int remaining = 0;
    float spawnTimer = 0.0f;
    float intermissionRemaining = 0.0f;
    WavePhase currentPhase = WavePhase::Idle;
    bool pendingStart = false;
};

}  // namespace cp14
