/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include "veyra/pipeline/ExtGuideV2.h"

namespace eg = veyra::extguide;
namespace fs = std::filesystem;
// The synthetic stream starts before the first picture and crosses the eight-bit counter wrap.
// Picture size of the stream: 2560 x 1440 unless given (1920 x 1080 is the other 60 Hz capture size).
static unsigned width = 2560;
static unsigned height = 1440;
static size_t rawBytes = size_t(width) * height * 3;

static void ensure(bool okay, const std::string& error) {
    if (!okay) throw std::runtime_error(error);
}
static void readExact(const fs::path& name, void* destination, size_t bytes) {
    std::ifstream input(name, std::ios::binary);
    ensure(bool(input.read(static_cast<char*>(destination), bytes)) && input.peek() == EOF,
           "Unreadable or incorrectly sized " + name.string());
}

int main(int argc, char** argv) try {
    ensure(argc == 2 || argc == 4, "Expected synthetic capture folder [width height]");
    const fs::path root(argv[1]);
    if (argc == 4) {
        width = unsigned(std::stoul(argv[2]));
        height = unsigned(std::stoul(argv[3]));
        ensure(eg::sizeOk(width, height), "Unsupported picture size");
        rawBytes = size_t(width) * height * 3;
    }
    std::ifstream truth(root / "truth.txt");
    ensure(bool(truth), "Missing synthetic truth");
    std::array<std::array<eg::Pairing, 4>, 4> readers;
    for (auto& offsets : readers)
        for (unsigned i = 0; i < offsets.size(); ++i) offsets[i].offset = int(i + 1);
    eg::LevelCal calibration;
    eg::CounterTrack counter;
    std::vector<uint8_t> image(rawBytes);
    std::vector<std::shared_ptr<const eg::GuidanceV2>> sources;
    unsigned pictures = 0, headers = 0, accepted = 0, rejected = 0, gaps = 0;
    std::string line;
    while (std::getline(truth, line)) {
        std::istringstream fields(line);
        unsigned sample = 0;
        std::string kind;
        ensure(bool(fields >> sample >> kind), "Invalid truth row");
        if (kind == "X") {
            ++gaps;
            sources.push_back(nullptr);
            continue;
        }
        readExact(root / (std::to_string(sample) + ".raw"), image.data(), rawBytes);
        eg::P010View view{};
        view.w = width;
        view.h = height;
        view.y = image.data();
        view.yStride = width * 2;
        view.uv = image.data() + size_t(width) * height * 2;
        view.uvStride = width * 2;
        if (kind == "P") {
            ensure(!eg::parseHeaderV2(view).ok, "Accepted a picture as a data header");
            ensure(sources.size() == pictures + 1, "Bad data/picture order");
            for (unsigned lead = 0; lead < 4; ++lead) {
                for (unsigned i = 0; i < 4; ++i) {
                    auto& pairing = readers[lead][i];
                    const int wanted = int(pictures) - (lead == 1 ? 0 : int(i));
                    const auto expected = wanted < 0 ? nullptr : sources.at(size_t(wanted));
                    auto actual = pairing.onPicture(true, nullptr);
                    ensure(actual == expected,
                           "Pairing error on picture " + std::to_string(pictures) +
                           " with lead " + std::to_string(lead) + " offset " + std::to_string(i+1));
                    ensure(!pairing.onPicture(false, nullptr), "A repeated picture consumed guidance");
                    ++accepted;
                }
            }
            ++pictures;
            continue;
        }
        ensure(kind == "D", "Unexpected sample kind");
        unsigned index = 0;
        ensure(bool(fields >> index), "Missing expected counter");
        const uint8_t expected = static_cast<uint8_t>(250u + index);
        std::array<std::array<uint16_t, 96>, 4> strips{};
        readExact(root / (std::to_string(sample) + ".headers"), strips.data(), sizeof(strips));
        std::shared_ptr<eg::GuidanceV2> guide;
        for (unsigned lead = 0; lead < 4; ++lead) {
            std::memcpy(image.data(), strips[lead].data(), sizeof(strips[lead]));
            const auto header = eg::parseHeaderV2(view);
            ensure(header.ok && !header.dim && !header.part && header.counter == expected &&
                       header.lead == lead, "Valid header did not round trip");
            ++headers;
            if (lead == 0) {
                ensure(counter.onData(header.counter), "Fresh data refused");
                ensure(!counter.onData(header.counter), "Repeat data accepted");
                calibration.add(view);
                guide = eg::decodeV2(view, header, calibration);
                if (guide) ensure(guide->counter == expected, "Decoded counter disagrees with header");
            }
            if (guide) {
                for (auto& pairing : readers[lead]) pairing.onData(guide, header.lead);
            }
            // Corrupt just one lead bit, leaving the separately computed CRC unchanged.
            auto pixel = strips[lead][66];
            pixel = uint16_t((pixel > (512u<<6) ? 64u : 940u) << 6);
            std::memcpy(image.data() + 66*sizeof(pixel), &pixel, sizeof(pixel));
            ensure(!eg::parseHeaderV2(view).ok, "Corrupt header accepted");
            ++rejected;
        }
        sources.push_back(guide);
    }
    ensure(pictures == 18 && gaps == 1 && counter.lost() == 1 && counter.repeats() == 17 &&
               accepted == 288 && headers == 68 && rejected == 68, "Incomplete capture pass");
    ensure(sources.at(3) && sources.at(3)->counter == 253 && sources.at(6) && sources.at(6)->counter == 0 &&
               !sources.at(7) && sources.back() && sources.back()->counter == 11, "Calibration, wrap or missing-frame control failed");
    std::cout << "PASS " << width << "x" << height << " P010, 18 picture slots, 1 missing data sample, counter 250 through 11.\n"
              << headers << " valid encoded headers read, " << rejected << " CRC controls rejected, "
              << accepted << " picture assignments checked across four lead values and four legacy offsets.\n";
    return 0;
} catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
