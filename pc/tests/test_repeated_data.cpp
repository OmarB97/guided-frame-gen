/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// A paused game draws no new 3D picture, whatever it sends as motion.
//
// When the game is paused, the depth it sends is the same, sample for sample, with every menu picture. What it sends
// as motion then says nothing about the picture on screen:
//  - a pause menu opened while driving repeats the last moving picture's motion, which is motion in nearly every
//    sample, so it does not look like a frozen world (ExtGuideDecider.h, frozenWorld). Frame generation would push the
//    still menu picture along it, and screen text gets faded copies of itself underneath;
//  - on the paused 3D map most of the motion is zero and the rest is other content that changes with every picture.
// RepeatedData looks for the repeated depth. Depth alone can also repeat in a live view that has no edges (open sky,
// a pan over open water); there every motion sample changes from picture to picture, so repeated depth counts only
// while at most a tenth of the motion changed.
//
// The runner makes eighteen 1920 x 1080 data pictures with the reference packer, in this order: three of a drive,
// four that repeat the third under new frame counters (the pause menu), three with the same depth and changing scraps
// of motion (the map), two more of the drive, three of open sky and three of open water with the camera turning.
//   test_repeated_data <folder>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include "veyra/pipeline/ExtGuideV2.h"

namespace eg = veyra::extguide;
namespace fs = std::filesystem;
static const unsigned width = 1920, height = 1080;
static const size_t rawBytes = size_t(width) * height * 3;

static void ensure(bool okay, const std::string& error) {
    if (!okay) throw std::runtime_error(error);
}
static eg::P010View viewOf(const std::vector<uint8_t>& image) {
    eg::P010View view{};
    view.w = width;
    view.h = height;
    view.y = image.data();
    view.yStride = width * 2;
    view.uv = image.data() + size_t(width) * height * 2;
    view.uvStride = width * 2;
    return view;
}

int main(int argc, char** argv) try {
    ensure(argc == 2, "Expected the folder with the repeated-data fixture");
    const fs::path root(argv[1]);
    // In the order the game sent them. true = the game drew no new 3D picture for this one.
    const std::pair<const char*, bool> order[] = {{"drive-0", false}, {"drive-1", false}, {"drive-2", false},
        {"pause-0", true}, {"pause-1", true}, {"pause-2", true}, {"pause-3", true},
        // The first map picture follows the pause menu: same depth, but nearly every motion sample differs from the
        // menu's, so this one picture still passes as live. From the second on the map is known as paused.
        {"map-0", false}, {"map-1", true}, {"map-2", true},
        {"drive-3", false}, {"drive-4", false},
        {"sky-0", false}, {"sky-1", false}, {"sky-2", false},
        {"sea-0", false}, {"sea-1", false}, {"sea-2", false}};
    std::vector<std::vector<uint8_t>> images;
    eg::LevelCal calibration;
    uint8_t lastCounter = 0;
    for (const auto& [name, repeated] : order) {
        std::vector<uint8_t> image(rawBytes);
        std::ifstream input(root / (std::string(name) + ".raw"), std::ios::binary);
        ensure(bool(input.read(reinterpret_cast<char*>(image.data()), std::streamsize(rawBytes))), std::string("Unreadable fixture picture: ") + name);
        const auto header = eg::parseHeaderV2(viewOf(image));
        ensure(header.ok && !header.dim && !header.part && header.lead == 1, "Fixture header did not read");
        // Every picture, paused or not, comes under its own frame counter: the counter cannot tell a pause.
        ensure(images.empty() || uint8_t(header.counter) == uint8_t(lastCounter + 1), "Fixture counters do not run on");
        lastCounter = uint8_t(header.counter);
        calibration.add(viewOf(image));
        images.push_back(std::move(image));
    }
    ensure(calibration.valid(), "Level table not built");
    const uint32_t samples = (width / 2) * (height / 2);
    eg::RepeatedData repeats;
    std::vector<std::shared_ptr<const eg::Guidance>> guides;
    unsigned live = 0, paused = 0;
    for (unsigned i = 0; i < images.size(); ++i) {
        const auto view = viewOf(images[i]);
        const std::shared_ptr<const eg::Guidance> guide = eg::decodeV2(view, eg::parseHeaderV2(view), calibration);
        ensure(bool(guide) && guide->w == width / 2 && guide->h == height / 2, "Fixture picture did not decode");
        const std::string name = order[i].first;
        // None of these pictures is a frozen world by its motion: the paused ones carry the motion of the drive, the
        // map ones enough scraps of it.
        ensure(!eg::frozenWorld(*guide), "Taken as a frozen world: " + name);
        if (name.starts_with("drive") || name.starts_with("pause"))
            ensure(guide->moving > samples / 2 && guide->meanAbs > 5.0f, "Not the motion of a drive: " + name);
        if (name.starts_with("map")) ensure(guide->moving >= 64 && guide->moving < samples / 10, "Not scraps of motion: " + name);
        const bool same = repeats.onPicture(guide);
        ensure(same == order[i].second, std::string(order[i].second ? "A paused picture was taken as live: " : "A live picture was taken as paused: ") + order[i].first);
        ++(same ? paused : live);
        guides.push_back(guide);
    }
    ensure(live == 12 && paused == 6, "Incomplete pass");
    // The same data object handed in again is the receiver's own reuse of it, not the game repeating.
    ensure(!repeats.onPicture(guides.back()), "The same data object counted as a repeat");
    // After a break in the stream nothing is known about the picture before.
    eg::RepeatedData fresh;
    ensure(!fresh.onPicture(guides[4]), "The first picture of a stream counted as a repeat");
    ensure(fresh.onPicture(guides[5]), "The second of two equal pictures did not count as a repeat");
    fresh.reset();
    ensure(!fresh.onPicture(guides[6]), "The first picture after a reset counted as a repeat");
    ensure(!fresh.onPicture(nullptr) && fresh.onPicture(guides[5]), "A picture without data broke the comparison");
    std::cout << "repeated data test: PASS (5 pictures of a drive, 3 of open sky and 3 of open water keep the game's data; 4 of a pause menu and the paused map from its second picture on do not)\n";
    return 0;
} catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
