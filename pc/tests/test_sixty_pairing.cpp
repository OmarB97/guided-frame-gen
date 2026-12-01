/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
#include <array>
#include <cassert>
#include <cstdio>
#include <memory>
#include "veyra/pipeline/ExtGuideDecider.h"

using veyra::extguide::Guidance;
using veyra::extguide::Pairing;

int main() {
    auto a = std::make_shared<Guidance>();
    auto b = std::make_shared<Guidance>();
    Pairing p;

    for (int configured = 1; configured <= 4; ++configured) {
        p.offset = configured;
        for (uint8_t lead : std::array<uint8_t, 3>{0, 2, 3}) {
            p.reset();
            p.onData(a, lead);
            assert(!p.onPicture(true, nullptr)); // Legacy data before the first picture has no anchor.
            p.onData(b, lead);
            for (int i = 1; i < configured; ++i) assert(!p.onPicture(true, nullptr));
            assert(p.effectiveOffset() == configured);
            assert(p.onPicture(true, nullptr) == b);
            assert(!p.onPicture(true, nullptr));
        }
        p.reset();
        p.onData(a, 1);
        assert(p.effectiveOffset() == 1);
        assert(p.onPicture(true, nullptr) == a);
        p.onData(b, 1);
        assert(!p.onPicture(false, nullptr)); // A repeat does not consume the pending sample.
        assert(p.onPicture(true, nullptr) == b);
        assert(!p.onPicture(true, nullptr));
    }

    p.offset = 3;
    p.reset();
    p.onPicture(true, nullptr);
    p.onData(a, 2);
    p.onPicture(true, nullptr);
    p.onData(b, 1); // A format switch invalidates prior pending data.
    assert(p.onPicture(true, nullptr) == b);
    assert(!p.onPicture(true, nullptr));
    p.onData(b, 1);
    p.onData(a, 2);
    assert(!p.onPicture(true, nullptr));
    assert(!p.onPicture(true, nullptr));
    assert(p.onPicture(true, nullptr) == a);
    p.onData(b, 1);
    p.reset();
    assert(p.effectiveOffset() == 3);
    assert(!p.onPicture(true, nullptr));
    std::puts("60 Hz pairing passed for all four header values and configured offsets 1 through 4.");
}
