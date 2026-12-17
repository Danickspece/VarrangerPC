#pragma once

#include <algorithm>
#include <array>
#include <set>
#include <string>
#include <vector>

namespace Varranger {

struct ChordResult {
    std::string name;
    int rootPitchClass = -1;
    int bassPitchClass = -1;
    explicit operator bool() const noexcept { return !name.empty(); }
};

inline ChordResult detectChord(const std::vector<int>& midiNotes) {
    if (midiNotes.size() < 3) return {};

    static const std::array<const char*, 12> noteNames = {
        "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si"
    };
    struct Shape { std::vector<int> intervals; const char* suffix; };
    static const std::array<Shape, 11> shapes = {{
        {{0, 3, 6, 9}, "dim7"}, {{0, 3, 6, 10}, "m7b5"},
        {{0, 4, 7, 11}, "maj7"}, {{0, 3, 7, 10}, "m7"},
        {{0, 4, 7, 10}, "7"}, {{0, 4, 7}, ""},
        {{0, 3, 7}, "m"}, {{0, 3, 6}, "dim"},
        {{0, 4, 8}, "aug"}, {{0, 5, 7}, "sus4"}, {{0, 2, 7}, "sus2"}
    }};

    std::set<int> pitchClasses;
    int bass = 127;
    for (const int note : midiNotes) {
        if (note < 0 || note > 127) continue;
        pitchClasses.insert(note % 12);
        bass = std::min(bass, note);
    }
    if (pitchClasses.size() < 3 || bass == 127) return {};

    const int bassPc = bass % 12;
    for (const auto& shape : shapes) {
        for (int root = 0; root < 12; ++root) {
            bool matches = true;
            for (const int interval : shape.intervals)
                if (pitchClasses.count((root + interval) % 12) == 0) { matches = false; break; }
            if (!matches) continue;

            const std::string suffix = shape.suffix;
            const bool wordSuffix = suffix == "m" || suffix == "dim" || suffix == "aug";
            std::string name = std::string(noteNames[(size_t)root])
                + (wordSuffix ? " " : "") + suffix;
            if (bassPc != root) name += "/" + std::string(noteNames[(size_t)bassPc]);
            return {name, root, bassPc};
        }
    }
    return {};
}

} // namespace Varranger
