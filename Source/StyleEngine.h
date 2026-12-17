#pragma once

#include <array>
#include <vector>

namespace Varranger {

// A first original practice pattern, with two eighth-note ticks per quarter note.
// This is an original pattern, not an imported or proprietary keyboard style.
struct StyleTick {
    bool kick = false;
    bool snare = false;
    bool hiHat = false;
    bool bass = false;
    bool chord = false;
};

inline StyleTick basicStyleTick(int tickInBar, int beatsPerBar = 4, int variation = 0) {
    const int ticksPerBar = beatsPerBar * 2;
    const int tick = ((tickInBar % ticksPerBar) + ticksPerBar) % ticksPerBar;
    const int beat = tick / 2;
    const bool fourFour = beatsPerBar == 4;
    if (variation == 0)
        return {beat == 0 || (fourFour && beat == 2),
                fourFour && (beat == 1 || beat == 3),
                tick % 2 == 0,
                tick % 2 == 0,
                tick % 2 == 0};

    // Variation B uses busier hats and a syncopated kick, with fewer bass/chord hits.
    return {beat == 0 || (fourFour && beat == 2) || (fourFour && tick == 7),
            (fourFour && (beat == 1 || beat == 3)) || (!fourFour && beat == 2),
            true,
            tick % 4 == 0,
            tick % 4 == 0};
}

inline std::array<int, 3> chordVoicing(int rootPitchClass, bool minor, int inversion = 0) {
    const int third = minor ? 3 : 4;
    std::array<int, 3> notes = {rootPitchClass, (rootPitchClass + third) % 12,
                                (rootPitchClass + 7) % 12};
    const int turns = ((inversion % 3) + 3) % 3;
    for (int i = 0; i < turns; ++i) {
        notes[0] += 12;
        const int first = notes[0];
        notes[0] = notes[1]; notes[1] = notes[2]; notes[2] = first;
    }
    return notes;
}

} // namespace Varranger
