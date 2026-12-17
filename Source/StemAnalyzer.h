#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include <numeric>

namespace Varranger {

struct DrumHit { std::uint32_t tick = 0; std::uint8_t note = 36, velocity = 90; };
struct StemAnalysisResult {
    double tempoBpm = 0.0;
    int meterNumerator = 4;
    std::vector<DrumHit> drumHits;
    bool ok = false;
};

// Experimental detector for a user-provided, already-separated drum stem.
// It does not separate sources. Input is mono PCM; rhythm classification is
// heuristic and is meant to be corrected by the musician.
inline StemAnalysisResult analyzeDrumStem(const std::vector<float>& mono, double sampleRate) {
    StemAnalysisResult result;
    if (mono.size() < (std::size_t)(sampleRate * 2.0) || sampleRate < 8000.0) return result;
    constexpr double frameSeconds = 0.01;
    const std::size_t frame = (std::size_t)std::max(1.0, sampleRate * frameSeconds);
    const std::size_t frameCount = mono.size() / frame;
    if (frameCount < 200) return result;
    std::vector<double> energy(frameCount, 0.0), flux(frameCount, 0.0), crossings(frameCount, 0.0);
    for (std::size_t f = 0; f < frameCount; ++f) {
        const std::size_t begin = f * frame, end = std::min(mono.size(), begin + frame);
        double sum = 0.0;
        int zeroCrossings = 0;
        for (std::size_t i = begin; i < end; ++i) {
            const double x = mono[i]; sum += x * x;
            if (i > begin && ((mono[i - 1] < 0.0f) != (mono[i] < 0.0f))) ++zeroCrossings;
        }
        const auto count = std::max<std::size_t>(1, end - begin);
        energy[f] = std::sqrt(sum / count);
        crossings[f] = (double)zeroCrossings / count;
        flux[f] = std::max(0.0, energy[f] - (f == 0 ? 0.0 : energy[f - 1]));
    }

    // Search pulse periodicity from 60–200 BPM at 10 ms envelope resolution.
    double bestScore = 0.0;
    int bestLag = 0;
    for (int bpm = 60; bpm <= 200; ++bpm) {
        const int lag = (int)std::lround(60.0 / bpm / frameSeconds);
        if (lag <= 0 || (std::size_t)lag >= frameCount) continue;
        double score = 0.0;
        for (std::size_t i = (std::size_t)lag; i < frameCount; ++i) score += flux[i] * flux[i - (std::size_t)lag];
        if (score > bestScore) { bestScore = score; bestLag = lag; result.tempoBpm = bpm; }
    }
    if (bestLag == 0 || bestScore <= 0.0) return result;

    const double meanFlux = std::accumulate(flux.begin(), flux.end(), 0.0) / flux.size();
    const double threshold = std::max(meanFlux * 1.8, 0.002);
    const double bpm = result.tempoBpm;
    for (std::size_t i = 1; i + 1 < frameCount; ++i) {
        if (flux[i] < threshold || flux[i] < flux[i - 1] || flux[i] < flux[i + 1]) continue;
        const double seconds = i * frameSeconds;
        const auto rawTick = (std::uint32_t)std::llround(seconds * bpm / 60.0 * 480.0);
        const auto quantized = (std::uint32_t)(std::llround(rawTick / 120.0) * 120);
        const double zcr = crossings[i];
        const std::uint8_t note = zcr < 0.12 ? 36 : (zcr < 0.32 ? 38 : 42);
        const int velocity = std::clamp((int)std::lround(65.0 + flux[i] * 4000.0), 50, 127);
        if (!result.drumHits.empty() && result.drumHits.back().tick == quantized) continue;
        result.drumHits.push_back({quantized, note, (std::uint8_t)velocity});
    }
    result.ok = !result.drumHits.empty();
    return result;
}

} // namespace Varranger
