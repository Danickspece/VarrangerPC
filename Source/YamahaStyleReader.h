#pragma once

#include <cstdint>
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace Varranger {

enum class YamahaStyleFormat { Unknown, SFF1, SFF2 };

struct YamahaStyleMarker {
    std::string name;
    std::uint32_t tick = 0;
};

struct StyleMidiEvent {
    std::uint32_t tick = 0;
    std::uint8_t status = 0, data1 = 0, data2 = 0;
};

struct YamahaStyleInfo {
    YamahaStyleFormat format = YamahaStyleFormat::Unknown;
    std::uint16_t ticksPerQuarter = 0;
    std::uint32_t tempoMicrosecondsPerQuarter = 500000;
    std::vector<YamahaStyleMarker> markers;
    std::vector<StyleMidiEvent> events;
    std::string error;
    explicit operator bool() const noexcept { return error.empty() && format != YamahaStyleFormat::Unknown; }
};

inline bool findYamahaStyleSection(const YamahaStyleInfo& style, const std::string& wanted,
                                   std::uint32_t& start, std::uint32_t& end) {
    const auto lower = [](std::string value) {
        std::transform(value.begin(), value.end(), value.begin(),
                       [](unsigned char c) { return (char)std::tolower(c); });
        return value;
    };
    const auto target = lower(wanted);
    for (std::size_t i = 0; i < style.markers.size(); ++i) {
        if (lower(style.markers[i].name) != target) continue;
        start = style.markers[i].tick;
        end = start;
        for (std::size_t j = i + 1; j < style.markers.size(); ++j) {
            if (style.markers[j].tick > start) { end = style.markers[j].tick; break; }
        }
        if (end == start) {
            end = start + style.ticksPerQuarter * 4u;
            if (!style.events.empty()) end = std::max(end, style.events.back().tick + 1u);
        }
        return end > start;
    }
    return false;
}

// Reads the Standard MIDI File 0 container used by traditional Yamaha styles.
// It only identifies the dialect and section marker positions; CASM chord
// conversion is intentionally not inferred here.
inline YamahaStyleInfo inspectYamahaStyle(const std::uint8_t* bytes, std::size_t size) {
    YamahaStyleInfo result;
    const auto fail = [&result](const char* message) { result.error = message; return result; };
    const auto fourcc = [bytes, size](std::size_t at, const char* text) {
        return at + 4 <= size && bytes[at] == text[0] && bytes[at + 1] == text[1]
            && bytes[at + 2] == text[2] && bytes[at + 3] == text[3];
    };
    const auto be16 = [bytes](std::size_t at) { return (std::uint16_t)((bytes[at] << 8) | bytes[at + 1]); };
    const auto be32 = [bytes](std::size_t at) { return (std::uint32_t(bytes[at]) << 24)
        | (std::uint32_t(bytes[at + 1]) << 16) | (std::uint32_t(bytes[at + 2]) << 8) | bytes[at + 3]; };
    if (bytes == nullptr || size < 22 || !fourcc(0, "MThd")) return fail("No es un archivo MIDI válido.");
    const auto headerLength = be32(4);
    if (headerLength < 6 || 8u + headerLength > size) return fail("Cabecera MIDI incompleta.");
    const auto format = be16(8), tracks = be16(10), division = be16(12);
    if (format != 0 || tracks != 1) return fail("El estilo debe usar MIDI formato 0 con una pista.");
    if ((division & 0x8000u) != 0 || division == 0) return fail("La resolución MIDI no es compatible.");
    result.ticksPerQuarter = division;
    std::size_t pos = 8 + headerLength;
    if (!fourcc(pos, "MTrk") || pos + 8 > size) return fail("Falta la pista MIDI del estilo.");
    const std::uint32_t trackLength = be32(pos + 4);
    pos += 8;
    if (trackLength > size - pos) return fail("La pista MIDI está truncada.");
    const std::size_t end = pos + trackLength;
    std::uint8_t runningStatus = 0;
    std::uint32_t tick = 0;
    bool foundSInt = false;
    const auto readVlq = [bytes, end](std::size_t& cursor, std::uint32_t& value) {
        value = 0;
        for (int i = 0; i < 4; ++i) {
            if (cursor >= end) return false;
            const auto b = bytes[cursor++];
            value = (value << 7) | (b & 0x7fu);
            if ((b & 0x80u) == 0) return true;
        }
        return false;
    };
    while (pos < end) {
        std::uint32_t delta = 0;
        if (!readVlq(pos, delta) || delta > UINT32_MAX - tick) return fail("Evento MIDI con tiempo inválido.");
        tick += delta;
        if (pos >= end) return fail("Evento MIDI incompleto.");
        std::uint8_t status = bytes[pos];
        if (status < 0x80u) {
            if (runningStatus < 0x80u || runningStatus >= 0xf0u) return fail("Estado MIDI incompleto.");
            status = runningStatus;
        } else {
            ++pos;
            if (status < 0xf0u) runningStatus = status;
        }
        if (status == 0xffu) {
            if (pos >= end) return fail("Metaevento MIDI incompleto.");
            const auto type = bytes[pos++];
            std::uint32_t length = 0;
            if (!readVlq(pos, length) || length > end - pos) return fail("Metaevento MIDI truncado.");
            std::string text(reinterpret_cast<const char*>(bytes + pos), length);
            if (text == "SFF1") result.format = YamahaStyleFormat::SFF1;
            else if (text == "SFF2") result.format = YamahaStyleFormat::SFF2;
            if (text == "SInt") foundSInt = true;
            if (type == 0x06 && !text.empty()) result.markers.push_back({text, tick});
            if (type == 0x51 && length == 3)
                result.tempoMicrosecondsPerQuarter = (std::uint32_t(bytes[pos]) << 16)
                    | (std::uint32_t(bytes[pos + 1]) << 8) | bytes[pos + 2];
            pos += length;
            if (type == 0x2f) break;
        } else if (status == 0xf0u || status == 0xf7u) {
            std::uint32_t length = 0;
            if (!readVlq(pos, length) || length > end - pos) return fail("SysEx MIDI truncado.");
            pos += length;
        } else {
            const int dataBytes = ((status & 0xf0u) == 0xc0u || (status & 0xf0u) == 0xd0u) ? 1 : 2;
            if (bytes[pos] >= 0x80u) return fail("Datos de evento MIDI inválidos.");
            const auto data1 = bytes[pos];
            ++pos;
            std::uint8_t data2 = 0;
            if (dataBytes == 2) {
                if (pos >= end || bytes[pos] >= 0x80u) return fail("Evento MIDI truncado.");
                data2 = bytes[pos];
                ++pos;
            }
            result.events.push_back({tick, status, data1, data2});
        }
    }
    if (result.format == YamahaStyleFormat::Unknown) return fail("No se encontró la marca SFF1 o SFF2.");
    if (!foundSInt) return fail("No se encontró la marca SInt del estilo Yamaha.");
    if (result.markers.empty()) return fail("No se encontraron marcadores de secciones.");
    return result;
}

} // namespace Varranger
