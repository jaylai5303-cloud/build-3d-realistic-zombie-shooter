#pragma once

namespace cp14 {

struct Settings {
    float masterVolume = 0.8f;
    float sfxVolume = 0.9f;
    float ambienceVolume = 0.6f;
    float sensitivity = 1.0f;
    bool invertY = false;
    bool highQuality = true;
    bool reducedMotion = false;
};

}  // namespace cp14
