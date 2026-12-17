#include "../Source/ChordDetector.h"
#include <iostream>
#include <string>
#include <vector>

static bool expect(const std::vector<int>& notes, const std::string& expected) {
    const auto chord = Varranger::detectChord(notes);
    if (chord.name != expected) {
        std::cerr << "Expected '" << expected << "', got '" << chord.name << "'\n";
        return false;
    }
    return true;
}

int main() {
    bool ok = true;
    ok &= expect({60, 64, 67}, "Do");
    ok &= expect({57, 60, 64}, "La m");
    ok &= expect({64, 67, 72}, "Do/Mi");
    ok &= expect({60, 64, 67, 70}, "Do7");
    ok &= expect({60, 63, 66}, "Do dim");
    ok &= expect({60, 64}, "");
    ok &= expect({}, "");
    return ok ? 0 : 1;
}
