/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
/* trigger_core.c -- decision rules of the GTA VI unlocker trigger (no system calls; host-tested). */
#include "trigger_core.h"

#include <string.h>

static const char *const GTA_TITLES[] = { "PPSA01547", "PPSA29660", "PPSA38500" };

void trig_init(struct trig_state *s) {
    memset(s, 0, sizeof(*s));
}

enum trig_action trig_step(struct trig_state *s, const struct trig_obs *o) {
    if (s->watch_pid) {
        if (o->gta_pid != s->watch_pid) {
            s->watch_pid = 0;
            return TRIG_WATCH_DONE_GONE;
        }
        if (o->gta_stopped) {
            if (!s->stopped_seen) {
                s->stopped_seen = 1;
                s->stopped_since_ms = o->now_ms;
            } else if (o->now_ms - s->stopped_since_ms >= TRIG_STUCK_MS) {
                s->stopped_seen = 0;
                return TRIG_RESUME_STUCK;
            }
            /* The safety net never ends while the game is paused. */
            return TRIG_NONE;
        }
        s->stopped_seen = 0;
        if (!s->running_seen) {
            s->running_seen = 1;
            return TRIG_GAME_RUNNING_AGAIN;
        }
        if (o->now_ms >= s->watch_until_ms) {
            s->watch_pid = 0;
            return TRIG_WATCH_DONE_TIME;
        }
        return TRIG_NONE;
    }
    if (!o->gta_pid) {
        if (s->last_launch_pid) {
            if (!s->absent_seen) {
                s->absent_seen = 1;
                s->absent_since_ms = o->now_ms;
            } else if (o->now_ms - s->absent_since_ms >= TRIG_GONE_MS) {
                s->last_launch_pid = 0;
                s->absent_seen = 0;
            }
        }
        return TRIG_NONE;
    }
    s->absent_seen = 0;
    if (o->gta_pid != s->last_launch_pid) {
        s->last_launch_pid = o->gta_pid;
        if (o->hfr == TRIG_HFR_UNREADABLE)
            return TRIG_SKIP_SETTING_UNREADABLE;
        if (o->hfr != TRIG_HFR_ON)
            return TRIG_SKIP_120HZ_OFF;
        return o->unlocker_alive ? TRIG_LEAVE_TO_RUNNING_UNLOCKER : TRIG_PAUSE_AND_START;
    }
    return TRIG_NONE;
}

enum trig_hfr trig_hfr_from_read(int rc, int raw) {
    if (rc != 0)
        return TRIG_HFR_UNREADABLE;
    if (raw == TRIG_HFR_RAW_AUTOMATIC)
        return TRIG_HFR_ON;
    if (raw == TRIG_HFR_RAW_OFF)
        return TRIG_HFR_OFF;
    return TRIG_HFR_UNREADABLE;
}

void trig_started(struct trig_state *s, uint32_t gta_pid, int started, unsigned long now_ms) {
    if (!started)
        return;
    s->watch_pid = gta_pid;
    s->watch_until_ms = now_ms + TRIG_WATCH_MS;
    s->stopped_seen = 0;
    s->running_seen = 0;
}

int trig_is_gta_title(const uint8_t *info, size_t len, char out[10]) {
    size_t t, i;
    for (t = 0; t < sizeof(GTA_TITLES) / sizeof(GTA_TITLES[0]); t++) {
        const char *id = GTA_TITLES[t];
        for (i = 0; i + 9 <= len; i++) {
            /* Whole id only: not preceded or followed by another letter or digit. */
            if (memcmp(info + i, id, 9) != 0)
                continue;
            if (i > 0 && ((info[i - 1] >= '0' && info[i - 1] <= '9') ||
                          (info[i - 1] >= 'A' && info[i - 1] <= 'Z')))
                continue;
            if (i + 9 < len && info[i + 9] >= '0' && info[i + 9] <= '9')
                continue;
            memcpy(out, id, 9);
            out[9] = 0;
            return 1;
        }
    }
    out[0] = 0;
    return 0;
}

uint32_t trig_parse_loader_reply(const char *reply) {
    unsigned long v = 0;
    const char *p;
    if (!reply || strncmp(reply, "OK ", 3) != 0)
        return 0;
    p = reply + 3;
    if (*p < '0' || *p > '9')
        return 0;
    while (*p >= '0' && *p <= '9') {
        v = v * 10ul + (unsigned long)(*p - '0');
        if (v > 0x7fffffffu)
            return 0;
        p++;
    }
    if (*p != '\n' && *p != '\r' && *p != 0)
        return 0;
    return v > 1 ? (uint32_t)v : 0;
}
