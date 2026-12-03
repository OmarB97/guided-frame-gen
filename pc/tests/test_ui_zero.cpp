/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// Screen items do not move (ExtGuideUiZero.h, the CPU copy of shaders/ExtGuideUiZero.hlsl).
//
// The game's motion has no screen items in it: under a panel or a map it carries the scene's motion, and frame
// generation drags the item along with the scene. So where the screen-text mask is set near a motion sample, the
// sample's motion becomes 0 and, when asked, its depth the nearest (0: the depth texture holds 1 - reversed Z).
// Checked on made-up motion, depth and masks:
//  - a marked place: motion 0; with the depth bit also depth 0; without it the depth stays;
//  - unmarked places keep their motion and depth exactly;
//  - the reach: a mark 2 source pixels away (across, down or both) still counts, 3 away does not;
//  - a mask covering only a box of the picture is placed at the box's offset;
//  - a motion texture of another size than the source picture: each sample stands for the source pixel it was made
//    from (x * source width / texture width);
//  - no mask for the picture: nothing changes;
//  - with the band bit the subtitle band's rectangle is left alone: a mark in it changes nothing, and a mark just
//    outside it changes the samples outside only.
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include "veyra/pipeline/ExtGuideUiZero.h"

namespace eg = veyra::extguide;

static void ensure(bool okay, const std::string& error) {
    if (!okay) throw std::runtime_error(error);
}
struct Field {
    uint32_t w, h;
    std::vector<float> motion, depth;
    Field(uint32_t width, uint32_t height) : w(width), h(height), motion(size_t(width) * height * 2), depth(size_t(width) * height) {
        for (size_t i = 0; i < depth.size(); ++i) { motion[2 * i] = 3.5f + float(i % 7); motion[2 * i + 1] = -2.25f - float(i % 5); depth[i] = 0.25f + float(i % 3) * 0.25f; }
    }
    bool still(uint32_t x, uint32_t y) const { const size_t i = size_t(y) * w + x; return motion[2 * i] == 0.0f && motion[2 * i + 1] == 0.0f; }
};

// The band left alone (mode bit 4, band x 10..29, y 5..14): a template, so it builds only where the rule has the band.
template <class Params> constexpr bool hasBand = requires(Params q) { q.bandX; q.bandW; };
template <class Params> static void bandCase(const Params& p, const std::vector<uint8_t>& mask) {
    constexpr uint32_t kSkipBand = 4;                // eg::kUiZeroSkipBand where the tree has it
    const auto apply = [](float* m, float* d, const uint8_t* k, const Params& q) { eg::uiZeroApply(m, d, k, q); };
    const uint32_t W = p.width, H = p.height;
    {
        Params q = p;
        q.mode = eg::kUiZeroMotion | kSkipBand; q.bandX = 10; q.bandY = 5; q.bandW = 20; q.bandH = 10;
        Field f(W, H);
        apply(f.motion.data(), f.depth.data(), mask.data(), q);            // the mark at (20, 10) lies in the band
        for (uint32_t y = 0; y < H; ++y)
            for (uint32_t x = 0; x < W; ++x) ensure(!f.still(x, y), "A mark in the band changed a sample with the band bit");
        std::vector<uint8_t> beside(size_t(W) * H, 0);
        beside[size_t(10) * W + 31] = 255;                                           // a mark at (31, 10), just right of the band
        Field g(W, H);
        apply(g.motion.data(), g.depth.data(), beside.data(), q);
        ensure(g.still(30, 10) && g.still(31, 10) && g.still(33, 12), "A mark outside the band did not change the samples outside it");
        ensure(!g.still(29, 10) && !g.still(28, 9), "A sample in the band was changed with the band bit");
        std::vector<uint8_t> edge(size_t(W) * H, 0);
        edge[size_t(10) * W + 29] = 255;                                             // a mark at (29, 10), in the band at its edge
        Field e(W, H);
        apply(e.motion.data(), e.depth.data(), edge.data(), q);
        ensure(!e.still(30, 10) && !e.still(31, 10), "A mark in the band reached samples outside it with the band bit");
        Field h(W, H);
        q.mode = eg::kUiZeroMotion;
        apply(h.motion.data(), h.depth.data(), beside.data(), q);
        ensure(h.still(29, 10), "Without the band bit the band is not left alone");
    }
}

int main() try {
    // A 64 x 32 source picture, the whole picture as the box, one marked pixel at (20, 10).
    const uint32_t W = 64, H = 32;
    std::vector<uint8_t> mask(size_t(W) * H, 0);
    mask[size_t(10) * W + 20] = 255;
    eg::UiZeroParams p;
    p.width = W; p.height = H; p.maskW = W; p.maskH = H; p.srcW = W; p.srcH = H;
    {
        Field f(W, H);
        const Field before = f;
        p.mode = eg::kUiZeroMotion;
        eg::uiZeroApply(f.motion.data(), f.depth.data(), mask.data(), p);
        for (uint32_t y = 0; y < H; ++y)
            for (uint32_t x = 0; x < W; ++x) {
                const size_t i = size_t(y) * W + x;
                const bool close = (x >= 18 && x <= 22 && y >= 8 && y <= 12);   // within 2 source pixels across and down
                if (close) ensure(f.still(x, y), "A sample within 2 pixels of a mark kept its motion at " + std::to_string(x) + "," + std::to_string(y));
                else ensure(f.motion[2 * i] == before.motion[2 * i] && f.motion[2 * i + 1] == before.motion[2 * i + 1], "An unmarked sample's motion changed");
                ensure(f.depth[i] == before.depth[i], "The depth changed without the depth bit");
            }
        ensure(!f.still(23, 10) && !f.still(20, 13) && !f.still(17, 7), "A sample 3 pixels from a mark was changed");
    }
    {
        Field f(W, H);
        const Field before = f;
        p.mode = eg::kUiZeroMotion | eg::kUiZeroDepth;
        eg::uiZeroApply(f.motion.data(), f.depth.data(), mask.data(), p);
        ensure(f.still(20, 10) && f.depth[size_t(10) * W + 20] == 0.0f && f.depth[size_t(12) * W + 22] == 0.0f, "Marked: not motion 0 and the nearest depth");
        ensure(f.depth[size_t(10) * W + 23] == before.depth[size_t(10) * W + 23], "An unmarked sample's depth changed");
    }
    // The mask covers only a box: 16 x 8 at (40, 20) of the picture, its pixel (2, 3) marked = picture pixel (42, 23).
    {
        std::vector<uint8_t> box(size_t(16) * 8, 0);
        box[size_t(3) * 16 + 2] = 255;
        eg::UiZeroParams q = p;
        q.mode = eg::kUiZeroMotion; q.maskW = 16; q.maskH = 8; q.boxX = 40; q.boxY = 20; q.radius = 0;
        Field f(W, H);
        eg::uiZeroApply(f.motion.data(), f.depth.data(), box.data(), q);
        for (uint32_t y = 0; y < H; ++y)
            for (uint32_t x = 0; x < W; ++x) ensure(f.still(x, y) == (x == 42 && y == 23), "The box offset is not applied at " + std::to_string(x) + "," + std::to_string(y));
    }
    // A motion texture of half the source's size: sample (x, y) stands for source pixel (2x, 2y); reach 1.
    {
        eg::UiZeroParams q = p;
        q.mode = eg::kUiZeroMotion; q.width = W / 2; q.height = H / 2; q.radius = 1;
        Field f(W / 2, H / 2);
        eg::uiZeroApply(f.motion.data(), f.depth.data(), mask.data(), q);
        // source pixels within 1 of (20, 10): x 19..21, y 9..11; samples whose source pixel 2x, 2y falls there: x 10, y 5
        for (uint32_t y = 0; y < H / 2; ++y)
            for (uint32_t x = 0; x < W / 2; ++x) ensure(f.still(x, y) == (x == 10 && y == 5), "Texture and source sizes not matched at " + std::to_string(x) + "," + std::to_string(y));
    }
    // No mask for the picture: nothing changes, whatever the mode.
    {
        Field f(W, H);
        const Field before = f;
        p.mode = eg::kUiZeroMotion | eg::kUiZeroDepth;
        eg::uiZeroApply(f.motion.data(), f.depth.data(), nullptr, p);
        ensure(f.motion == before.motion && f.depth == before.depth, "Changed without a mask");
    }
    // The band left alone, where the tree has the band bit.
    if constexpr (hasBand<eg::UiZeroParams>) bandCase(p, mask);
    std::cout << "ui zero test: PASS (marked samples get motion 0 and, with the depth bit, the nearest depth; unmarked ones keep "
                 "theirs; reach 2 pixels; box offset and texture size applied; nothing without a mask; the band left alone with its bit)\n";
    return 0;
} catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
