/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
/* gtavi-unlocker-trigger.c -- starts the GTA VI unlocker when GTA VI is launched.
 *
 * HyperHEN starts this payload after boot (auto-start marker). It holds no port and touches no game until GTA VI
 * is launched. It polls the process list every 50 ms. When a GTA VI process appears and no unlocker is running, it:
 *   1. pauses the game (SIGSTOP), so the unlocker finds it in the same state as when the unlocker is started first;
 *   2. asks HyperHEN's own payload loader on 127.0.0.1:9020 to start the unlocker from UNLOCKER_PATH
 *      ("file:<path>\n" -> "OK <pid>\n"; the route HyperHEN's User Payloads menu uses);
 *   3. never leaves the game paused: if the loader fails it resumes the game at once, and for 30 s it resumes the
 *      game if it stays paused 3 s in a row (the unlocker resumes a game it froze; its own pauses are short).
 * Log: /data/gtavi-unlockfps/trigger.log. One trigger per boot.
 */
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/user.h>
#include <sys/proc.h>

#include "trigger_core.h"

#define TRIGGER_VERSION   "1.0"
#define TRIGGER_NAME      "gtavi_trig.elf"     /* thread name; ki_tdname holds 16 chars, keep it shorter */
#define DATA_DIR          "/data/gtavi-unlockfps"
#define UNLOCKER_PATH     DATA_DIR "/unlocker.elf"
#define UNLOCKER_FILENAME "unlocker.elf"       /* process name the loader gives our copy */
#define UNLOCKER_THREAD   "gtavi_fps.elf"      /* thread name the public fps unlocker sets */
#define LOG_PATH          DATA_DIR "/trigger.log"
#define LOG_MAX_BYTES     (256 * 1024)
#define LOADER_PORT       9020
#define LOADER_TIMEOUT_S  5
#define POLL_USEC         50000u
#define APP_INFO_LEN      0x100
#define TITLE_CACHE       32

/* System notification request (libkernel). The message text starts at byte 45. */
struct notice_request {
    char reserved[45];
    char text[3075];
};
int sceKernelSendNotificationRequest(int, struct notice_request *, size_t, int);
int sceKernelGetAppInfo(pid_t pid, void *info);

/* ------------------------------------------------------------------ log, notices */

static FILE *g_log;
static struct timespec g_start;

static unsigned long now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (unsigned long)((long long)(t.tv_sec - g_start.tv_sec) * 1000 +
                           (t.tv_nsec - g_start.tv_nsec) / 1000000);
}

static void log_open(void) {
    struct stat st;
    mkdir(DATA_DIR, 0777);
    if (stat(LOG_PATH, &st) == 0 && st.st_size > LOG_MAX_BYTES)
        g_log = fopen(LOG_PATH, "w");
    else
        g_log = fopen(LOG_PATH, "a");
}

static void logmsg(const char *fmt, ...) {
    char line[384];
    unsigned long ms = now_ms();
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (g_log) {
        fprintf(g_log, "[%7lu.%03lu] %s\n", ms / 1000ul, ms % 1000ul, line);
        fflush(g_log);
    }
}

static void notice(const char *text) {
    struct notice_request req;
    memset(&req, 0, sizeof(req));
    snprintf(req.text, sizeof(req.text), "GTA VI 120 Hz: %s", text);
    sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);
    logmsg("notice: %s", text);
}

/* ------------------------------------------------------------------ HyperHEN's loader */

/* Sends one line to 127.0.0.1:LOADER_PORT and reads one reply line. Returns 0 on a complete reply. */
static int loader_request(const char *line, char *reply, size_t cap) {
    struct sockaddr_in sa;
    struct timeval tv;
    size_t off = 0, len = strlen(line);
    int fd, rc = -1;

    reply[0] = 0;
    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    tv.tv_sec = LOADER_TIMEOUT_S;
    tv.tv_usec = 0;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons(LOADER_PORT);
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) != 0)
        goto out;
    while (off < len) {
        ssize_t n = send(fd, line + off, len - off, 0);
        if (n <= 0)
            goto out;
        off += (size_t)n;
    }
    off = 0;
    while (off + 1 < cap) {
        char c;
        ssize_t n = recv(fd, &c, 1, 0);
        if (n <= 0)
            break;
        reply[off++] = c;
        if (c == '\n') {
            rc = 0;
            break;
        }
    }
    reply[off] = 0;
out:
    close(fd);
    return rc;
}

static int loader_ping(void) {
    char reply[64];
    if (loader_request("onion:ping\n", reply, sizeof(reply)) != 0)
        return 0;
    return strncmp(reply, "OK onion_elfldr", 15) == 0;
}

static uint32_t loader_start_unlocker(char *reply, size_t cap) {
    if (loader_request("file:" UNLOCKER_PATH "\n", reply, cap) != 0)
        return 0;
    return trig_parse_loader_reply(reply);
}

/* ------------------------------------------------------------------ 120 Hz Output setting */

/* sceRegMgrGetInt is looked up by name (libSceRegMgr is linked so the module is loaded), so a firmware without it
 * gives "unreadable" instead of a payload that fails to load. */
typedef int (*reg_get_int_fn)(uint32_t key, int *value);
static reg_get_int_fn g_reg_get_int;
static int g_reg_looked_up;

static enum trig_hfr read_hfr(int *rc_out, int *raw_out) {
    int raw = -1, rc = -1;
    if (!g_reg_looked_up) {
        g_reg_looked_up = 1;
        g_reg_get_int = (reg_get_int_fn)dlsym(RTLD_DEFAULT, "sceRegMgrGetInt");
        if (!g_reg_get_int)
            logmsg("sceRegMgrGetInt not found: the 120 Hz Output setting cannot be read");
    }
    if (g_reg_get_int)
        rc = g_reg_get_int(TRIG_REG_KEY_VIDEOOUT_HFR, &raw);
    *rc_out = rc;
    *raw_out = raw;
    return trig_hfr_from_read(rc, raw);
}

static const char *hfr_text(enum trig_hfr h) {
    return h == TRIG_HFR_ON ? "Automatic (on)" : h == TRIG_HFR_OFF ? "Off" : "unreadable";
}

/* ------------------------------------------------------------------ process list */

struct title_cache_entry {
    uint32_t pid;
    long start_sec, start_usec;  /* identifies the process, since pids are reused */
    int is_gta;
    char title[10];
};
static struct title_cache_entry g_cache[TITLE_CACHE];
static unsigned g_cache_next;
static uint32_t g_started_unlocker_pid;  /* the copy this trigger started last (stays alive with daemon=1) */

struct scan {
    uint32_t gta_pid;
    int gta_stopped;
    char gta_title[10];
    uint32_t unlocker_pid;
    uint32_t other_trigger_pid;
};

static int name_is(const char *field, size_t cap, const char *want) {
    size_t n = strlen(want);
    return n < cap && strncmp(field, want, n) == 0 && field[n] == 0;
}

static int lookup_gta(const struct kinfo_proc *kp, char title[10]) {
    uint8_t info[APP_INFO_LEN];
    unsigned i;
    for (i = 0; i < TITLE_CACHE; i++) {
        const struct title_cache_entry *e = &g_cache[i];
        if (e->pid == (uint32_t)kp->ki_pid && e->start_sec == (long)kp->ki_start.tv_sec &&
            e->start_usec == (long)kp->ki_start.tv_usec) {
            memcpy(title, e->title, sizeof(e->title));
            return e->is_gta;
        }
    }
    memset(info, 0, sizeof(info));
    if (sceKernelGetAppInfo(kp->ki_pid, info) != 0)
        return 0;  /* not registered yet: ask again next poll, do not cache */
    {
        struct title_cache_entry *e = &g_cache[g_cache_next++ % TITLE_CACHE];
        e->pid = (uint32_t)kp->ki_pid;
        e->start_sec = (long)kp->ki_start.tv_sec;
        e->start_usec = (long)kp->ki_start.tv_usec;
        e->is_gta = trig_is_gta_title(info, sizeof(info), e->title);
        memcpy(title, e->title, sizeof(e->title));
        return e->is_gta;
    }
}

static int scan_procs(struct scan *sc) {
    int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0 };
    size_t size = 0, off = 0;
    uint8_t *buf;
    pid_t self = getpid();

    const size_t min_entry = offsetof(struct kinfo_proc, ki_comm) + sizeof(((struct kinfo_proc *)0)->ki_comm);
    int started_seen = 0;

    memset(sc, 0, sizeof(*sc));
    if (sysctl(mib, 4, NULL, &size, NULL, 0) != 0 || size == 0)
        return -1;
    size += size / 4 + 4096;  /* room for processes started between the two calls */
    buf = malloc(size);
    if (!buf)
        return -1;
    if (sysctl(mib, 4, buf, &size, NULL, 0) != 0) {
        free(buf);
        return -1;
    }
    while (off + sizeof(int) <= size) {
        const struct kinfo_proc *kp = (const struct kinfo_proc *)(buf + off);
        if (kp->ki_structsize <= 0 || (size_t)kp->ki_structsize < min_entry ||
            off + (size_t)kp->ki_structsize > size)
            break;
        off += (size_t)kp->ki_structsize;
        if (kp->ki_pid <= 0 || kp->ki_pid == self)
            continue;
        if (g_started_unlocker_pid && (uint32_t)kp->ki_pid == g_started_unlocker_pid)
            started_seen = 1;
        if (name_is(kp->ki_tdname, sizeof(kp->ki_tdname), UNLOCKER_THREAD) ||
            name_is(kp->ki_comm, sizeof(kp->ki_comm), UNLOCKER_THREAD) ||
            name_is(kp->ki_comm, sizeof(kp->ki_comm), UNLOCKER_FILENAME) ||
            (g_started_unlocker_pid && (uint32_t)kp->ki_pid == g_started_unlocker_pid))
            sc->unlocker_pid = (uint32_t)kp->ki_pid;
        if (name_is(kp->ki_tdname, sizeof(kp->ki_tdname), TRIGGER_NAME) ||
            name_is(kp->ki_comm, sizeof(kp->ki_comm), TRIGGER_NAME))
            sc->other_trigger_pid = (uint32_t)kp->ki_pid;
        if (!sc->gta_pid && name_is(kp->ki_comm, sizeof(kp->ki_comm), "eboot.bin") &&
            lookup_gta(kp, sc->gta_title)) {
            sc->gta_pid = (uint32_t)kp->ki_pid;
            sc->gta_stopped = kp->ki_stat == SSTOP || (kp->ki_flag & P_STOPPED_SIG) != 0;
        }
    }
    free(buf);
    /* The copy we started has exited (daemon=0): forget its number, which the system may give to another process. */
    if (g_started_unlocker_pid && !started_seen)
        g_started_unlocker_pid = 0;
    return 0;
}

/* ------------------------------------------------------------------ main */

static int unlocker_file_ok(long *size) {
    struct stat st;
    uint8_t magic[4];
    int fd;
    if (stat(UNLOCKER_PATH, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 64)
        return 0;
    fd = open(UNLOCKER_PATH, O_RDONLY);
    if (fd < 0)
        return 0;
    if (read(fd, magic, 4) != 4 || memcmp(magic, "\177ELF", 4) != 0) {
        close(fd);
        return 0;
    }
    close(fd);
    *size = (long)st.st_size;
    return 1;
}

int main(void) {
    struct trig_state st;
    struct scan sc;
    long unl_size = 0;
    unsigned tries, fails = 0, poll = 0;
    unsigned long paused_at = 0;
    enum trig_hfr hfr, hfr_logged;
    int hfr_rc = -1, hfr_raw = -1;

    clock_gettime(CLOCK_MONOTONIC, &g_start);
    signal(SIGPIPE, SIG_IGN);  /* a loader that closes early must never kill the trigger while the game is paused */
    syscall(SYS_thr_set_name, -1, TRIGGER_NAME);
    log_open();
    logmsg("gtavi-unlocker-trigger v%s started (pid %d)", TRIGGER_VERSION, (int)getpid());

    if (scan_procs(&sc) == 0 && sc.other_trigger_pid) {
        logmsg("another trigger is already running (pid %u); this copy exits", sc.other_trigger_pid);
        return 0;
    }
    if (!unlocker_file_ok(&unl_size)) {
        notice("unlocker not found at " UNLOCKER_PATH ".");
        return 1;
    }
    for (tries = 0; tries < 3 && !loader_ping(); tries++)
        sleep(1);
    if (tries == 3) {
        notice("HyperHEN's payload loader is not answering. Start the unlocker by hand.");
        return 1;
    }
    hfr = hfr_logged = read_hfr(&hfr_rc, &hfr_raw);
    logmsg("120 Hz Output setting: %s (registry 0x%08x, rc 0x%08x, raw %d)", hfr_text(hfr),
           TRIG_REG_KEY_VIDEOOUT_HFR, (unsigned)hfr_rc, hfr_raw);
    logmsg("ready: loader answers on 127.0.0.1:%d, unlocker %s (%ld bytes); watching for GTA VI",
           LOADER_PORT, UNLOCKER_PATH, unl_size);

    trig_init(&st);
    for (;;) {
        struct trig_obs ob;
        enum trig_action act;

        if (scan_procs(&sc) != 0) {
            if (++fails == 1 || fails % 600 == 0)
                logmsg("could not read the process list (%u times)", fails);
            usleep(POLL_USEC);
            continue;
        }
        fails = 0;
        /* The setting is read fresh for every new GTA VI process, and once a second to log changes. */
        if ((sc.gta_pid && sc.gta_pid != st.last_launch_pid) || ++poll % 20 == 0) {
            hfr = read_hfr(&hfr_rc, &hfr_raw);
            if (hfr != hfr_logged) {
                logmsg("120 Hz Output setting now: %s (rc 0x%08x, raw %d)", hfr_text(hfr), (unsigned)hfr_rc,
                       hfr_raw);
                hfr_logged = hfr;
            }
        }
        ob.now_ms = now_ms();
        ob.gta_pid = sc.gta_pid;
        ob.gta_stopped = sc.gta_stopped;
        ob.unlocker_alive = sc.unlocker_pid != 0;
        ob.hfr = hfr;
        act = trig_step(&st, &ob);

        switch (act) {
        case TRIG_SKIP_120HZ_OFF:
            if (sc.unlocker_pid)
                logmsg("GTA VI launched (%s pid %u); 120 Hz Output is Off: not starting the unlocker (one is already "
                       "running, pid %u, started before)", sc.gta_title, sc.gta_pid, sc.unlocker_pid);
            else
                logmsg("GTA VI launched (%s pid %u); 120 Hz Output is Off: not starting the unlocker, the game "
                       "starts stock", sc.gta_title, sc.gta_pid);
            break;
        case TRIG_SKIP_SETTING_UNREADABLE:
            logmsg("GTA VI launched (%s pid %u); the 120 Hz Output setting could not be read (rc 0x%08x, raw %d): "
                   "not starting the unlocker", sc.gta_title, sc.gta_pid, (unsigned)hfr_rc, hfr_raw);
            break;
        case TRIG_LEAVE_TO_RUNNING_UNLOCKER:
            logmsg("GTA VI launched (%s pid %u); an unlocker is already running (pid %u), leaving it to that copy",
                   sc.gta_title, sc.gta_pid, sc.unlocker_pid);
            break;
        case TRIG_PAUSE_AND_START: {
            char reply[64];
            uint32_t unl_pid;
            unsigned long t0 = now_ms(), t1;
            int paused = kill((pid_t)sc.gta_pid, SIGSTOP) == 0;
            int err = paused ? 0 : errno;
            paused_at = t0;
            if (!paused && err == ESRCH) {
                logmsg("GTA VI (pid %u) ended before it could be paused; nothing started", sc.gta_pid);
                trig_started(&st, sc.gta_pid, 0, t0);
                break;
            }
            unl_pid = loader_start_unlocker(reply, sizeof(reply));
            t1 = now_ms();
            reply[strcspn(reply, "\r\n")] = 0;
            logmsg("GTA VI launched (%s pid %u): %s; unlocker %s in %lu ms (loader said \"%s\")",
                   sc.gta_title, sc.gta_pid, paused ? "paused" : "could not pause",
                   unl_pid ? "started" : "NOT started", t1 - t0, reply);
            if (!paused)
                logmsg("pause failed: errno %d", err);
            if (unl_pid) {
                g_started_unlocker_pid = unl_pid;
                logmsg("unlocker pid %u", unl_pid);
            } else {
                if (paused && kill((pid_t)sc.gta_pid, SIGCONT) != 0)
                    logmsg("resume failed: errno %d", errno);
                notice("the unlocker could not be started. This launch runs at 60 Hz.");
            }
            trig_started(&st, sc.gta_pid, unl_pid != 0, t1);
            break;
        }
        case TRIG_GAME_RUNNING_AGAIN:
            logmsg("GTA VI running again %lu ms after the pause", ob.now_ms - paused_at);
            break;
        case TRIG_RESUME_STUCK:
            if (kill((pid_t)sc.gta_pid, SIGCONT) != 0)
                logmsg("resume failed: errno %d", errno);
            logmsg("GTA VI was still paused %lu ms after the unlocker started; resumed it (unlocker %s)",
                   TRIG_STUCK_MS, sc.unlocker_pid ? "still running" : "gone");
            notice("the unlocker stopped early. This launch may run at 60 Hz.");
            break;
        case TRIG_WATCH_DONE_GONE:
            logmsg("GTA VI process ended; waiting for the next launch");
            break;
        case TRIG_WATCH_DONE_TIME:
            logmsg("launch handled; waiting for the next launch");
            break;
        case TRIG_NONE:
            break;
        }
        usleep(POLL_USEC);
    }
}
