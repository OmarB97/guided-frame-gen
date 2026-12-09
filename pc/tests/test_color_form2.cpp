/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
// Color form 2: one color per block from the color samples of the two pick pictures.
//
// With color form 2 the color sample of a pick picture is the color of one 2x2 block of the console's frame: in pick
// picture B the block at B's own pick position, in pick picture A the opposite block. A game frame so brings the
// colors of half the blocks, and the app makes the other half: from the frame before where the picture stands, from
// this frame's neighbors where it moves (ExtGuidePiecesColorRule.h).
//
// The runner makes ten game frames of 96 x 64 blocks and works the rule out on its own, without and with the guard:
// a standing picture on the left, one flat color in the middle that changes with every game frame and comes back
// every second one, and on the right a picture whose colors move a few codes from frame to frame.
//   test_color_form2 <file> <blocks across> <blocks down> <game frames> <first frame counter>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include "veyra/pipeline/ExtGuidePieces.h"
#include "veyra/pipeline/ExtGuidePiecesColorRule.h"

namespace eg = veyra::extguide;

static void ensure(bool okay, const std::string& error) {
    if (!okay) throw std::runtime_error(error);
}

int main(int argc, char** argv) try {
    ensure(argc == 6, "usage: test_color_form2 <file> <blocks across> <blocks down> <game frames> <first frame counter>");
    const unsigned across = unsigned(std::atoi(argv[2])), down = unsigned(std::atoi(argv[3]));
    const unsigned frames = unsigned(std::atoi(argv[4])), first = unsigned(std::atoi(argv[5]));
    ensure(across >= 12 && down >= 4 && !(across & 1) && !(down & 1) && frames >= 5, "the picture is too small");
    const size_t blocks = size_t(across) * down, pairs = blocks * 2, planePairs = blocks / 2;
    const size_t perFrame = pairs * 3 + planePairs * 2;   // the true colors, B's plane, A's plane, made without and with the guard
    std::vector<uint16_t> words(perFrame * frames);
    {
        std::ifstream in(argv[1], std::ios::binary);
        in.read(reinterpret_cast<char*>(words.data()), std::streamsize(words.size() * 2));
        ensure(in.gcount() == std::streamsize(words.size() * 2) && in.peek() == std::ifstream::traits_type::eof(), "the fixture has another size");
    }
    // extguide.ini's two ends of "the neighbors changed little", as the app hands them to the rule for a
    // limited-range cable: codes of 1023 of a color difference signal, in the unit of a 16-bit word read as 0 to 1.
    const float unit = 896.0f / 1023.0f * 64.0f / 65535.0f;
    const float low = float(eg::kPiecesColorLowDefault) * unit, high = float(eg::kPiecesColorHighDefault) * unit;
    const unsigned third = across / 3;
    long largest = 0, standing = 0, standingChecked = 0;
    for (unsigned guard = 0; guard < 2; ++guard) {
        std::vector<float> kept(blocks * 4), keptNew(blocks * 4), out(pairs), b(planePairs), a(planePairs);
        for (unsigned n = 0; n < frames; ++n) {
            const uint16_t* truth = words.data() + perFrame * n;
            const uint16_t* planeB = truth + pairs;
            const uint16_t* planeA = planeB + planePairs;
            const uint16_t* expected = planeA + planePairs + (guard ? pairs : 0);
            for (size_t i = 0; i < planePairs; ++i) {
                b[i] = float(planeB[i]) / 65535.0f;
                a[i] = float(planeA[i]) / 65535.0f;
            }
            eg::PiecesColorRule rule;
            rule.site = eg::piecesPickB(uint8_t(first + n));
            rule.have = std::min(n, 3u);
            rule.low = low;
            rule.high = high;
            rule.guard = guard;
            eg::piecesColorBlocks(b.data(), a.data(), kept.data(), out.data(), keptNew.data(), across / 2, down / 2, rule);
            kept.swap(keptNew);
            const std::string where = " (game frame " + std::to_string(n) + (guard ? ", with the guard)" : ", without the guard)");
            // Does the block's true color lie within the true colors of its four neighbors?
            const auto within = [&](unsigned x, unsigned y) {
                static constexpr int step[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
                for (unsigned c = 0; c < 2; ++c) {
                    long least = 65536, most = -1;
                    for (const auto& s : step) {
                        const int nx = int(x) + s[0], ny = int(y) + s[1];
                        if (nx < 0 || ny < 0 || nx >= int(across) || ny >= int(down)) continue;
                        const long value = truth[(size_t(ny) * across + size_t(nx)) * 2 + c];
                        least = std::min(least, value);
                        most = std::max(most, value);
                    }
                    const long own = truth[(size_t(y) * across + x) * 2 + c];
                    if (own < least || own > most) return false;
                }
                return true;
            };
            for (unsigned y = 0; y < down; ++y) for (unsigned x = 0; x < across; ++x) {
                const size_t at = (size_t(y) * across + x) * 2;
                const unsigned position = (x & 1) + (y & 1) * 2;
                const bool carried = position == rule.site || position == 3 - rule.site;
                // The standing picture, away from the changing middle: every block exact once two game frames are
                // held. With the guard and three game frames held that goes for every block whose color lies within
                // its neighbors' colors. One that stands out from all four can be a standing pattern or a flat area
                // that changes color with every game frame: the samples are the same, and the guard takes the second.
                bool exact = n >= 2 && x + 1 < third;
                if (exact && guard) {
                    ++standing;
                    exact = carried || n == 2 || within(x, y);
                    standingChecked += exact;
                }
                for (unsigned c = 0; c < 2; ++c) {
                    const long made = std::lround(out[at + c] * 65535.0f);
                    const long off = std::labs(made - long(expected[at + c]));
                    largest = std::max(largest, off);
                    ensure(off <= 8, "a block differs from the reference rule by " + std::to_string(off) + " of 65535" + where);
                    if (carried) ensure(made == long(truth[at + c]), "a block this game frame carries is not shown as sent" + where);
                    if (exact) ensure(std::labs(made - long(truth[at + c])) <= 1, "a standing picture is not shown exactly" + where);
                    // The middle: on odd frames the neighbors show the color they showed two game frames back, while the
                    // block itself was last sent in another color. Without the guard it keeps that color for this one
                    // frame; with the guard it takes this frame's.
                    if (!carried && n >= 3 && (n & 1) && x > third && x + 1 < 2 * third) {
                        const uint16_t* want = guard ? truth : truth - perFrame;
                        ensure(std::labs(made - long(want[at + c])) <= 1,
                               std::string(guard ? "the guard did not give the block this frame's color" : "the block does not show the color of the frame before") + where);
                    }
                }
            }
        }
    }
    ensure(standingChecked * 4 >= standing * 3, "too few standing blocks were checked with the guard");
    std::cout << "color form 2 test: PASS (" << frames << " game frames of " << across << " x " << down
              << " blocks, without and with the guard; the largest difference from the reference rule: " << largest
              << " of 65535; a standing picture is exact from the third game frame, with the guard in the "
              << standingChecked << " of " << standing << " blocks that are carried or lie within their neighbors'"
              << " colors; a color that comes back every second game frame is one frame late without the guard and"
              << " on time with it)\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << "test_color_form2: " << error.what() << "\n";
    return 1;
}
