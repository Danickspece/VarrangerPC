#include "../Source/StemAnalyzer.h"
#include <cstdlib>
#include <cmath>
#include <vector>

int main() {
    constexpr double sampleRate = 10000.0;
    std::vector<float> audio((std::size_t)(sampleRate * 10.0), 0.0f);
    for (int beat = 0; beat < 20; ++beat) {
        const auto start = (std::size_t)(beat * sampleRate * 0.5);
        for (int i = 0; i < 160 && start + (std::size_t)i < audio.size(); ++i)
            audio[start + (std::size_t)i] = (i % 2 == 0 ? 0.6f : -0.6f);
    }
    const auto result = Varranger::analyzeDrumStem(audio, sampleRate);
    if (!result.ok || std::abs(result.tempoBpm - 120.0) > 2.0 || result.drumHits.size() < 16) return EXIT_FAILURE;
    for (const auto& hit : result.drumHits)
        if (hit.note != 36 && hit.note != 38 && hit.note != 42) return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
