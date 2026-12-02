/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// Screen text is found with the game's own motion (ExtGuideUiMask.h).
//
// Frame generation moves everything with the motion of the scene, so subtitles drawn over a moving road get damaged
// in the in-between pictures unless the app knows which pixels are text. The rule: a pixel is text when it did not
// change from one game picture to the next although the game says the scene under it moved, and the previous
// picture moved along the game's motion would have changed it. The marks are kept while the pixel stays the same.
//
// The pictures are made here, 1920 x 1080 P010, no files: a textured road that moves down 6 pixels a picture, the game's
// motion for it (current -> previous, in pixels of 2560 x 1440 game buffers, as the 40 fps mode sends it) and three
// lines of bright text strokes, 3 pixels thick, in the subtitle box. A little noise, different in every picture, lies
// over everything. A stroke along the motion would hide itself (moved by the motion, a stroke pixel lands on the same
// stroke), so the strokes here lie across it. Checked:
//  - from the second picture on nearly all text pixels are marked, and hardly any road pixel away from the text;
//  - pictures without game data (lost or paused) keep the marks on text that stays;
//  - when the text goes away its marks go with the same picture;
//  - every neighbour of a marked text pixel is marked too (the mask is grown by one pixel);
//  - a picture at rest (all motion zero) marks nothing new, and the marks on standing text last exactly 19 such
//    pictures: a counted seed sets the count to 20, each picture at rest lowers it by one, the 20th clears it;
//  - a still picture whose game motion is 1.5 pixels everywhere marks nothing (the least motion is 2 pixels);
//  - on a flat road the text is still found, and so is a copy of it at the road pixels whose motion points at the text:
//    such a pixel did not change either, and the previous picture moved along the motion shows the text there. Nothing
//    else is marked. (The rule as it stands cannot tell the two apart; the copy lies one motion step from the text.)
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include "veyra/pipeline/ExtGuideUiMask.h"

namespace eg = veyra::extguide;
static const uint32_t width = 1920, height = 1080;
static const uint32_t boxX = 360, boxY = 837, boxW = 1200, boxH = 200;
static const int step = 6;                   // the road moves down this many 1080p pixels a picture
static const uint16_t textLevel = 940, flatRoad = 500;

static void ensure(bool okay, const std::string& error) {
    if (!okay) throw std::runtime_error(error);
}
static uint32_t hash(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u ^ (c + 0x1234567u) * 0xC2B2AE3Du;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h;
}
// The text: three lines of strokes 3 pixels thick and 18 to 60 long, 12 lines apart, well inside the box.
static bool isText(uint32_t x, uint32_t y) {
    for (uint32_t line = 0; line < 3; ++line) {
        const uint32_t top = 900 + 12 * line;
        if (y < top || y >= top + 3) continue;
        for (uint32_t stroke = 0; stroke < 14; ++stroke) {
            const uint32_t left = 520 + 64 * stroke + 7 * line, length = 18 + hash(stroke, line, 1) % 43;
            if (x >= left && x < left + length) return true;
        }
    }
    return false;
}
// Picture `t` of a road moving down `step` pixels a picture (flat: no texture), with or without the text.
static std::vector<uint16_t> picture(int t, bool text, bool flat, int moved) {
    std::vector<uint16_t> p(size_t(width) * height);
    for (uint32_t y = 0; y < height; ++y)
        for (uint32_t x = 0; x < width; ++x) {
            const int worldY = int(y) - moved;   // the road's own row now under this pixel
            int v = flat ? flatRoad : 300 + int(x % 97) + int(hash(x, uint32_t(worldY + 100000), 7) % 200);
            if (text && isText(x, y)) v = textLevel;
            v += int(hash(x, y, uint32_t(t) + 1000) % 5) - 2;   // noise: -2..2, new in every picture
            p[size_t(y) * width + x] = uint16_t(v << 6);
        }
    return p;
}
// The game's motion for a road moving down `dy` 1080p pixels: a point now at y was at y - dy (current -> previous),
// -dy x 1440 / 1080 in game-buffer pixels. fp16 bits: -8.0 = 0xC800, 0 = 0.
static std::shared_ptr<eg::Guidance> motion(bool moving) {
    auto g = std::make_shared<eg::Guidance>();
    g->w = width / 2; g->h = height / 2; g->inW = 2560; g->inH = 1440;
    g->mv.assign(size_t(g->w) * g->h, moving ? (0xC800u << 16) : 0u);
    g->depth.assign(g->mv.size(), 0.5f);
    return g;
}

struct Count { uint32_t text = 0, textMarked = 0, far = 0, farMarked = 0, near = 0, nearMarked = 0; };
// Text pixels; the 1-pixel rim the mask grows by; everything farther from the text.
static Count count(const eg::UiMask& m) {
    Count c;
    for (uint32_t r = 0; r < m.h; ++r)
        for (uint32_t col = 0; col < m.w; ++col) {
            const uint32_t x = m.x + col, y = m.y + r;
            const bool on = m.on[size_t(r) * m.w + col] != 0;
            bool rim = false;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) rim = rim || isText(uint32_t(int(x) + dx), uint32_t(int(y) + dy));
            if (isText(x, y)) { ++c.text; c.textMarked += on; }
            else if (rim) { ++c.near; c.nearMarked += on; }
            else { ++c.far; c.farMarked += on; }
        }
    return c;
}
static std::shared_ptr<const eg::UiMask> feed(eg::UiMaskFinder& finder, const std::vector<uint16_t>& p, const eg::Guidance* g) {
    auto m = finder.onPicture(p.data(), width * 2, g);
    ensure(m && m->x == boxX && m->y == boxY && m->w == boxW && m->h == boxH && m->on.size() == size_t(boxW) * boxH, "Mask box differs from the one configured");
    return m;
}

int main() try {
    for (uint32_t h = 0; h < 65536; ++h) {   // the fp16 decoder against the receiver's own
        const float a = eg::UiMaskFinder::halfToFloat(uint16_t(h)), b = eg::Tables::toFloat(uint16_t(h));
        ensure((std::isnan(a) && std::isnan(b)) || a == b, "fp16 decode differs at " + std::to_string(h));
    }
    ensure(eg::UiMaskFinder::halfToFloat(0xC800) == -8.0f, "fp16 -8 misread");
    const auto moving = motion(true), atRest = motion(false);
    eg::UiMaskFinder finder;
    finder.configure(width, height, boxX, boxY, boxW, boxH);
    // Eight pictures of the drive with text.
    double worstText = 1, worstFar = 0;
    for (int t = 0; t < 8; ++t) {
        const auto m = feed(finder, picture(t, true, false, step * t), moving.get());
        const Count c = count(*m);
        ensure(c.text > 2000 && c.far > 200000, "Test text not where expected");
        if (t == 0) { ensure(c.textMarked + c.nearMarked + c.farMarked == 0, "The first picture marked pixels"); continue; }
        const double text = double(c.textMarked) / c.text, far = double(c.farMarked) / c.far;
        worstText = std::min(worstText, text); worstFar = std::max(worstFar, far);
        ensure(text >= 0.95, "Picture " + std::to_string(t) + ": text marked " + std::to_string(100 * text) + " %");
        ensure(far < 0.005, "Picture " + std::to_string(t) + ": road marked " + std::to_string(100 * far) + " %");
        // The 1-pixel grow: every neighbour of a text pixel inside the box is marked.
        for (uint32_t r = 0; r < m->h; ++r)
            for (uint32_t col = 0; col < m->w; ++col) {
                if (!isText(m->x + col, m->y + r)) continue;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int rr = int(r) + dy, cc = int(col) + dx;
                        if (rr < 0 || cc < 0 || rr >= int(m->h) || cc >= int(m->w)) continue;
                        ensure(m->on[size_t(rr) * m->w + size_t(cc)] != 0, "Picture " + std::to_string(t) + ": a neighbour of a text pixel is not marked");
                    }
            }
    }
    // More pictures without game data than a mark lasts: the road goes on moving, the text stays and keeps its marks.
    const int paused = 10 + eg::kUiHold + 5;
    for (int t = 8; t < paused; ++t) {
        const Count c = count(*feed(finder, picture(t, true, false, step * t), nullptr));
        ensure(double(c.textMarked) / c.text >= 0.95, "Marks on still text lost without game data");
        ensure(double(c.farMarked) / c.far < 0.005, "Road marked without game data");
    }
    // The text goes away: its marks go with this picture.
    {
        const Count c = count(*feed(finder, picture(paused, false, false, step * paused), moving.get()));
        ensure(c.textMarked == 0, "Marks left where the text went away: " + std::to_string(c.textMarked));
        ensure(double(c.farMarked) / c.far < 0.005, "Road marked after the text went away");
    }
    // A picture at rest: all motion zero, nothing moves. From a fresh start nothing is marked ...
    finder.reset();
    for (int t = 0; t < 4; ++t) {
        const auto m = feed(finder, picture(20 + t, true, false, 0), atRest.get());
        ensure(finder.marked() == 0 && std::count(m->on.begin(), m->on.end(), 255) == 0, "Marks made on a picture at rest");
    }
    // ... and after a drive the marks only wear down, none is added.
    finder.reset();
    std::shared_ptr<const eg::UiMask> last;
    for (int t = 0; t < 4; ++t) last = feed(finder, picture(30 + t, true, false, step * t), moving.get());
    for (int t = 4; t < 8; ++t) {
        const auto m = feed(finder, picture(30 + t, true, false, step * 3), atRest.get());
        for (size_t i = 0; i < m->on.size(); ++i) ensure(!m->on[i] || last->on[i], "A picture at rest added a mark");
        last = m;
    }
    // The memory: standing text, game data present, the picture at rest after a drive. The marks are there after 19
    // pictures at rest and gone with the 20th.
    finder.reset();
    for (int t = 0; t < 4; ++t) feed(finder, picture(50 + t, true, false, step * t), moving.get());
    for (int k = 1; k <= 20; ++k) {
        const Count c = count(*feed(finder, picture(54 + k, true, false, step * 3), atRest.get()));
        if (k < 20) ensure(c.textMarked == c.text, "Marks on standing text gone after " + std::to_string(k) + " pictures at rest");
        else ensure(c.textMarked + c.nearMarked + c.farMarked == 0, "Marks left after 20 pictures at rest");
    }
    // The least motion: a still textured picture whose game motion is 1.5 pixels everywhere (2 pixels of the 1440-line game
    // buffers, fp16 0x4000) marks nothing, although the picture moved along it would differ nearly everywhere.
    {
        auto slow = motion(false);
        slow->mv.assign(slow->mv.size(), 0x4000u << 16);
        ensure(eg::UiMaskFinder::halfToFloat(0x4000) == 2.0f, "fp16 2 misread");
        finder.reset();
        for (int t = 0; t < 4; ++t) {
            feed(finder, picture(80 + t, false, false, 0), slow.get());
            ensure(finder.marked() == 0 && finder.seeds() == 0, "A still picture under 1.5 pixels of game motion was marked");
        }
    }
    // A flat road: the text and its copy one motion step below it (the motion points up, to where the road came from),
    // each with the 1-pixel rim, and nothing else.
    finder.reset();
    uint32_t flatText = 0, flatCopy = 0;
    for (int t = 0; t < 8; ++t) {
        const auto m = feed(finder, picture(40 + t, true, true, step * t), moving.get());
        uint32_t text = 0, copy = 0, elsewhere = 0;
        for (uint32_t r = 0; r < m->h; ++r)
            for (uint32_t col = 0; col < m->w; ++col) {
                if (!m->on[size_t(r) * m->w + col]) continue;
                const int x = int(m->x + col), y = int(m->y + r);
                bool nearText = false, nearCopy = false;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        nearText = nearText || isText(uint32_t(x + dx), uint32_t(y + dy));
                        nearCopy = nearCopy || isText(uint32_t(x + dx), uint32_t(y + dy - step));
                    }
                text += isText(uint32_t(x), uint32_t(y));
                copy += !nearText && nearCopy;
                elsewhere += !nearText && !nearCopy;
            }
        ensure(elsewhere == 0, "Flat road picture " + std::to_string(t) + ": " + std::to_string(elsewhere) + " pixels marked away from the text and its copy");
        if (t) flatText = std::max(flatText, text), flatCopy = std::max(flatCopy, copy);
    }
    std::cout << "ui mask test: PASS (text marked from the second picture: at least " << 100 * worstText << " %, road away from it at most "
              << 100 * worstFar << " %; marks kept without game data, gone with the text, none added at rest; flat road: "
              << flatText << " text pixels and a copy of " << flatCopy << " pixels one motion step away, nothing else)\n";
    return 0;
} catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
