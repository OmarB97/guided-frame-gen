/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
/* trigger_core.h -- decision rules of the GTA VI unlocker trigger (no system calls; host-tested). */
#ifndef TRIGGER_CORE_H
#define TRIGGER_CORE_H

#include <stddef.h>
#include <stdint.h>

/* A game paused this long in a row after the unlocker was started is resumed by the trigger.
 * The unlocker's own pauses last well under a second. */
#define TRIG_STUCK_MS 3000ul
/* How long after starting the unlocker the trigger keeps its safety net on the game. */
#define TRIG_WATCH_MS 30000ul
/* GTA VI must be absent this long before the same process number counts as a new launch
 * (a one-poll gap in the process list never makes the trigger act twice on one launch). */
#define TRIG_GONE_MS 1000ul

/* The console's own "120 Hz Output" setting (Settings > Screen and Video > Video Output), registry entry
 * VIDEOOUT_hfr. Values read on a PS5 Pro (13.60), 1 Dec 2026: 0 = Automatic, 1 = Off. Anything else counts as unreadable. */
#define TRIG_REG_KEY_VIDEOOUT_HFR 0x0A240000u
#define TRIG_HFR_RAW_AUTOMATIC    0  /* read on a PS5 Pro, 1 Dec 2026 */
#define TRIG_HFR_RAW_OFF          1  /* read on a PS5 Pro, 1 Dec 2026 */

enum trig_hfr {
    TRIG_HFR_UNREADABLE = -1,  /* read failed or an unexpected value: the trigger does nothing */
    TRIG_HFR_OFF = 0,
    TRIG_HFR_ON = 1
};

/* Maps a registry read (rc = return code, raw = value) to the setting. Anything but a clean read of one of the two
 * known values is UNREADABLE. */
enum trig_hfr trig_hfr_from_read(int rc, int raw);

enum trig_action {
    TRIG_NONE = 0,
    TRIG_SKIP_120HZ_OFF,            /* new GTA VI launch, 120 Hz Output is off: do nothing, the game starts stock */
    TRIG_SKIP_SETTING_UNREADABLE,   /* new GTA VI launch, the setting cannot be read: do nothing */
    TRIG_LEAVE_TO_RUNNING_UNLOCKER, /* new GTA VI launch, an unlocker is already running: do nothing */
    TRIG_PAUSE_AND_START,           /* new GTA VI launch: pause the game, start the unlocker */
    TRIG_GAME_RUNNING_AGAIN,        /* the watched game is running again (first time seen) */
    TRIG_RESUME_STUCK,              /* the watched game stayed paused TRIG_STUCK_MS: resume it */
    TRIG_WATCH_DONE_GONE,           /* the watched game exited (or another launch replaced it) */
    TRIG_WATCH_DONE_TIME            /* safety window over, game running */
};

struct trig_obs {
    unsigned long now_ms;  /* monotonic */
    uint32_t gta_pid;      /* 0 = no GTA VI process */
    int gta_stopped;       /* the GTA VI process is paused (SIGSTOP) */
    int unlocker_alive;    /* a process of the unlocker exists */
    enum trig_hfr hfr;     /* 120 Hz Output setting, read fresh when a new GTA VI process is seen */
};

struct trig_state {
    uint32_t last_launch_pid;  /* the GTA VI process last acted on (or left to a running unlocker) */
    uint32_t watch_pid;        /* game under the safety net, 0 = none */
    unsigned long watch_until_ms;
    unsigned long stopped_since_ms;
    int stopped_seen;
    int running_seen;
    unsigned long absent_since_ms;
    int absent_seen;
};

void trig_init(struct trig_state *s);

/* One poll: returns the single thing to do now. */
enum trig_action trig_step(struct trig_state *s, const struct trig_obs *o);

/* Call after acting on TRIG_PAUSE_AND_START. started = 1 when the loader reported the unlocker's pid;
 * only then is the safety net armed (on a failed start the caller resumes the game at once). */
void trig_started(struct trig_state *s, uint32_t gta_pid, int started, unsigned long now_ms);

/* 1 if the app-info bytes name a supported GTA VI title; copies the title id (10 bytes incl. NUL) to out. */
int trig_is_gta_title(const uint8_t *info, size_t len, char out[10]);

/* Parses the loader's reply "OK <pid>\n". Returns the pid (> 1), or 0 for anything else. */
uint32_t trig_parse_loader_reply(const char *reply);

#endif
