#include "audio/audio.h"

#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <math.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <random>
#include <vector>

Audio::Audio() {
    SDL_SetHint(SDL_HINT_APP_NAME, "Blackjack");
    // SDL would otherwise catch Ctrl+C/SIGTERM and turn them into SDL quit
    // events, which this GTK app never reads, so the signals got ignored.
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    if (!SDL_Init(SDL_INIT_AUDIO)) return;  // no audio device: stay silent
    SDL_AudioSpec spec{SDL_AUDIO_F32, 1, kRate};
    for (int i = 0; i < 8; ++i) {
        SDL_AudioStream* s =
            SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        if (!s) break;
        SDL_ResumeAudioStreamDevice(s);
        streams_.push_back(s);
    }
    synthesise();
}

Audio::~Audio() {
    for (SDL_AudioStream* s : streams_) SDL_DestroyAudioStream(s);
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void Audio::play(Sfx sfx) {
    if (muted_ || streams_.empty()) return;
    const std::vector<float>& buf = sounds_[static_cast<int>(sfx)];
    if (buf.empty()) return;
    // Prefer an idle stream; otherwise steal the next one in rotation.
    SDL_AudioStream* target = nullptr;
    for (SDL_AudioStream* s : streams_)
        if (SDL_GetAudioStreamQueued(s) == 0) {
            target = s;
            break;
        }
    if (!target) {
        target = streams_[next_++ % streams_.size()];
        SDL_ClearAudioStream(target);
    }
    SDL_PutAudioStreamData(target, buf.data(), static_cast<int>(buf.size() * sizeof(float)));
}

std::vector<float>& Audio::make(Sfx sfx, double seconds) {
    auto& v = sounds_[static_cast<int>(sfx)];
    v.assign(static_cast<size_t>(seconds * kRate), 0.0f);
    return v;
}

// Band-limited noise burst: the "snap" of a card hitting the felt.
void Audio::add_snap(std::vector<float>& v, double at, double amp, double decay, double hp) {
    size_t start = static_cast<size_t>(at * kRate);
    float prev_x = 0, y = 0;
    for (size_t i = start; i < v.size(); ++i) {
        double t = (i - start) / double(kRate);
        float x = noise_(rng_);
        y = hp * (y + x - prev_x);  // one-pole high-pass
        prev_x = x;
        v[i] += amp * y * std::exp(-t / decay);
        if (t > decay * 8) break;
    }
}

// Soft swish of a card sliding across the cloth.
void Audio::add_slide(std::vector<float>& v, double at, double len, double amp) {
    size_t start = static_cast<size_t>(at * kRate);
    float lp = 0;
    for (size_t i = start; i < v.size() && i < start + size_t(len * kRate); ++i) {
        double t = (i - start) / double(kRate) / len;
        lp += 0.35f * (noise_(rng_) - lp);  // low-pass for a breathy sound
        v[i] += amp * lp * std::sin(M_PI * t);
    }
}

// Short metallic "clack" of two clay chips touching.
void Audio::add_click(std::vector<float>& v, double at, double amp) {
    size_t start = static_cast<size_t>(at * kRate);
    const double freqs[] = {2930, 4180, 5650, 7020};
    for (size_t i = start; i < v.size(); ++i) {
        double t = (i - start) / double(kRate);
        if (t > 0.12) break;
        double s = 0;
        for (int k = 0; k < 4; ++k) s += std::sin(2 * M_PI * freqs[k] * t) / (k + 1);
        v[i] += amp * (s * std::exp(-t / 0.018) + noise_(rng_) * std::exp(-t / 0.002));
    }
}

// One coin striking another: a very short, bright, mostly noisy "tick"
// with only a brief high metallic ring (long rings sound like chimes).
void Audio::add_coin(std::vector<float>& v, double at, double f, double amp) {
    size_t start = static_cast<size_t>(at * kRate);
    const double ratio[] = {1.0, 1.53, 2.27};
    const double gain[] = {0.45, 0.35, 0.25};
    const double tau[] = {0.016, 0.011, 0.007};
    float prev_x = 0, hp = 0;
    for (size_t i = start; i < v.size(); ++i) {
        double t = (i - start) / double(kRate);
        if (t > 0.06) break;
        float x = noise_(rng_);
        hp = 0.85f * (hp + x - prev_x);  // high-passed noise: the metallic "tsk"
        prev_x = x;
        double ring = 0;
        for (int k = 0; k < 3; ++k)
            ring += gain[k] * std::sin(2 * M_PI * f * ratio[k] * t) * std::exp(-t / tau[k]);
        v[i] += amp * (hp * std::exp(-t / 0.006) + ring);
    }
}

// Bell-like tone for the result chimes.
void Audio::add_bell(std::vector<float>& v, double at, double freq, double amp, double decay) {
    size_t start = static_cast<size_t>(at * kRate);
    for (size_t i = start; i < v.size(); ++i) {
        double t = (i - start) / double(kRate);
        double env = std::min(1.0, t / 0.004) * std::exp(-t / decay);
        v[i] += amp * env *
                (std::sin(2 * M_PI * freq * t) + 0.35 * std::sin(2 * M_PI * freq * 2.0 * t) +
                 0.12 * std::sin(2 * M_PI * freq * 3.01 * t));
    }
}

// Mellow, slightly detuned tone for the losing sting.
void Audio::add_soft(std::vector<float>& v, double at, double freq, double len, double amp) {
    size_t start = static_cast<size_t>(at * kRate);
    for (size_t i = start; i < v.size() && i < start + size_t(len * kRate); ++i) {
        double t = (i - start) / double(kRate);
        double env = std::min(1.0, t / 0.02) * std::exp(-t / (len * 0.45));
        v[i] += amp * env *
                (std::sin(2 * M_PI * freq * t) + 0.5 * std::sin(2 * M_PI * freq * 1.005 * t) +
                 0.2 * std::sin(2 * M_PI * freq * 2 * t));
    }
}

void Audio::synthesise() {
    {
        auto& v = make(Sfx::Card, 0.16);
        add_slide(v, 0.0, 0.11, 0.22);
        add_snap(v, 0.10, 0.55, 0.006, 0.92);
    }
    {
        auto& v = make(Sfx::Flip, 0.10);
        add_slide(v, 0.0, 0.05, 0.12);
        add_snap(v, 0.035, 0.45, 0.004, 0.95);
    }
    {
        auto& v = make(Sfx::Chip, 0.22);
        add_click(v, 0.0, 0.16);
        add_click(v, 0.055, 0.10);
        add_click(v, 0.095, 0.06);
    }
    {
        auto& v = make(Sfx::Shuffle, 0.95);
        double t = 0.02;
        for (int i = 0; i < 52; ++i) {  // a riffle that speeds up
            add_snap(v, t, 0.18 + 0.12 * (i % 3 == 0), 0.0025, 0.96);
            t += 0.022 - i * 0.00022;
        }
        add_snap(v, t + 0.06, 0.6, 0.007, 0.9);  // squaring the deck
        add_slide(v, t + 0.02, 0.12, 0.25);
    }
    {
        // A shower of coins tumbling onto a pile: quick metallic clinks
        // that bunch up and then thin out as the pile settles.
        auto& v = make(Sfx::Win, 0.5);
        std::uniform_real_distribution<double> u(0, 1);
        double t = 0;
        for (int i = 0; i < 12; ++i) {
            double fade = 1 - i / 15.0;
            add_coin(v, t, 4200 + 2600 * u(rng_), 0.30 * fade + 0.05);
            if (u(rng_) < 0.4)  // a second coin clinking right after
                add_coin(v, t + 0.008 + 0.008 * u(rng_), 4600 + 2600 * u(rng_), 0.18 * fade);
            t += i < 7 ? 0.014 + 0.018 * u(rng_) : 0.03 + 0.035 * u(rng_);
        }
    }
    {
        auto& v = make(Sfx::Blackjack, 1.5);
        const double notes[] = {784.0, 1046.5, 1318.5, 1568.0, 2093.0, 2637.0};
        for (int i = 0; i < 6; ++i) add_bell(v, i * 0.065, notes[i], 0.09, 0.35);
        add_bell(v, 0.45, 2093.0, 0.07, 0.6);
        add_bell(v, 0.45, 2637.0, 0.06, 0.6);
        add_bell(v, 0.45, 3136.0, 0.05, 0.6);
    }
    {
        auto& v = make(Sfx::Lose, 0.8);
        add_soft(v, 0.0, 329.6, 0.28, 0.11);
        add_soft(v, 0.22, 246.9, 0.55, 0.12);
    }
    {
        auto& v = make(Sfx::Push, 0.6);
        add_bell(v, 0.0, 880.0, 0.07, 0.18);
        add_bell(v, 0.12, 880.0, 0.06, 0.22);
    }
    for (auto& v : sounds_)
        for (float& s : v) s = std::clamp(s, -1.0f, 1.0f);
}
