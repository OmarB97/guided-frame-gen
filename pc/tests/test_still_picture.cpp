/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// A picture at rest is not a paused game.
//
// When the game sends no motion at all (a paused world behind its menus) the data says nothing about a picture that
// still changes, and the app gives frame generation its own motion estimate for that picture. A live picture seen
// from a camera at rest is different: every sample still moves by a fraction of a pixel, and it must keep the game's
// data. If it did not, a scene near the limit would get the game's data for one picture and the app's estimate for
// the next, which shows as single wrong pictures several times a second.
//
// The runner makes twelve 1920 x 1080 data pictures with the reference packer: four of a paused world, four at rest
// (0.14 px in every sample) and four with half the picture moving 3 px.
//   test_still_picture <folder>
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
    ensure(argc == 2, "Expected the folder with the still-picture fixture");
    const fs::path root(argv[1]);
    const char* kinds[] = {"paused", "rest", "moving"};
    std::vector<std::vector<uint8_t>> images;
    eg::LevelCal calibration;
    for (const char* kind : kinds)
        for (unsigned n = 0; n < 4; ++n) {
            std::vector<uint8_t> image(rawBytes);
            std::ifstream input(root / (std::string(kind) + "-" + std::to_string(n) + ".raw"), std::ios::binary);
            ensure(bool(input.read(reinterpret_cast<char*>(image.data()), std::streamsize(rawBytes))), std::string("Unreadable fixture picture: ") + kind);
            const auto header = eg::parseHeaderV2(viewOf(image));
            ensure(header.ok && !header.dim && !header.part && header.lead == 1, "Fixture header did not read");
            calibration.add(viewOf(image));   // the level table is built from the data pictures themselves, as in the app
            images.push_back(std::move(image));
        }
    ensure(calibration.valid(), "Level table not built");
    const uint32_t samples = (width / 2) * (height / 2);
    unsigned frozen = 0, live = 0;
    for (unsigned i = 0; i < images.size(); ++i) {
        const auto view = viewOf(images[i]);
        const auto guide = eg::decodeV2(view, eg::parseHeaderV2(view), calibration);
        ensure(bool(guide) && guide->w == width / 2 && guide->h == height / 2, "Fixture picture did not decode");
        const std::string kind = kinds[i / 4];
        if (kind == "paused") {
            ensure(guide->moving == 0 && guide->meanAbs == 0.0f, "A paused world decoded with motion");
            ensure(eg::frozenWorld(*guide), "A paused world was not taken as frozen");
            ++frozen;
        } else if (kind == "rest") {
            // The first samples of the top row give a byte to the header and the level ramp; every other sample moves.
            ensure(guide->moving > samples - 1024 && guide->meanAbs > 0.05f && guide->meanAbs < 0.5f, "The picture at rest did not decode as small motion everywhere");
            ensure(!eg::frozenWorld(*guide), "A live picture at rest was taken as a paused world");
            ++live;
        } else {
            ensure(guide->moving > samples / 3 && guide->meanAbs > 1.0f, "The moving picture did not decode as moving");
            ensure(!eg::frozenWorld(*guide), "A moving picture was taken as a paused world");
            ++live;
        }
    }
    ensure(frozen == 4 && live == 8, "Incomplete pass");
    std::cout << "still picture test: PASS (4 paused pictures frozen; 4 at rest and 4 moving keep the game's data)\n";
    return 0;
} catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
