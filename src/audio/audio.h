#pragma once
// ---------------------------------------------------------------- sound
//
// All sound effects are synthesised at start-up (no asset files) and played
// through SDL3. Several SDL audio streams are bound to the default device so
// overlapping effects are mixed together.


#include <SDL3/SDL_audio.h>

#include <cstddef>
#include <random>
#include <vector>

enum class Sfx { Card, Flip, Chip, Shuffle, Win, Blackjack, Lose, Push, Count };

class Audio {
public:
    Audio();

    ~Audio();

    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    void play(Sfx sfx);

    bool toggle_mute() { return muted_ = !muted_; }
    void set_muted(bool m) { muted_ = m; }
    bool muted() const { return muted_; }

private:
    static constexpr int kRate = 44100;

    std::vector<float>& make(Sfx sfx, double seconds);

    // Band-limited noise burst: the "snap" of a card hitting the felt.
    void add_snap(std::vector<float>& v, double at, double amp, double decay, double hp);

    // Soft swish of a card sliding across the cloth.
    void add_slide(std::vector<float>& v, double at, double len, double amp);

    // Short metallic "clack" of two clay chips touching.
    void add_click(std::vector<float>& v, double at, double amp);

    // One coin striking another: a very short, bright, mostly noisy "tick"
    // with only a brief high metallic ring (long rings sound like chimes).
    void add_coin(std::vector<float>& v, double at, double f, double amp);

    // Bell-like tone for the result chimes.
    void add_bell(std::vector<float>& v, double at, double freq, double amp, double decay);

    // Mellow, slightly detuned tone for the losing sting.
    void add_soft(std::vector<float>& v, double at, double freq, double len, double amp);

    void synthesise();

    std::vector<SDL_AudioStream*> streams_;
    std::vector<float> sounds_[static_cast<int>(Sfx::Count)];
    size_t next_ = 0;
    bool muted_ = false;
    std::mt19937 rng_{99};
    std::uniform_real_distribution<float> noise_{-1.0f, 1.0f};
};
