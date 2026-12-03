/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
// The screen-text finder runs on a thread of its own (ExtGuideUiMaskWorker.h), so the capture callback never waits for it.
//
// The callback hands each game picture over and takes, without waiting, the mask the finder made of the picture before:
// picture N gets the mask of picture N-1 if it is finished, else none. Never an older mask, never one from before a
// reset, and a finder that falls behind skips a picture and starts a new run instead of making the callback wait.
// The pictures are made here, no files: a textured road moving down 6 pixels a picture under a few bright strokes of
// text, with the game's motion for it. Checked:
//  (a) waiting for the finder after every picture, each picture gets exactly (bit for bit) what a plain finder makes of
//      the picture before it, including a paused picture handed over without data; the first gets none;
//  (b) when the picture before is not finished yet, none (counted late), never the older mask that is ready;
//  (c) after a reset nothing found before it is handed out; the next run starts like a fresh finder;
//  (d) with two pictures waiting the next one is skipped, the finder starts over, and the run after it matches a
//      fresh finder;
//  (e) the worker stops and joins with work still waiting;
//  (f) many pictures with random resets and new boxes, the worker held and let go at random: no hang, and every mask
//      handed out has the box in use (run once with -fsanitize=thread as well);
//  (g) the worker makes the luma copies when it takes a new size, so the callback never allocates: a picture handed over
//      before that is not taken (counted as skipped), the next one after it is;
//  (h) configured for the strict plane, the masks handed out carry it, the same as a plain finder's with the app's edge
//      rule (the pictures carry a still, grained patch the rule keeps out), and its marked pixels come with them.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include "veyra/pipeline/ExtGuideUiMaskWorker.h"

namespace eg = veyra::extguide;

static void ensure(bool okay, const std::string& error) {
    if (!okay) throw std::runtime_error(error);
}
static uint32_t hash(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u ^ (c + 0x1234567u) * 0xC2B2AE3Du;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h;
}
// Strokes 3 pixels tall across the motion: one line low in the picture, one near the top left corner.
static bool isText(uint32_t w, uint32_t h, uint32_t x, uint32_t y) {
    const uint32_t rows[2] = {h * 85 / 100, 12};
    for (uint32_t line = 0; line < 2; ++line) {
        if (y < rows[line] || y >= rows[line] + 3) continue;
        for (uint32_t stroke = 0; stroke < 6; ++stroke) {
            const uint32_t left = (line ? 10 : w / 4) + stroke * (w / 12), length = 8 + hash(stroke, line, 1) % 12;
            if (x >= left && x < left + length) return true;
        }
    }
    return false;
}
// Picture `t` (P010 luma) of the road moved down `moved` pixels, with the text.
static std::vector<uint16_t> picture(uint32_t w, uint32_t h, int t, int moved) {
    std::vector<uint16_t> p(size_t(w) * h);
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) {
            int v = 300 + int(x % 97) + int(hash(x, uint32_t(int(y) - moved + 100000), 7) % 200);
            if (isText(w, h, x, y)) v = 940;
            v += int(hash(x, y, uint32_t(t) + 1000) % 5) - 2;
            p[size_t(y) * w + x] = uint16_t(v << 6);
        }
    return p;
}
// The game's motion for the road (current -> previous, here in source pixels: in = the picture's own size): -6 = 0xC600.
static std::shared_ptr<const eg::Guidance> motion(uint32_t w, uint32_t h) {
    auto g = std::make_shared<eg::Guidance>();
    g->w = w / 2; g->h = h / 2; g->inW = w; g->inH = h;
    g->mv.assign(size_t(g->w) * g->h, 0xC600u << 16);
    g->depth.assign(g->mv.size(), 0.5f);
    return g;
}
static bool same(const std::shared_ptr<const eg::UiMask>& a, const std::shared_ptr<const eg::UiMask>& b) {
    if (!a || !b) return !a && !b;
    return a->x == b->x && a->y == b->y && a->w == b->w && a->h == b->h && a->on == b->on;
}
static uint32_t marks(const std::shared_ptr<const eg::UiMask>& m) {
    uint32_t n = 0;
    if (m) for (const uint8_t b : m->on) n += b != 0;
    return n;
}
// Runs `work`; a hang ends the test as a failure instead of blocking the suite.
static void within(int seconds, const char* what, const std::function<void()>& work) {
    std::atomic<bool> done{false};
    std::thread dog([&] {
        for (int i = 0; i < seconds * 100 && !done.load(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        if (!done.load()) { std::cerr << what << ": did not finish within " << seconds << " s\n"; std::_Exit(1); }
    });
    try { work(); } catch (...) { done = true; dog.join(); throw; }
    done = true;
    dog.join();
}

int main() try {
    const uint32_t W = 1920, H = 1080;
    const auto moving = motion(W, H);
    std::vector<std::vector<uint16_t>> pics;
    for (int t = 0; t < 8; ++t) pics.push_back(picture(W, H, t, 6 * t));
    // The plain finder over the same pictures; picture 5 is handed over without data (a paused game).
    std::vector<std::shared_ptr<const eg::UiMask>> plain;
    {
        eg::UiMaskFinder finder;
        finder.configure(W, H, 0, 0, W, H);
        for (int t = 0; t < 8; ++t) plain.push_back(finder.onPicture(pics[size_t(t)].data(), W * 2, t == 5 ? nullptr : moving.get()));
        ensure(marks(plain[3]) > 500, "The plain finder found no text in the test pictures");
    }
    within(60, "(a) to (d)", [&] {
        // (a) Waiting after every picture: picture k gets the plain finder's mask of picture k-1.
        {
            eg::UiMaskWorker worker;
            worker.configure(W, H, 0, 0, W, H);
            worker.waitIdle();                                // the worker makes the luma copies with the new size
            uint64_t previous = 0;
            for (int t = 0; t < 8; ++t) {
                const auto got = worker.take(previous);
                ensure(t ? same(got, plain[size_t(t) - 1]) : !got, "(a) picture " + std::to_string(t) + " did not get the mask of the picture before");
                previous = worker.picture(uint64_t(t) + 1, pics[size_t(t)].data(), W * 2, t == 5 ? nullptr : moving) ? uint64_t(t) + 1 : 0;
                ensure(previous != 0, "(a) a picture was not handed over");
                worker.waitIdle();
            }
            const auto s = worker.takeStats();
            ensure(s.late == 0 && s.skipped == 0 && s.errors == 0, "(a) counted late, skipped or failed pictures");
        }
        // (b) The picture before not finished: none and late, never the finished older one.
        {
            eg::UiMaskWorker worker;
            worker.configure(W, H, 0, 0, W, H);
            worker.waitIdle();
            ensure(worker.picture(1, pics[0].data(), W * 2, moving), "(b) picture 1");
            worker.waitIdle();
            worker.hold();
            ensure(worker.picture(2, pics[1].data(), W * 2, moving), "(b) picture 2");
            ensure(!worker.take(2), "(b) a mask before picture 2 was finished");
            ensure(!worker.take(1), "(b) the older mask was handed out");
            ensure(worker.takeStats().late == 1, "(b) late not counted once");
            worker.release();
            worker.waitIdle();
            ensure(same(worker.take(2), plain[1]), "(b) the finished mask of picture 2 is wrong");
        }
        // (c) Reset: nothing from before it; the next run starts as a fresh finder.
        {
            eg::UiMaskWorker worker;
            worker.configure(W, H, 0, 0, W, H);
            worker.waitIdle();
            for (uint64_t k = 1; k <= 3; ++k) { worker.picture(k, pics[k - 1].data(), W * 2, moving); worker.waitIdle(); }
            worker.reset();
            ensure(!worker.take(3), "(c) a mask from before the reset");
            worker.hold();
            worker.picture(4, pics[3].data(), W * 2, moving);
            worker.reset();                                   // drops picture 4, which waits
            worker.release();
            worker.waitIdle();
            ensure(!worker.take(4), "(c) a mask of a picture dropped by a reset");
            eg::UiMaskFinder fresh;
            fresh.configure(W, H, 0, 0, W, H);
            for (uint64_t k = 5; k <= 7; ++k) {
                const auto expected = fresh.onPicture(pics[k - 1].data(), W * 2, moving.get());
                worker.picture(k, pics[k - 1].data(), W * 2, moving);
                worker.waitIdle();
                ensure(same(worker.take(k), expected), "(c) the run after a reset differs from a fresh finder at picture " + std::to_string(k));
            }
        }
        // (d) Two pictures waiting: the third is skipped, the finder starts over.
        {
            eg::UiMaskWorker worker;
            worker.configure(W, H, 0, 0, W, H);
            worker.waitIdle();
            worker.hold();
            ensure(worker.picture(1, pics[0].data(), W * 2, moving) && worker.picture(2, pics[1].data(), W * 2, moving), "(d) pictures 1 and 2");
            ensure(!worker.picture(3, pics[2].data(), W * 2, moving), "(d) picture 3 was handed over to a finder two pictures behind");
            ensure(worker.takeStats().skipped == 1, "(d) skipped not counted");
            ensure(!worker.take(2), "(d) a mask from before the skip");
            ensure(worker.picture(4, pics[3].data(), W * 2, moving), "(d) picture 4");
            worker.release();
            worker.waitIdle();
            eg::UiMaskFinder fresh;
            fresh.configure(W, H, 0, 0, W, H);
            ensure(same(worker.take(4), fresh.onPicture(pics[3].data(), W * 2, moving.get())), "(d) the first picture after the skip");
            ensure(worker.picture(5, pics[4].data(), W * 2, moving), "(d) picture 5");
            worker.waitIdle();
            ensure(same(worker.take(5), fresh.onPicture(pics[4].data(), W * 2, moving.get())), "(d) the run after the skip differs from a fresh finder");
        }
    });
    // (g) No luma copy of the configured size yet (the worker has not taken the configure): not handed over.
    within(30, "(g)", [&] {
        eg::UiMaskWorker worker;
        worker.hold();
        worker.configure(W, H, 0, 0, W, H);
        ensure(!worker.picture(1, pics[0].data(), W * 2, moving), "(g) a picture was handed over before the worker made its copies");
        ensure(worker.takeStats().skipped == 1, "(g) not counted as skipped");
        worker.release();
        worker.waitIdle();
        ensure(worker.picture(2, pics[1].data(), W * 2, moving), "(g) the picture after the configure was taken was not handed over");
        worker.waitIdle();
        ensure(worker.take(2) && marks(worker.take(2)) == 0, "(g) the first picture of the run did not give an empty mask");
    });
    // (h) The strict plane carried through, with the band of the subtitle protection as lenient rectangle.
    within(60, "(h)", [&] {
        const eg::UiMaskRect band{W / 4, H * 3 / 4, W / 2, H / 5};
        eg::UiMaskFinder plain;
        plain.configure(W, H, 0, 0, W, H, band, eg::kUiConfirm);
        plain.setStrictPlane(true, eg::kUiStrictEdge, eg::kUiStrictFlat);
        eg::UiMaskWorker worker;
        worker.configure(W, H, 0, 0, W, H, band, eg::kUiConfirm, true);
        worker.waitIdle();
        uint64_t previous = 0;
        std::shared_ptr<const eg::UiMask> before;
        uint32_t beforeStrict = 0, strictSeen = 0;
        // The test pictures with a still, grained patch (12 codes of spread) at x 1600..1639, y 600..629.
        std::vector<std::vector<uint16_t>> grained = pics;
        for (auto& p : grained)
            for (uint32_t y = 600; y < 630; ++y)
                for (uint32_t x = 1600; x < 1640; ++x) p[size_t(y) * W + x] = uint16_t((700u + hash(x, y, 9) % 12) << 6);
        for (int t = 0; t < 8; ++t) {
            uint32_t marked = 0, strict = 0;
            const auto got = worker.take(previous, &marked, &strict);
            if (t) {
                ensure(got && before && got->on == before->on && got->strict == before->strict && !got->strict.empty(), "(h) the strict plane was not carried through at picture " + std::to_string(t));
                ensure(strict == beforeStrict, "(h) the strict plane's marked pixels differ");
                strictSeen += strict;
            }
            before = plain.onPicture(grained[size_t(t)].data(), W * 2, moving.get());
            beforeStrict = plain.strictMarked();
            previous = worker.picture(uint64_t(t) + 1, grained[size_t(t)].data(), W * 2, moving) ? uint64_t(t) + 1 : 0;
            worker.waitIdle();
        }
        ensure(strictSeen > 0, "(h) the strict plane stayed empty on the test drive");
    });
    // (e) Stopping with work waiting (held, and not held).
    within(30, "(e)", [&] {
        {
            eg::UiMaskWorker worker;
            worker.configure(W, H, 0, 0, W, H);
            worker.waitIdle();
            worker.hold();
            worker.picture(1, pics[0].data(), W * 2, moving);
            worker.picture(2, pics[1].data(), W * 2, moving);
        }
        {
            eg::UiMaskWorker worker;
            worker.configure(W, H, 0, 0, W, H);
            for (uint64_t k = 1; k <= 3; ++k) worker.picture(k, pics[k - 1].data(), W * 2, moving);
        }
        { eg::UiMaskWorker unused; }
    });
    // (f) Many small pictures, random resets, new boxes and holds: no hang, every mask of the box in use.
    uint32_t handed = 0, given = 0;
    within(120, "(f)", [&] {
        const uint32_t w = 160, h = 90;
        const auto small = motion(w, h);
        std::vector<std::vector<uint16_t>> smallPics;
        for (int t = 0; t < 16; ++t) smallPics.push_back(picture(w, h, t, 6 * t));
        std::mt19937 random(12345);
        eg::UiMaskWorker worker;
        uint32_t boxW = w, boxH = h;
        worker.configure(w, h, 0, 0, boxW, boxH);
        uint64_t seq = 0, previous = 0;
        bool held = false;
        for (int i = 0; i < 3000; ++i) {
            const uint32_t roll = random() % 100;
            if (roll < 3) { worker.reset(); previous = 0; }
            else if (roll < 5) { boxW = 40 + random() % (w - 40); boxH = 20 + random() % (h - 20); worker.configure(w, h, 0, 0, boxW, boxH); previous = 0; }
            else if (roll < 8) { held ? worker.release() : worker.hold(); held = !held; }
            else if (roll < 10 && !held) worker.waitIdle();
            const auto got = worker.take(previous);
            if (got) { ++given; ensure(got->w == boxW && got->h == boxH, "(f) a mask of another box was handed out"); }
            ++seq;
            previous = worker.picture(seq, smallPics[size_t(seq % 16)].data(), w * 2, seq % 7 ? small : nullptr) ? seq : 0;
            handed += previous != 0;
        }
        if (held) worker.release();
        worker.waitIdle();
    });
    std::cout << "ui mask worker test: PASS (each picture gets the plain finder's mask of the picture before, bit for bit; late, reset, skip, "
              << "stop and buffers behave; the strict plane is carried through; stress: " << handed << " pictures handed over, " << given << " masks handed out, no hang)\n";
    return 0;
} catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
