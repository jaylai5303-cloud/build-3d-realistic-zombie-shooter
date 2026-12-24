#include "audio/audio.h"

#include "raylib.h"

#include <cmath>
#include <cstdint>
#include <string>

namespace cp14::audio {

namespace {

constexpr int kPistolPool = 4;
constexpr int kShotgunPool = 3;
constexpr int kZombiePool = 6;

Sound makeSynth(float seconds, float freqStart, float freqEnd, float decay, float noise, std::uint32_t seed) {
    const int sampleRate = 44100;
    const int count = static_cast<int>(sampleRate * seconds);
    auto* data = static_cast<short*>(MemAlloc(sizeof(short) * static_cast<std::size_t>(count)));
    std::uint32_t state = seed;
    float phase = 0.0f;
    for (int i = 0; i < count; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        const float f = freqStart + (freqEnd - freqStart) * (t / seconds);
        phase += 2.0f * kPi * f / static_cast<float>(sampleRate);
        const float env = std::exp(-t * decay) * (1.0f - std::exp(-t * 220.0f));
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        const float n = static_cast<float>(state & 0xFFFF) / 32767.5f - 1.0f;
        const float v = (std::sin(phase) + noise * n * 0.6f) * env * 0.85f;
        data[i] = static_cast<short>(clampf(v, -1.0f, 1.0f) * 30000.0f);
    }
    Wave wave{};
    wave.frameCount = static_cast<unsigned int>(count);
    wave.sampleRate = static_cast<unsigned int>(sampleRate);
    wave.sampleSize = 16;
    wave.channels = 1;
    wave.data = data;
    Sound sound = LoadSoundFromWave(wave);
    UnloadWave(wave);
    return sound;
}

}  // namespace

struct Audio::Impl {
    bool device = false;
    Settings settings{};
    Sound pistol[kPistolPool]{};
    Sound shotgun[kShotgunPool]{};
    Sound zombie[kZombiePool]{};
    Sound heartbeat{};
    Sound click{};
    Sound pickup{};
    Sound thump{};
    Sound horn{};
    Music rain{};
    bool hasRain = false;
    int pistolCursor = 0;
    int shotgunCursor = 0;
    int zombieCursor = 0;
    float heartbeatTimer = 0.0f;
    std::uint32_t rng = 0xA53C9E17u;

    float next01() {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        return static_cast<float>(rng & 0xFFFFFF) / 16777215.0f;
    }

    float sfxGain() const { return settings.masterVolume * settings.sfxVolume; }

    void playFlat(Sound& s, float volume, float pitch, float pan = 0.5f) {
        if (!device || s.frameCount == 0) return;
        SetSoundVolume(s, clampf(volume * sfxGain(), 0.0f, 1.0f));
        SetSoundPitch(s, pitch);
        SetSoundPan(s, clampf(pan, 0.0f, 1.0f));
        PlaySound(s);
    }

    void playSpatial(Sound& s, Vec3 position, Vec3 listenerEye, float yaw, float volume, float pitch) {
        if (!device || s.frameCount == 0) return;
        const Vec3 delta = position - listenerEye;
        const float dist = length(delta);
        const float att = std::pow(clampf(1.0f - dist / 30.0f, 0.0f, 1.0f), 1.5f);
        if (att <= 0.001f) return;
        const Vec3 right{std::cos(yaw), 0.0f, std::sin(yaw)};
        const float pan = dist > 0.01f ? clampf(dot(delta / dist, right), -1.0f, 1.0f) * 0.7f : 0.0f;
        playFlat(s, volume * att, pitch, 0.5f + pan * 0.5f);
    }
};

Audio::Audio() = default;
Audio::~Audio() { shutdown(); }

bool Audio::init() {
    impl_ = new Impl();
    InitAudioDevice();
    impl_->device = IsAudioDeviceReady();
    if (!impl_->device) {
        ready_ = false;
        return false;
    }
    for (int i = 0; i < kPistolPool; ++i) {
        if (FileExists("assets/audio/weapons/pistol_shot.wav")) {
            impl_->pistol[i] = LoadSound("assets/audio/weapons/pistol_shot.wav");
        }
    }
    for (int i = 0; i < kShotgunPool; ++i) {
        if (FileExists("assets/audio/weapons/magnum_shot.wav")) {
            impl_->shotgun[i] = LoadSound("assets/audio/weapons/magnum_shot.wav");
        }
    }
    const int zombieIndices[kZombiePool] = {1, 5, 9, 13, 17, 21};
    for (int i = 0; i < kZombiePool; ++i) {
        const std::string path = "assets/audio/zombie/zombie-" +
                                 std::string(zombieIndices[i] < 10 ? "0" : "") + std::to_string(zombieIndices[i]) + ".wav";
        if (FileExists(path.c_str())) impl_->zombie[i] = LoadSound(path.c_str());
    }
    impl_->heartbeat = makeSynth(0.22f, 62.0f, 38.0f, 16.0f, 0.05f, 0x1111u);
    impl_->click = makeSynth(0.045f, 1400.0f, 700.0f, 55.0f, 0.35f, 0x2222u);
    impl_->pickup = makeSynth(0.25f, 660.0f, 990.0f, 9.0f, 0.0f, 0x3333u);
    impl_->thump = makeSynth(0.3f, 95.0f, 42.0f, 11.0f, 0.45f, 0x4444u);
    impl_->horn = makeSynth(0.85f, 130.0f, 96.0f, 2.4f, 0.2f, 0x5555u);

    if (FileExists("assets/audio/ambience/rain_01.ogg")) {
        impl_->rain = LoadMusicStream("assets/audio/ambience/rain_01.ogg");
        impl_->rain.looping = true;
        impl_->hasRain = impl_->rain.frameCount > 0;
        if (impl_->hasRain) PlayMusicStream(impl_->rain);
    }
    ready_ = true;
    return true;
}

void Audio::shutdown() {
    if (impl_ == nullptr) return;
    if (impl_->device) {
        if (impl_->hasRain) {
            StopMusicStream(impl_->rain);
            UnloadMusicStream(impl_->rain);
        }
        auto unload = [](Sound& s) {
            if (s.frameCount > 0) UnloadSound(s);
        };
        for (int i = 0; i < kPistolPool; ++i) unload(impl_->pistol[i]);
        for (int i = 0; i < kShotgunPool; ++i) unload(impl_->shotgun[i]);
        for (int i = 0; i < kZombiePool; ++i) unload(impl_->zombie[i]);
        unload(impl_->heartbeat);
        unload(impl_->click);
        unload(impl_->pickup);
        unload(impl_->thump);
        unload(impl_->horn);
        CloseAudioDevice();
    }
    delete impl_;
    impl_ = nullptr;
    ready_ = false;
}

void Audio::applySettings(const Settings& settings) {
    if (impl_ == nullptr) return;
    impl_->settings = settings;
    if (!impl_->device) return;
    SetMasterVolume(clampf(settings.masterVolume, 0.0f, 1.0f));
    if (impl_->hasRain) {
        SetMusicVolume(impl_->rain, clampf(settings.masterVolume * settings.ambienceVolume * 0.75f, 0.0f, 1.0f));
    }
}

void Audio::update(float dt, const Game& game) {
    if (impl_ == nullptr || !impl_->device) return;
    if (impl_->hasRain) UpdateMusicStream(impl_->rain);
    const bool playing = game.state() == GameState::Playing;
    if (playing && game.player().health < 35.0f && game.player().health > 0.0f) {
        impl_->heartbeatTimer -= dt;
        if (impl_->heartbeatTimer <= 0.0f) {
            const float urgency = 1.0f - game.player().health / 35.0f;
            impl_->heartbeatTimer = 1.05f - urgency * 0.4f;
            impl_->playFlat(impl_->heartbeat, 0.55f + urgency * 0.35f, 0.9f + urgency * 0.3f);
        }
    } else {
        impl_->heartbeatTimer = 0.2f;
    }
}

void Audio::handleEvent(const GameEvent& ev, Vec3 listenerEye, float yaw) {
    if (impl_ == nullptr || !impl_->device) return;
    switch (ev.type) {
        case EventType::Shot: {
            if (ev.weapon == 1) {
                Sound& s = impl_->shotgun[impl_->shotgunCursor % kShotgunPool];
                impl_->shotgunCursor = (impl_->shotgunCursor + 1) % kShotgunPool;
                impl_->playFlat(s, 0.85f, 0.94f + impl_->next01() * 0.12f);
            } else {
                Sound& s = impl_->pistol[impl_->pistolCursor % kPistolPool];
                impl_->pistolCursor = (impl_->pistolCursor + 1) % kPistolPool;
                impl_->playFlat(s, 0.72f, 0.96f + impl_->next01() * 0.1f);
            }
            break;
        }
        case EventType::EmptyClick:
            impl_->playFlat(impl_->click, 0.5f, 0.75f);
            break;
        case EventType::ReloadStart:
            impl_->playFlat(impl_->click, 0.45f, 0.65f);
            break;
        case EventType::ReloadEnd:
            impl_->playFlat(impl_->click, 0.5f, 1.15f);
            break;
        case EventType::WeaponSwap:
            impl_->playFlat(impl_->click, 0.4f, 0.9f);
            break;
        case EventType::ZombieGrowl: {
            Sound& s = impl_->zombie[impl_->zombieCursor % kZombiePool];
            impl_->zombieCursor = (impl_->zombieCursor + 1) % kZombiePool;
            impl_->playSpatial(s, ev.position, listenerEye, yaw, 0.7f, 0.8f + impl_->next01() * 0.3f);
            break;
        }
        case EventType::ZombieAttack: {
            Sound& s = impl_->zombie[impl_->zombieCursor % kZombiePool];
            impl_->zombieCursor = (impl_->zombieCursor + 1) % kZombiePool;
            impl_->playSpatial(s, ev.position, listenerEye, yaw, 0.95f, 1.1f + impl_->next01() * 0.15f);
            break;
        }
        case EventType::Hit:
        case EventType::Headshot:
            impl_->playFlat(impl_->click, ev.type == EventType::Headshot ? 0.35f : 0.22f,
                            ev.type == EventType::Headshot ? 1.5f : 1.2f);
            break;
        case EventType::PlayerDamaged:
            impl_->playFlat(impl_->thump, 0.9f, 0.9f + impl_->next01() * 0.2f);
            break;
        case EventType::Pickup:
            impl_->playFlat(impl_->pickup, 0.6f, 1.0f);
            break;
        case EventType::WaveStart:
            impl_->playFlat(impl_->horn, 0.55f, 1.0f);
            break;
        case EventType::ExtractionOpen:
            impl_->playFlat(impl_->horn, 0.65f, 1.25f);
            impl_->playFlat(impl_->pickup, 0.5f, 0.75f);
            break;
        case EventType::Win:
            impl_->playFlat(impl_->pickup, 0.65f, 1.3f);
            break;
        case EventType::Lose:
            impl_->playFlat(impl_->thump, 0.95f, 0.55f);
            break;
        default:
            break;
    }
}

}  // namespace cp14::audio
