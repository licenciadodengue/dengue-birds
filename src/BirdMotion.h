#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace birds3d {

// The editor samples the audio-thread voice gate and note counter together.
// A short strike can start and finish between UI frames. Its counter change
// still earns a visible stroke, including when another voice is already held.
struct VoiceMotion {
    float opening{};
    float accent{};
    double seconds{};

    bool advance(float delta, float voices, std::uint64_t generation) noexcept {
        delta = std::clamp(delta, 0.f, .10f);
        const bool attack = primed && generation != previousGeneration;
        primed = true;
        previousGeneration = generation;
        if (attack) {
            minimumStroke = .085f;
            accent = 1.f;
        }
        const bool wasMoving = opening > 0.f;
        const float target = minimumStroke > 0.f ? 1.f : std::clamp(voices, 0.f, 1.f);
        minimumStroke = std::max(0.f, minimumStroke - delta);
        const float response = target > opening ? .035f : .058f;
        opening += (target - opening) * -std::expm1(-delta / response);
        accent *= std::exp(-delta / .12f);
        if (target == 0.f && opening < .006f) {
            opening = 0.f;
            accent = 0.f;
            seconds = 0.;
        } else {
            seconds += double(delta) * (.75 + .25 * opening + .35 * accent);
        }
        return wasMoving || opening > 0.f;
    }

private:
    std::uint64_t previousGeneration{};
    bool primed{};
    float minimumStroke{};
};
} // namespace birds3d
