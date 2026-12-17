#include "../Source/YamahaStyleReader.h"
#include <cstdlib>
#include <cstdint>
#include <vector>

static std::vector<std::uint8_t> fixture(const char* version) {
    std::vector<std::uint8_t> track = {
        0x00, 0xff, 0x06, 0x04, (std::uint8_t)version[0], (std::uint8_t)version[1], (std::uint8_t)version[2], (std::uint8_t)version[3],
        0x00, 0xff, 0x01, 0x04, 'S', 'I', 'n', 't',
        0x00, 0xff, 0x06, 0x06, 'M', 'a', 'i', 'n', ' ', 'A',
        0x8f, 0x00, 0xff, 0x06, 0x06, 'M', 'a', 'i', 'n', ' ', 'B',
        0x00, 0xff, 0x2f, 0x00
    };
    std::vector<std::uint8_t> data = {
        'M','T','h','d', 0,0,0,6, 0,0, 0,1, 1,0xe0,
        'M','T','r','k', 0,0,0,(std::uint8_t)track.size()
    };
    data.insert(data.end(), track.begin(), track.end());
    return data;
}

int main() {
    for (const auto* version : {"SFF1", "SFF2"}) {
        const auto bytes = fixture(version);
        const auto style = Varranger::inspectYamahaStyle(bytes.data(), bytes.size());
        if (!style || style.ticksPerQuarter != 480 || style.markers.size() != 3) return EXIT_FAILURE;
        const auto expected = version[3] == '1' ? Varranger::YamahaStyleFormat::SFF1 : Varranger::YamahaStyleFormat::SFF2;
        if (style.format != expected) return EXIT_FAILURE;
        std::uint32_t start = 0, end = 0;
        if (!Varranger::findYamahaStyleSection(style, "Main A", start, end) || start != 0 || end != 1920) return EXIT_FAILURE;
    }
    const std::uint8_t invalid[] = {0, 1, 2, 3};
    if (Varranger::inspectYamahaStyle(invalid, sizeof(invalid))) return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
