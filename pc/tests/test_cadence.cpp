/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
#include <cassert>
#include <cstdio>
#include "veyra/pipeline/ExtGuideCadence.h"
using veyra::extguide::RealFrameCadence;
int main() {
    RealFrameCadence c;
    for (unsigned i=0;i<1000;++i) assert(c.onPicture(i*2)==2);
    c.reset();
    for (unsigned i=0;i<4;++i) c.onPicture(i*3);
    assert(c.refreshes()==3);
    // Missing capture/game pictures and a freeze cannot double the rate period.
    assert(c.onPicture(15)==3); assert(c.onPicture(18)==3);
    assert(c.onPicture(120)==3); assert(c.onPicture(123)==3);
    // A single 4-refresh hold does not turn 40 FPS into 30 FPS.
    assert(c.onPicture(127)==3); assert(c.onPicture(130)==3);
    // Explicit 120/30 can be learned after a genuine cadence change.
    c.onPicture(134); c.onPicture(138); c.onPicture(142);
    assert(c.refreshes()==4);
    // A new source epoch discards learned history.
    assert(c.onPicture(0)==2);
    // A matching profile supplies 3 immediately, before learning any rhythm.
    c.configure(3);
    for(unsigned i=0;i<10000;++i) assert(c.onPicture(i*3)==3);
    assert(c.onPicture(60000)==3);
    c.configure(0); assert(c.refreshes()==2);
    c.configure(99); assert(c.refreshes()==2);
    c.configure(4); assert(c.onPicture(0)==4);
    puts("PASS: real-frame periods 2/3/4, late frames, reset and explicit profile");
}
