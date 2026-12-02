/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// Thin objects keep their motion and depth (ExtGuideThin.h, the CPU copy of the rule in ExtGuideSecondSlotFinalize.hlsl).
//
// The game's motion and depth are one hard sample per pixel. A thin object in the picture is soft, and up to a quarter
// of the samples of a one-pixel-wide object miss it; picture pixels that show the object but carry the far depth and
// the background's motion are left behind in the in-between pictures. The rule has a mode number: bit 0 closes gaps
// (a sample with a nearer sample on both sides of it takes the motion and depth of the nearer one), bits 1-3 let a
// far-plane ("sky") sample take the motion of the closest sample with depth within a reach, bit 4 gives it that
// sample's depth too.
//
// The pictures are made here, no files: a bar one sample wide (depth code 180, moving fast) on the far plane or on a
// far wall, solid blocks, and slits between them. Checked:
//  - mode 0 changes nothing, and no mode changes a picture that is all sky or all one depth;
//  - a bar with every fourth sample missing is whole after bit 0, in all four directions, on sky and on a far wall,
//    and nothing else changes; the picture's border is never read across;
//  - a solid edge, a stair-step edge and a bar two samples wide are not grown by bit 0;
//  - a slit two samples wide stays open; a slit one sample wide is closed (the rule cannot tell it from a missed
//    sample, which is its known cost);
//  - neighbours nearer by exactly 2 depth codes close nothing, by 3 they do; with two pairs the one whose farther
//    sample is nearest wins, and the sample copies the nearer one of that pair;
//  - sky beside a moving bar takes the bar's motion within 1, 2 and 4 samples and not beyond; by speed the reach grows
//    with the bar's motion against the sky's, and a bar moving with the sky reaches one sample; between two bars the
//    nearer depth wins; the depth stays at the far plane unless bit 4 is set, then it follows;
//  - the reach of sky reach 1, 2, 3 is a disc: a single sample with depth is taken from every place within 1, 2, 4
//    samples (above, below, diagonal) and from none just outside; of two equally close, equally near samples the
//    first in row order wins (the upper row, then the left one);
//  - a far wall beside a bar is untouched by every sky reach; with gap closing on, the closed samples keep what gap
//    closing gave them, and the sky reach still reads only decoded samples (sky beside a closed sample is reached from
//    the decoded bar samples around it, not from the closed one);
//  - sky reach 5 zeroes exactly the sky samples the near-sky rule of 30 Nov would zero, and nothing else.
#include <cmath>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include "veyra/pipeline/ExtGuideThin.h"

namespace thin = veyra::extguide::thin;
static const int width = 64, height = 48;
static const uint8_t barDepth = 180;
static const float barX = -44.0f, barY = 3.0f;     // the bar's motion
static const float skyX = 2.0f, skyY = 0.5f;       // the background's motion
static const unsigned gapClosing = 1, depthToo = 16;
static unsigned reach(unsigned value) { return value << 1; }

static void ensure(bool okay, const std::string& error) {
    if (!okay) throw std::runtime_error(error);
}

struct Picture {
    int w, h;
    std::vector<float> mx, my;
    std::vector<uint8_t> depth;
    Picture(uint8_t z, float x, float y, int w = width, int h = height)
        : w(w), h(h), mx(size_t(w) * h, x), my(size_t(w) * h, y), depth(size_t(w) * h, z) {}
    size_t at(int x, int y) const { return size_t(y) * w + x; }
    void put(int x, int y, uint8_t z, float vx, float vy) { depth[at(x, y)] = z; mx[at(x, y)] = vx; my[at(x, y)] = vy; }
    void bar(int x, int y) { put(x, y, barDepth, barX, barY); }
    void block(int x0, int y0, int x1, int y1, uint8_t z) {
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) put(x, y, z, barX, barY);
    }
    bool is(int x, int y, uint8_t z, float vx, float vy) const { return depth[at(x, y)] == z && mx[at(x, y)] == vx && my[at(x, y)] == vy; }
    bool isBar(int x, int y) const { return is(x, y, barDepth, barX, barY); }
    bool same(int x, int y, const Picture& o) const { return is(x, y, o.depth[at(x, y)], o.mx[at(x, y)], o.my[at(x, y)]); }
};
static Picture run(const Picture& in, unsigned mode) {
    Picture out(0, 0.0f, 0.0f, in.w, in.h);
    thin::resolve(thin::Field{in.mx.data(), in.my.data(), in.depth.data(), in.w, in.h}, mode, out.mx.data(), out.my.data(), out.depth.data());
    return out;
}
static size_t changed(const Picture& a, const Picture& b) {
    size_t n = 0;
    for (int y = 0; y < a.h; ++y)
        for (int x = 0; x < a.w; ++x) n += !a.same(x, y, b);
    return n;
}
static uint32_t hash(uint32_t a, uint32_t b) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12;
    return h;
}

// A bar one sample wide through (20, 4) in direction (dx, dy), `length` samples long, every fourth sample missing.
static Picture brokenBar(uint8_t wall, int dx, int dy, int length, bool whole = false) {
    Picture p(wall, skyX, skyY);
    for (int i = 0; i < length; ++i)
        if (whole || i % 4 != 1) p.bar(20 + dx * i, 4 + dy * i);
    return p;
}

// The near-sky rule as the patch of 30 Nov wrote it, for the far-plane sample at (x, y).
static bool nearSkyRule(const Picture& p, int x, int y) {
    const float mx = p.mx[p.at(x, y)], my = p.my[p.at(x, y)];
    const float radius = std::fmin(std::fmax(0.75f * std::sqrt(mx * mx + my * my), 2.0f), 96.0f);
    const int dir[8][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
    for (int ring = 1; ring <= 3; ++ring)
        for (int k = 0; k < 8; ++k) {
            const float offset = radius * float(ring) / 3.0f * (k >= 4 ? 0.70710678f : 1.0f);
            const float qx = std::fmin(std::fmax(std::nearbyint(float(x) + float(dir[k][0]) * offset), 0.0f), float(p.w - 1));
            const float qy = std::fmin(std::fmax(std::nearbyint(float(y) + float(dir[k][1]) * offset), 0.0f), float(p.h - 1));
            if (p.depth[p.at(int(qx), int(qy))] >= 128) return true;
        }
    return false;
}

int main() try {
    // Mode 0 changes nothing: a busy picture of random depths and motions.
    {
        Picture busy(0, 0.0f, 0.0f);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                const uint32_t h = hash(uint32_t(x), uint32_t(y));
                busy.put(x, y, h % 3 ? uint8_t(h >> 8) : uint8_t(0), float(int(h >> 16 & 255) - 128) * 0.25f, float(int(h >> 24) - 128) * 0.125f);
            }
        ensure(changed(run(busy, 0), busy) == 0, "Mode 0 changed a sample");
        ensure(changed(run(busy, gapClosing), busy) != 0, "The busy picture has nothing for gap closing to do");
        // No mode changes a picture that is all sky or all one depth.
        const Picture sky(0, skyX, skyY), wall(90, skyX, skyY);
        for (unsigned mode = 0; mode <= thin::kModeMax; ++mode)
            ensure(changed(run(sky, mode), sky) == 0 && changed(run(wall, mode), wall) == 0,
                   "Mode " + std::to_string(mode) + " changed a flat picture");
    }
    // A bar with every fourth sample missing is whole after bit 0, and nothing else changes.
    const int directions[4][2] = {{0, 1}, {1, 0}, {1, 1}, {-1, 1}};
    for (uint8_t wall : {uint8_t(0), uint8_t(10)})
        for (const auto& d : directions) {
            const int length = d[0] < 0 ? 17 : 40;   // the last sample of the bar is never a missing one
            const Picture broken = brokenBar(wall, d[0], d[1], length), whole = brokenBar(wall, d[0], d[1], length, true);
            ensure(changed(broken, whole) == size_t(length) / 4, "The test bar is not missing every fourth sample");
            ensure(changed(run(broken, gapClosing), whole) == 0,
                   "Bar in direction " + std::to_string(d[0]) + "," + std::to_string(d[1]) + " on depth " + std::to_string(wall) + " is not whole after gap closing");
            ensure(changed(run(whole, gapClosing), whole) == 0, "Gap closing changed a whole bar or grew its ends");
        }
    // The picture's border: a bar along the top row closes; a missing sample in the top row of an upright bar has no
    // sample above it and stays; corners do not read outside.
    {
        Picture top(0, skyX, skyY), topWhole(0, skyX, skyY), upright(0, skyX, skyY), corners(0, skyX, skyY);
        for (int x = 0; x < width; ++x) {
            topWhole.bar(x, 0);
            if (x % 4 != 1) top.bar(x, 0);
        }
        ensure(changed(run(top, gapClosing), topWhole) == 0, "A bar along the top row is not whole after gap closing");
        for (int y = 1; y < height; ++y) upright.bar(30, y);
        ensure(changed(run(upright, gapClosing), upright) == 0, "A sample on the border was closed without a sample on both sides");
        corners.bar(1, 0); corners.bar(0, 1); corners.bar(width - 2, height - 1); corners.bar(width - 1, height - 2);
        ensure(changed(run(corners, gapClosing), corners) == 0, "A corner sample was closed");
    }
    // Solid shapes are not grown: an upright edge, a stair-step edge, a bar two samples wide.
    {
        Picture edge(0, skyX, skyY), stairs(0, skyX, skyY), wide(0, skyX, skyY);
        edge.block(0, 0, 30, height, 150);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                if (x < y) stairs.put(x, y, 150, barX, barY);
                if (x == 20 || x == 21) wide.bar(x, y);
            }
        ensure(changed(run(edge, gapClosing), edge) == 0, "Gap closing grew a solid edge");
        ensure(changed(run(stairs, gapClosing), stairs) == 0, "Gap closing grew a stair-step edge");
        ensure(changed(run(wide, gapClosing), wide) == 0, "Gap closing grew a bar two samples wide");
    }
    // A slit two samples wide stays open; one sample wide it is closed (the known cost of the rule).
    {
        Picture two(0, skyX, skyY), one(0, skyX, skyY);
        two.block(0, 0, 30, height, 150); two.block(32, 0, width, height, 150);
        one.block(0, 0, 30, height, 150); one.block(31, 0, width, height, 150);
        ensure(changed(run(two, gapClosing), two) == 0, "A gap two samples wide was closed");
        const Picture closed = run(one, gapClosing);
        ensure(changed(closed, one) == size_t(height), "A slit one sample wide: expected every sample of it closed");
        for (int y = 0; y < height; ++y) ensure(closed.is(30, y, 150, barX, barY), "A closed slit sample did not take its neighbour's motion and depth");
    }
    // The step: nearer by exactly 2 depth codes closes nothing, by 3 it does, and both sides must be.
    {
        Picture p(10, skyX, skyY);
        p.put(19, 20, 12, 1.0f, 1.0f); p.put(21, 20, 12, 1.0f, 1.0f);
        ensure(changed(run(p, gapClosing), p) == 0, "Neighbours nearer by 2 depth codes closed a sample");
        p.put(19, 20, 13, 1.0f, 1.0f);
        ensure(changed(run(p, gapClosing), p) == 0, "One neighbour nearer by 3 and one by 2 closed a sample");
        p.put(21, 20, 13, 5.0f, 6.0f);
        const Picture q = run(p, gapClosing);
        // Equal depths on both sides: the first of the pair (left) is copied.
        ensure(changed(q, p) == 1 && q.is(20, 20, 13, 1.0f, 1.0f), "Neighbours nearer by 3 depth codes did not close the sample from the left one");
    }
    // Two pairs: left-right 100 and 100, up-down 200 and 120. Up-down wins (its farther sample, 120, is nearer than
    // 100) and the sample copies the nearer one of that pair, the one above.
    {
        Picture p(0, skyX, skyY);
        p.put(19, 20, 100, 1.0f, 0.0f); p.put(21, 20, 100, 2.0f, 0.0f); p.put(20, 19, 200, 3.0f, 0.0f); p.put(20, 21, 120, 4.0f, 0.0f);
        ensure(run(p, gapClosing).is(20, 20, 200, 3.0f, 0.0f), "With two pairs the sample did not copy the nearer sample of the better pair");
    }
    // Sky beside an upright bar at x = 20 that moves sideways: the bar's motion within the reach, not beyond.
    {
        const Picture bar = brokenBar(0, 0, 1, 40, true);
        const int row = 24;
        const auto reached = [&](unsigned mode) {   // how far to each side the sky has the bar's motion; -1 = not the same on both sides
            const Picture out = run(bar, mode);
            int n = 0;
            while (n < 19 && out.mx[out.at(21 + n, row)] == barX && out.my[out.at(21 + n, row)] == barY) ++n;
            for (int x = 0; x < width; ++x) {
                const bool taken = x != 20 && std::abs(x - 20) <= n;
                const bool okay = x == 20 ? out.isBar(x, row) :
                                  out.is(x, row, (mode & depthToo) && taken ? barDepth : uint8_t(0), taken ? barX : skyX, taken ? barY : skyY);
                if (!okay) return -1;
            }
            return n;
        };
        ensure(reached(0) == 0, "Sky took the bar's motion with the rule off");
        ensure(reached(gapClosing) == 0, "Gap closing alone gave sky the bar's motion");
        ensure(reached(reach(1)) == 1 && reached(reach(2)) == 2 && reached(reach(3)) == 4, "Sky reach 1, 2, 3 should reach 1, 2 and 4 samples");
        // By speed: the bar moves 44 game-buffer pixels sideways against the sky's 2, so 1 + 0.2 * 46 * 0.75 = 7.9 samples.
        ensure(reached(reach(4)) == 7, "Sky reach by speed should reach 7 samples from a bar moving 46 pixels against the sky, got " + std::to_string(reached(reach(4))));
        // Bit 4: the depth follows (reached() checks it); without it the depth stayed at the far plane.
        for (unsigned value = 1; value <= 4; ++value)
            ensure(reached(reach(value) | depthToo) == reached(reach(value)), "With bit 4 the depth did not follow the motion for sky reach " + std::to_string(value));
        // Sky reach 6 and 7 are not used.
        ensure(changed(run(bar, reach(6) | depthToo), bar) == 0 && changed(run(bar, reach(7) | depthToo), bar) == 0, "Sky reach 6 or 7 changed a sample");
        // A bar that moves with the sky reaches one sample by speed.
        Picture calm(0, skyX, skyY);
        for (int y = 4; y < 44; ++y) calm.put(20, y, barDepth, skyX, skyY);
        const Picture out = run(calm, reach(4) | depthToo);
        ensure(out.depth[out.at(19, row)] == barDepth && out.depth[out.at(21, row)] == barDepth && out.depth[out.at(18, row)] == 0 && out.depth[out.at(22, row)] == 0,
               "A bar moving with the sky should reach one sample by speed");
    }
    // Between two bars at the same distance the nearer depth wins.
    {
        Picture p(0, skyX, skyY);
        for (int y = 4; y < 44; ++y) { p.put(18, y, 100, 7.0f, 7.0f); p.put(22, y, 200, 9.0f, 9.0f); }
        for (unsigned value = 2; value <= 3; ++value)
            ensure(run(p, reach(value) | depthToo).is(20, 24, 200, 9.0f, 9.0f), "Between two bars the sky did not take the nearer one (sky reach " + std::to_string(value) + ")");
    }
    // The reach is a disc, not only sideways. One sample with depth, placed at every offset up to 5 samples from the
    // sky sample at (30, 24): sky reach 1, 2, 3 take it from within 1, 2, 4 samples in every direction (straight above
    // and straight below at the full distance, on a diagonal while inside the disc) and from nowhere just outside
    // (for sky reach 2: 2 below is taken, 1 across and 1 down is taken, 2 across and 1 down is not).
    {
        const int radius[4] = {0, 1, 2, 4};
        for (unsigned value = 1; value <= 3; ++value)
            for (int oy = -5; oy <= 5; ++oy)
                for (int ox = -5; ox <= 5; ++ox) {
                    if (!ox && !oy) continue;
                    Picture p(0, skyX, skyY);
                    p.bar(30 + ox, 24 + oy);
                    const bool inside = ox * ox + oy * oy <= radius[value] * radius[value];
                    const Picture out = run(p, reach(value) | depthToo);
                    ensure(inside ? out.isBar(30, 24) : out.is(30, 24, 0, skyX, skyY),
                           "Sky reach " + std::to_string(value) + ": a sample with depth " + std::to_string(ox) + " across and " + std::to_string(oy) +
                           " down should " + (inside ? "be taken" : "not be taken"));
                }
    }
    // Two samples equally close and equally near, with different motion: the first in row order wins (the upper row
    // first, within a row the left one), wherever it was put into the picture first or second.
    {
        const auto taken = [](int ax, int ay, int bx, int by, unsigned value) {   // the motion the sky sample at (30, 24) takes
            Picture p(0, skyX, skyY);
            p.put(30 + ax, 24 + ay, 150, 11.0f, 0.0f); p.put(30 + bx, 24 + by, 150, 22.0f, 0.0f);
            return run(p, reach(value)).mx[p.at(30, 24)];
        };
        for (unsigned value = 1; value <= 3; ++value) {
            const std::string which = " (sky reach " + std::to_string(value) + ")";
            ensure(taken(-1, 0, 1, 0, value) == 11.0f && taken(1, 0, -1, 0, value) == 22.0f, "Left and right equally close and near: the left one should win" + which);
            ensure(taken(0, -1, 0, 1, value) == 11.0f && taken(0, 1, 0, -1, value) == 22.0f, "Above and below equally close and near: the one above should win" + which);
            ensure(taken(0, -1, -1, 0, value) == 11.0f && taken(1, 0, 0, -1, value) == 22.0f, "Above and beside equally close and near: the one above should win" + which);
            ensure(taken(1, 0, 0, 1, value) == 11.0f && taken(0, 1, -1, 0, value) == 22.0f, "Beside and below equally close and near: the one beside should win" + which);
        }
    }
    // A far wall (depth code 10, not sky) beside a bar is untouched by every sky reach.
    {
        const Picture bar = brokenBar(10, 0, 1, 40, true);
        for (unsigned value = 1; value <= 7; ++value)
            ensure(changed(run(bar, reach(value)), bar) == 0 && changed(run(bar, reach(value) | depthToo), bar) == 0,
                   "Sky reach " + std::to_string(value) + " changed a sample that is not sky");
    }
    // Gap closing and sky reach together: the closed samples have the bar's depth without bit 4 (gap closing gave it).
    // The sky reach reads only decoded samples: beside a decoded bar sample the sky has the bar's motion and stays at
    // the far plane; beside a closed sample it is reached only from the decoded bar samples diagonally next to it, so
    // sky reach 1 (the four direct neighbours) leaves it alone and sky reach 2 takes it.
    {
        const Picture broken = brokenBar(0, 0, 1, 40), one = run(broken, gapClosing | reach(1)), two = run(broken, gapClosing | reach(2));
        for (int y = 4; y < 44; ++y) {
            const bool decoded = broken.isBar(20, y);
            ensure(one.isBar(20, y) && two.isBar(20, y), "Gap closing with sky reach: the bar is not whole in row " + std::to_string(y));
            for (int x : {19, 21}) {
                ensure(decoded ? one.is(x, y, 0, barX, barY) : one.is(x, y, 0, skyX, skyY), "Gap closing with sky reach 1: wrong sky sample in row " + std::to_string(y));
                ensure(two.is(x, y, 0, barX, barY), "Gap closing with sky reach 2: wrong sky sample in row " + std::to_string(y));
            }
            ensure(one.is(18, y, 0, skyX, skyY) && one.is(22, y, 0, skyX, skyY), "Gap closing with sky reach 1 reached two samples in row " + std::to_string(y));
        }
    }
    // Sky reach 5: exactly the sky samples the near-sky rule of 30 Nov zeroes, and nothing else. The sky moves 40
    // pixels; a near block (depth code 200), a farther block (120, just below the rule's 128) and a slim near post.
    {
        Picture p(0, 40.0f, 0.0f);
        p.block(8, 8, 20, 30, 200); p.block(40, 6, 50, 16, 120); p.block(52, 30, 53, 44, 140);
        const Picture out = run(p, reach(5));
        size_t zeroed = 0, kept = 0;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                if (p.depth[p.at(x, y)]) { ensure(out.same(x, y, p), "Sky reach 5 changed a sample that is not sky"); continue; }
                const bool zero = nearSkyRule(p, x, y);
                ensure(zero ? out.is(x, y, 0, 0.0f, 0.0f) : out.same(x, y, p), "Sky reach 5 differs from the near-sky rule at " + std::to_string(x) + "," + std::to_string(y));
                zeroed += zero; kept += !zero;
            }
        ensure(zeroed > 100 && kept > 100, "The near-sky picture should have both zeroed and kept sky");
        ensure(out.is(21, 20, 0, 0.0f, 0.0f) && out.is(45, 3, 0, 40.0f, 0.0f), "Sky beside the near block should be zeroed, sky above the farther block kept");
        ensure(changed(run(p, reach(5) | depthToo), out) == 0, "Bit 4 changed the result of sky reach 5");
    }
    std::cout << "thin objects test: PASS (mode 0 and flat pictures unchanged; broken bars whole after gap closing in four directions on sky "
                 "and on a far wall; solid edges, stair steps, wide bars and a two-sample slit unchanged, a one-sample slit closed; sky reach "
                 "1, 2, 4 and 7 samples (by speed) and not beyond, depth follows only with bit 4; a far wall untouched; sky reach 5 as the "
                 "near-sky rule)\n";
    return 0;
} catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
