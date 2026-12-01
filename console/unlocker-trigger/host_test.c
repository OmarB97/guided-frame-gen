/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
/* host_test.c -- host tests for the trigger's decision rules. Build: cc -Wall -Wextra -Werror host_test.c trigger_core.c */
#include <stdio.h>
#include <string.h>

#include "trigger_core.h"

static int g_fail, g_run;

#define CHECK(cond) do { g_run++; if (!(cond)) { g_fail++; \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static enum trig_action step_h(struct trig_state *s, unsigned long t, uint32_t pid, int stopped, int unl,
                               enum trig_hfr hfr) {
    struct trig_obs o;
    o.now_ms = t;
    o.gta_pid = pid;
    o.gta_stopped = stopped;
    o.unlocker_alive = unl;
    o.hfr = hfr;
    return trig_step(s, &o);
}

/* 120 Hz Output on (the cases below that are about pausing and starting). */
static enum trig_action step(struct trig_state *s, unsigned long t, uint32_t pid, int stopped, int unl) {
    return step_h(s, t, pid, stopped, unl, TRIG_HFR_ON);
}

/* 120 Hz Output off or unreadable: a launch is never touched, with or without a running unlocker; turning the
 * setting on later does not act on the launch that already started; the next launch is decided afresh. */
static void test_setting(void) {
    struct trig_state s;
    unsigned long t;
    trig_init(&s);
    CHECK(step_h(&s, 0, 120, 0, 0, TRIG_HFR_OFF) == TRIG_SKIP_120HZ_OFF);
    for (t = 50; t < 5000; t += 50) {
        CHECK(step_h(&s, t, 120, 0, 0, TRIG_HFR_OFF) == TRIG_NONE);
        CHECK(step_h(&s, t, 120, 0, 0, TRIG_HFR_ON) == TRIG_NONE);   /* switched on mid-game: not this launch */
        CHECK(step_h(&s, t, 120, 1, 0, TRIG_HFR_ON) == TRIG_NONE);   /* no safety net on a game we never paused */
    }
    CHECK(step_h(&s, 6000, 0, 0, 0, TRIG_HFR_ON) == TRIG_NONE);
    CHECK(step_h(&s, 7000, 0, 0, 0, TRIG_HFR_ON) == TRIG_NONE);
    CHECK(step_h(&s, 9000, 133, 0, 0, TRIG_HFR_ON) == TRIG_PAUSE_AND_START);
    trig_started(&s, 133, 1, 9100);
    CHECK(step_h(&s, 9200, 0, 0, 0, TRIG_HFR_ON) == TRIG_WATCH_DONE_GONE);
    CHECK(step_h(&s, 12000, 140, 0, 1, TRIG_HFR_UNREADABLE) == TRIG_SKIP_SETTING_UNREADABLE);
    CHECK(step_h(&s, 12050, 140, 1, 1, TRIG_HFR_ON) == TRIG_NONE);
    CHECK(step_h(&s, 15000, 0, 0, 0, TRIG_HFR_ON) == TRIG_NONE);
    CHECK(step_h(&s, 16000, 0, 0, 0, TRIG_HFR_ON) == TRIG_NONE);
    CHECK(step_h(&s, 17000, 150, 0, 1, TRIG_HFR_OFF) == TRIG_SKIP_120HZ_OFF);  /* off wins over a running unlocker */
    CHECK(step_h(&s, 19000, 0, 0, 0, TRIG_HFR_OFF) == TRIG_NONE);
    CHECK(step_h(&s, 20000, 0, 0, 0, TRIG_HFR_OFF) == TRIG_NONE);
    CHECK(step_h(&s, 21000, 160, 0, 1, TRIG_HFR_ON) == TRIG_LEAVE_TO_RUNNING_UNLOCKER);
}

static void test_setting_values(void) {
    CHECK(trig_hfr_from_read(0, TRIG_HFR_RAW_AUTOMATIC) == TRIG_HFR_ON);
    CHECK(trig_hfr_from_read(0, TRIG_HFR_RAW_OFF) == TRIG_HFR_OFF);
    CHECK(trig_hfr_from_read(0, 2) == TRIG_HFR_UNREADABLE);
    CHECK(trig_hfr_from_read(0, -1) == TRIG_HFR_UNREADABLE);
    CHECK(trig_hfr_from_read(0, 0x7fffffff) == TRIG_HFR_UNREADABLE);
    CHECK(trig_hfr_from_read(-2141388800, TRIG_HFR_RAW_AUTOMATIC) == TRIG_HFR_UNREADABLE);  /* error code */
    CHECK(trig_hfr_from_read(1, TRIG_HFR_RAW_OFF) == TRIG_HFR_UNREADABLE);
    CHECK(TRIG_HFR_RAW_AUTOMATIC != TRIG_HFR_RAW_OFF);
    /* Read on a PS5 Pro (system software 13.60), 1 Dec 2026: raw 0 with the screen on Automatic, raw 1 after switching to Off. */
    CHECK(trig_hfr_from_read(0, 0) == TRIG_HFR_ON);
    CHECK(trig_hfr_from_read(0, 1) == TRIG_HFR_OFF);
}

/* Normal launch: pause + start once, unlocker resumes the game, window ends, no repeat for the same pid. */
static void test_normal_launch(void) {
    struct trig_state s;
    unsigned long t;
    trig_init(&s);
    CHECK(step(&s, 0, 0, 0, 0) == TRIG_NONE);
    CHECK(step(&s, 50, 120, 0, 0) == TRIG_PAUSE_AND_START);
    trig_started(&s, 120, 1, 300);
    /* paused by us, then by the unlocker: under 3 s */
    CHECK(step(&s, 350, 120, 1, 1) == TRIG_NONE);
    CHECK(step(&s, 900, 120, 1, 1) == TRIG_NONE);
    CHECK(step(&s, 950, 120, 0, 1) == TRIG_GAME_RUNNING_AGAIN);
    /* the unlocker's second short freeze (GOT hook) */
    CHECK(step(&s, 1100, 120, 1, 1) == TRIG_NONE);
    CHECK(step(&s, 1150, 120, 0, 1) == TRIG_NONE);
    for (t = 1200; t < 300 + TRIG_WATCH_MS; t += 50)
        CHECK(step(&s, t, 120, 0, t < 3000) == TRIG_NONE);
    CHECK(step(&s, 300 + TRIG_WATCH_MS, 120, 0, 0) == TRIG_WATCH_DONE_TIME);
    /* same pid later: nothing */
    CHECK(step(&s, 40000, 120, 0, 0) == TRIG_NONE);
    CHECK(step(&s, 40000, 120, 1, 0) == TRIG_NONE);
}

/* A running unlocker (daemon=1 or started by hand) handles the launch: no pause, no start, no safety net. */
static void test_resident_unlocker(void) {
    struct trig_state s;
    trig_init(&s);
    CHECK(step(&s, 50, 131, 0, 1) == TRIG_LEAVE_TO_RUNNING_UNLOCKER);
    CHECK(step(&s, 100, 131, 1, 1) == TRIG_NONE);
    CHECK(step(&s, 5000, 131, 1, 1) == TRIG_NONE);  /* never touches a game it did not pause */
}

/* Loader failed: no safety net (the caller resumed at once); the next launch is handled again. */
static void test_failed_start(void) {
    struct trig_state s;
    trig_init(&s);
    CHECK(step(&s, 50, 120, 0, 0) == TRIG_PAUSE_AND_START);
    trig_started(&s, 120, 0, 60);
    CHECK(step(&s, 100, 120, 0, 0) == TRIG_NONE);
    CHECK(step(&s, 9000, 120, 1, 0) == TRIG_NONE);
    CHECK(step(&s, 20000, 0, 0, 0) == TRIG_NONE);
    CHECK(step(&s, 30000, 144, 0, 0) == TRIG_PAUSE_AND_START);
}

/* Unlocker dies (or exits "already running") with the game still paused: resumed after exactly 3 s. */
static void test_stuck_game_resumed(void) {
    struct trig_state s;
    trig_init(&s);
    CHECK(step(&s, 50, 120, 0, 0) == TRIG_PAUSE_AND_START);
    trig_started(&s, 120, 1, 200);
    CHECK(step(&s, 250, 120, 1, 0) == TRIG_NONE);                    /* first seen paused */
    CHECK(step(&s, 250 + TRIG_STUCK_MS - 1, 120, 1, 0) == TRIG_NONE);
    CHECK(step(&s, 250 + TRIG_STUCK_MS, 120, 1, 0) == TRIG_RESUME_STUCK);
    CHECK(step(&s, 3300, 120, 0, 0) == TRIG_GAME_RUNNING_AGAIN);
}

/* A pause that is interrupted by running restarts the 3 s count. */
static void test_pause_count_restarts(void) {
    struct trig_state s;
    trig_init(&s);
    CHECK(step(&s, 0, 120, 0, 0) == TRIG_PAUSE_AND_START);
    trig_started(&s, 120, 1, 100);
    CHECK(step(&s, 100, 120, 1, 1) == TRIG_NONE);
    CHECK(step(&s, 2900, 120, 0, 1) == TRIG_GAME_RUNNING_AGAIN);
    CHECK(step(&s, 2950, 120, 1, 1) == TRIG_NONE);
    CHECK(step(&s, 5900, 120, 1, 1) == TRIG_NONE);
    CHECK(step(&s, 5950, 120, 1, 1) == TRIG_RESUME_STUCK);
}

/* The safety net does not end while the game is paused, even past the 30 s window. */
static void test_window_never_ends_paused(void) {
    struct trig_state s;
    trig_init(&s);
    CHECK(step(&s, 0, 120, 0, 0) == TRIG_PAUSE_AND_START);
    trig_started(&s, 120, 1, 0);
    CHECK(step(&s, 10, 120, 0, 0) == TRIG_GAME_RUNNING_AGAIN);
    CHECK(step(&s, TRIG_WATCH_MS - 100, 120, 1, 0) == TRIG_NONE);
    CHECK(step(&s, TRIG_WATCH_MS + 500, 120, 1, 0) == TRIG_NONE);
    CHECK(step(&s, TRIG_WATCH_MS - 100 + TRIG_STUCK_MS, 120, 1, 0) == TRIG_RESUME_STUCK);
    CHECK(step(&s, TRIG_WATCH_MS + 3000, 120, 0, 0) == TRIG_WATCH_DONE_TIME);
}

/* Game closed during the window, then relaunched with a new pid: handled again. Also a quick relaunch. */
static void test_relaunch(void) {
    struct trig_state s;
    trig_init(&s);
    CHECK(step(&s, 0, 120, 0, 0) == TRIG_PAUSE_AND_START);
    trig_started(&s, 120, 1, 100);
    CHECK(step(&s, 150, 120, 0, 1) == TRIG_GAME_RUNNING_AGAIN);
    CHECK(step(&s, 5000, 0, 0, 0) == TRIG_WATCH_DONE_GONE);
    CHECK(step(&s, 9000, 151, 0, 0) == TRIG_PAUSE_AND_START);
    trig_started(&s, 151, 1, 9100);
    CHECK(step(&s, 9200, 152, 0, 0) == TRIG_WATCH_DONE_GONE);      /* replaced by another pid */
    CHECK(step(&s, 9250, 152, 0, 0) == TRIG_PAUSE_AND_START);
    trig_started(&s, 152, 0, 9300);
    CHECK(step(&s, 9400, 0, 0, 0) == TRIG_NONE);
    CHECK(step(&s, 9500, 120, 0, 0) == TRIG_PAUSE_AND_START);
}

/* Same process number reused by a later launch: handled once the game was gone 1 s.
 * A one-poll gap in the list (same launch) never re-triggers. */
static void test_pid_reuse_and_gaps(void) {
    struct trig_state s;
    trig_init(&s);
    CHECK(step(&s, 0, 120, 0, 1) == TRIG_LEAVE_TO_RUNNING_UNLOCKER);
    CHECK(step(&s, 50, 0, 0, 1) == TRIG_NONE);         /* one-poll gap */
    CHECK(step(&s, 100, 120, 0, 0) == TRIG_NONE);      /* same launch: nothing */
    CHECK(step(&s, 150, 0, 0, 0) == TRIG_NONE);        /* gap again, count restarts */
    CHECK(step(&s, 150 + TRIG_GONE_MS - 1, 0, 0, 0) == TRIG_NONE);
    CHECK(step(&s, 150 + TRIG_GONE_MS - 1, 120, 0, 0) == TRIG_NONE);  /* back before 1 s: same launch */
    CHECK(step(&s, 2000, 0, 0, 0) == TRIG_NONE);
    CHECK(step(&s, 2000 + TRIG_GONE_MS, 0, 0, 0) == TRIG_NONE);       /* gone 1 s: forgotten */
    CHECK(step(&s, 8000, 120, 0, 0) == TRIG_PAUSE_AND_START);         /* new launch, same number */
    trig_started(&s, 120, 1, 8100);
    CHECK(step(&s, 8150, 0, 0, 1) == TRIG_WATCH_DONE_GONE);
    CHECK(step(&s, 8200, 120, 0, 1) == TRIG_NONE);     /* gap during the safety net: no second start */
}

static void test_titles(void) {
    char t[10];
    uint8_t info[0x100];
    memset(info, 0, sizeof(info));
    memcpy(info + 0x10, "PPSA38500", 9);
    CHECK(trig_is_gta_title(info, sizeof(info), t) == 1 && strcmp(t, "PPSA38500") == 0);
    memset(info, 0, sizeof(info));
    memcpy(info + 0x10, "PPSA01547", 9);
    CHECK(trig_is_gta_title(info, sizeof(info), t) == 1 && strcmp(t, "PPSA01547") == 0);
    memcpy(info + 0x10, "PPSA29660", 9);
    CHECK(trig_is_gta_title(info, sizeof(info), t) == 1 && strcmp(t, "PPSA29660") == 0);
    memset(info, 0, sizeof(info));
    memcpy(info + 0x10, "PPSA16064", 9);  /* another game */
    CHECK(trig_is_gta_title(info, sizeof(info), t) == 0 && t[0] == 0);
    memset(info, 0, sizeof(info));
    memcpy(info + 0x10, "PPSA385001", 10);  /* longer id is not ours */
    CHECK(trig_is_gta_title(info, sizeof(info), t) == 0);
    memset(info, 0, sizeof(info));
    memcpy(info + 0x10, "XPPSA38500", 10);
    CHECK(trig_is_gta_title(info, sizeof(info), t) == 0);
    memset(info, 0, sizeof(info));
    memcpy(info + sizeof(info) - 9, "PPSA38500", 9);  /* at the very end */
    CHECK(trig_is_gta_title(info, sizeof(info), t) == 1);
    memset(info, 0, sizeof(info));
    CHECK(trig_is_gta_title(info, sizeof(info), t) == 0);
}

static void test_loader_reply(void) {
    CHECK(trig_parse_loader_reply("OK 137\n") == 137);
    CHECK(trig_parse_loader_reply("OK 137") == 137);
    CHECK(trig_parse_loader_reply("OK 137\r\n") == 137);
    CHECK(trig_parse_loader_reply("OK 1\n") == 0);
    CHECK(trig_parse_loader_reply("OK 0\n") == 0);
    CHECK(trig_parse_loader_reply("OK -5\n") == 0);
    CHECK(trig_parse_loader_reply("OK \n") == 0);
    CHECK(trig_parse_loader_reply("OK 12x\n") == 0);
    CHECK(trig_parse_loader_reply("OK 99999999999\n") == 0);
    CHECK(trig_parse_loader_reply("ERR spawn failed\n") == 0);
    CHECK(trig_parse_loader_reply("ERR uri read failed\n") == 0);
    CHECK(trig_parse_loader_reply("OK onion_elfldr 9020\n") == 0);
    CHECK(trig_parse_loader_reply("") == 0);
    CHECK(trig_parse_loader_reply(NULL) == 0);
}

int main(void) {
    test_normal_launch();
    test_resident_unlocker();
    test_failed_start();
    test_stuck_game_resumed();
    test_pause_count_restarts();
    test_window_never_ends_paused();
    test_relaunch();
    test_pid_reuse_and_gaps();
    test_setting();
    test_setting_values();
    test_titles();
    test_loader_reply();
    printf("%s: %d checks, %d failed\n", g_fail ? "FAIL" : "PASS", g_run, g_fail);
    return g_fail ? 1 : 0;
}
