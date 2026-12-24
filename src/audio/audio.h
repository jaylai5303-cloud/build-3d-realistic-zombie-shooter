#pragma once

#include "game/game.h"
#include "platform/settings.h"

namespace cp14::audio {

class Audio {
public:
    Audio();
    ~Audio();

    bool init();
    void shutdown();
    bool ready() const { return ready_; }
    void applySettings(const Settings& settings);
    void update(float dt, const Game& game);
    void handleEvent(const GameEvent& ev, Vec3 listenerEye, float yaw);

private:
    struct Impl;
    Impl* impl_ = nullptr;
    bool ready_ = false;
};

}  // namespace cp14::audio
