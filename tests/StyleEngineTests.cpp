#include "../Source/StyleEngine.h"
#include <cstdlib>

int main() {
    const auto beatA = Varranger::basicStyleTick(0, 4);
    const auto beatB = Varranger::basicStyleTick(4, 4);
    const auto waltzFirst = Varranger::basicStyleTick(0, 3);
    const auto waltzSecond = Varranger::basicStyleTick(2, 3);
    if (!beatA.kick || !beatB.kick || !beatA.bass || !beatB.chord) return EXIT_FAILURE;
    if (!waltzFirst.kick || !waltzSecond.chord || waltzSecond.kick) return EXIT_FAILURE;
    const auto major = Varranger::chordVoicing(0, false, 0);
    const auto minor = Varranger::chordVoicing(9, true, 0);
    if (major[0] != 0 || major[1] != 4 || major[2] != 7) return EXIT_FAILURE;
    if (minor[0] != 9 || minor[1] != 0 || minor[2] != 4) return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
