#pragma once

#include <array>
#include <vector>

namespace Varranger {

constexpr int variationA = 0, variationB = 1, variationC = 2, variationD = 3;
constexpr int fillA = 4, fillB = 5, fillC = 6, fillD = 7, breakSection = 8;
constexpr int intro1 = 9, intro2 = 10, intro3 = 11;
constexpr int ending1 = 12, ending2 = 13, ending3 = 14;

// A first original practice pattern, with two eighth-note ticks per quarter note.
// This is an original pattern, not an imported or proprietary keyboard style.
struct StyleTick {
    bool kick = false;
    bool snare = false;
    bool hiHat = false;
    bool bass = false;
    bool chord = false;
};

struct SectionExit {
    int nextSection = -1;
    bool stop = false;
};

inline SectionExit sectionExitAfterBar(int section, int selectedMain = variationA) {
    if (section >= fillA && section <= fillD) return {section - fillA, false};
    if (section == breakSection) return {selectedMain, false};
    if (section >= intro1 && section <= intro3) return {variationA, false};
    if (section >= ending1 && section <= ending3) return {-1, true};
    return {};
}

inline StyleTick basicStyleTick(int tickInBar, int beatsPerBar = 4, int section = variationA) {
    const int ticksPerBar = beatsPerBar * 2;
    const int tick = ((tickInBar % ticksPerBar) + ticksPerBar) % ticksPerBar;
    const int beat = tick / 2;
    const bool fourFour = beatsPerBar == 4;
    if (section >= fillA && section <= fillD) {
        const int kind = section - fillA;
        const bool lastBeat = beat == beatsPerBar - 1;
        const bool snare = kind == 0 ? tick >= ticksPerBar - 2
            : kind == 1 ? (tick % 4 == 2)
            : kind == 2 ? (tick % 2 == 0)
            : tick >= ticksPerBar - 4;
        return {(lastBeat && tick % 2 == 0) || (kind == 3 && tick == 0), snare, true,
                tick % 4 == 0, tick == 0 || (fourFour && tick == 8)};
    }
    if (section == breakSection)
        return {false, false, false, tick == 0, tick == 0};
    if (section >= intro1 && section <= intro3) {
        const int kind = section - intro1;
        return {tick == 0 || (kind >= 1 && fourFour && tick == ticksPerBar - 2),
                (kind == 2 && tick == ticksPerBar - 2),
                kind == 2 && tick % 2 == 0,
                tick == 0,
                tick == 0 || (kind == 1 && tick == beatsPerBar * 2 - 2)};
    }
    if (section >= ending1 && section <= ending3) {
        const int kind = section - ending1;
        const bool endBeat = beat == beatsPerBar - 1 && tick % 2 == 0;
        return {tick == 0 || (kind == 1 && fourFour && tick == beatsPerBar),
                (kind == 1 && endBeat) || (kind == 2 && tick == ticksPerBar - 2),
                kind == 2 && tick == 0,
                tick == 0,
                tick == 0 || (kind == 1 && endBeat)};
    }
    if (section == variationA)
        return {beat == 0 || (fourFour && beat == 2),
                fourFour && (beat == 1 || beat == 3),
                tick % 2 == 0,
                tick % 2 == 0,
                tick % 2 == 0};

    if (section == variationB)
        return {beat == 0 || (fourFour && beat == 2) || (fourFour && tick == 7),
                (fourFour && (beat == 1 || beat == 3)) || (!fourFour && beat == 2),
                true, tick % 4 == 0, tick % 4 == 0};
    if (section == variationC)
        return {beat == 0 || (fourFour && beat == 2) || (fourFour && beat == 3),
                fourFour && (beat == 1 || beat == 3), true,
                tick % 2 == 0, tick % 4 == 0};
    return {beat == 0 || (fourFour && beat == 2) || (fourFour && tick == 5) || (fourFour && tick == 13),
            fourFour && (beat == 1 || beat == 3), true,
            tick % 4 == 0, tick % 4 == 0};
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
