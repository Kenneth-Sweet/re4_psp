/* sleep.c: the PSP's sleep while the game runs. The firmware needs three things the game holds: the volatile 4 MB (ARAM
 * pages, io.c), the Media Engine (me.c) and open files. All of them are put away between two frames, on the game's
 * thread: the ME goes back to its firmware as before a movie, the volatile memory and the eDRAM (the firmware keeps 2
 * of 4 MB) are written to sleep.bin, the files are closed. Afterwards everything is taken back in the opposite order. A
 * movie's decoder ends before and starts again at the same picture (mov.c). A save being written is waited for. On
 * unless sleep.txt is "0" or the game's files come over the USB link. Test real sleep from the PSP's menu only: started
 * by psplink, no thread of the game ran after waking (2 of 2, 2026-12-29). sleeptest.txt "FRAME N": a rehearsal at
 * FRAME and N - 1 more, 150 frames apart: memory is overwritten instead of sleeping, then read back and compared. */
#include <pspge.h>
#include <pspgu.h>
#include <pspkernel.h>
#include <psppower.h>
#include <pspsuspend.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include "glue.h"
#include "me.h"

#define CHUNK (64 * 1024)
void glue_log_flush(void);
void glue_lock(void);
void glue_unlock(void);
void glue_fatal(const char *fmt, ...);
int snd_pause(int on);     /* snd.c */
int mus_pause(int on);     /* mus.c: also closes and opens the streams' files */
void dvd_files_hold(void); /* dvd.c */
void dvd_files_release(void);
void ge_store_hold(void); /* ge_store.c */
void ge_store_release(void);
int glue_movie_open(void); /* mov.c */
int glue_movie_hold(void);
void glue_movie_release(void);
void *glue_volatile_block(int *size); /* io.c */
void glue_volatile_release(void);
int glue_volatile_take(void);
int card_writing(void); /* card.c */
extern u32 glue_frames_presented;

static volatile int switch_moved, suspended, resumed;
static volatile int events[16];
static volatile u32 event_count;
volatile int glue_away;

/* psp_main.c, the power callback's thread */
void glue_power_event(int info)
{
    events[event_count++ % 16] = info; /* logged later: no card access from here */
    if (info & PSP_POWER_CB_POWER_SWITCH) {
        switch_moved = 1;
    }
    if (info & PSP_POWER_CB_SUSPENDING) {
        suspended = 1;
    }
    if (info & PSP_POWER_CB_RESUME_COMPLETE) {
        resumed = 1;
    }
}

typedef struct {
    u8 *at;
    u32 size, sum;
} Area;
static u8 *chunk;
static u32 logged; /* power events */
static u32 add_up(u32 sum, const u32 *p, u32 bytes)
{
    for (u32 i = 0; i < bytes / 4; i++) {
        sum = (sum << 1 | sum >> 31) ^ p[i];
    }
    return sum;
}
static int area_write(SceUID file, Area *a)
{
    a->sum = 0;
    for (u32 o = 0; o < a->size; o += CHUNK) {
        memcpy(chunk, a->at + o, CHUNK);
        a->sum = add_up(a->sum, (u32 *)chunk, CHUNK);
        if (sceIoWrite(file, chunk, CHUNK) != CHUNK) {
            return 0;
        }
    }
    return 1;
}
static int area_read(SceUID file, const Area *a)
{
    u32 sum = 0;
    for (u32 o = 0; o < a->size; o += CHUNK) {
        if (sceIoRead(file, chunk, CHUNK) != CHUNK) {
            return 0;
        }
        memcpy(a->at + o, chunk, CHUNK);
    }
    sceKernelDcacheWritebackAll(); /* the ME mixes from the volatile memory */
    for (u32 o = 0; o < a->size; o += CHUNK) {
        memcpy(chunk, a->at + o, CHUNK);
        sum = add_up(sum, (u32 *)chunk, CHUNK);
    }
    return sum == a->sum;
}

/* the game's memory is on the card and nothing of it is in use: let the PSP sleep, come back when it is awake */
static void sleep_now(int rehearsal)
{
    glue_volatile_release(); /* the switch moved while the power was locked: it takes effect now */
    for (int i = 0; i < 200 && !suspended && !rehearsal; i++) {
        sceKernelDelayThread(10000);
    }
    if (!suspended && !rehearsal) {
        scePowerRequestSuspend();
    }
    for (int i = 0; i < 1000 && !resumed && !rehearsal; i++) { /* the clock stands still while it sleeps */
        sceKernelDelayThread(10000);
    }
    glue_log("sleep: suspended %d resumed %d\n", suspended, resumed);
    int taken = 0;
    for (int i = 0; i < 200 && !(taken = glue_volatile_take()); i++) {
        sceKernelDelayThread(10000);
    }
    if (!taken) {
        glue_away = 0;
        glue_fatal("sleep: the memory did not come back\n");
    }
    if (scePowerGetCpuClockFrequency() < 333) { /* as at the start (psp_main.c): a higher clock stays */
        scePowerSetClockFrequency(333, 333, 166);
    }
    /* the 4 MB eDRAM setting may not survive: the helper the stub started at the beginning, once more */
    char path[160];
    int before = sceGeEdramGetSize(), status = 0;
    snprintf(path, sizeof path, "%sedram4.prx", glue_root);
    SceUID module = -1;
    for (int i = 0; i < 100 && (module = sceKernelLoadModule(path, 0, 0)) < 0; i++) {
        sceKernelDelayThread(50000); /* the card needs a moment after sleep */
    }
    int started = module < 0 ? module : sceKernelStartModule(module, 0, 0, &status, 0);
    glue_log("sleep: eDRAM %x before, %x after the helper (%08x %08x)\n", before, sceGeEdramGetSize(), (unsigned)module,
             (unsigned)started);
    if (started >= 0) {
        sceKernelStopModule(module, 0, 0, &status, 0);
        sceKernelUnloadModule(module);
    }
}

/* 0: not now, a save is being written */
static int put_away(int rehearsal)
{
    char path[160];
    int volatile_size = 0, ok = 0;
    void *volatile_at = glue_volatile_block(&volatile_size);
    u32 edram = sceGeEdramGetSize(), t0 = sceKernelGetSystemTimeLow(), t1 = t0, t2 = t0;
    Area area[2] = {{volatile_at, (u32)volatile_size, 0}, {(u8 *)0x44000000, edram, 0}};
    snprintf(path, sizeof path, "%ssleep.bin", glue_root);
    if (!chunk && !(chunk = memalign(64, CHUNK))) {
        glue_log("sleep: no memory\n");
        return 1;
    }
    glue_log_flush();
    glue_away = 1; /* from now on the log and the saves wait */
    if (card_writing()) {
        glue_away = 0;
        return 0;
    }
    glue_log_flush(); /* one under way is through */
    int quiet = glue_movie_hold() & snd_pause(1) & mus_pause(1);
    glue_lock();
    dvd_files_hold();
    ge_store_hold();
    SceUID file = quiet ? sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777) : -1;
    if (file >= 0) {
        ok = area_write(file, &area[0]) && area_write(file, &area[1]);
        ok &= sceIoClose(file) >= 0;
    }
    t1 = sceKernelGetSystemTimeLow();
    if (ok) {
        if (rehearsal) {
            for (int i = 0; i < 2; i++) {
                memset(area[i].at, 0xA5, area[i].size);
            }
            sceKernelDcacheWritebackAll();
        }
        sleep_now(rehearsal);
        t2 = sceKernelGetSystemTimeLow();
        for (int i = 0; i < 100 && (file = sceIoOpen(path, PSP_O_RDONLY, 0)) < 0; i++) {
            sceKernelDelayThread(50000); /* the card needs a moment after sleep */
        }
        ok = file >= 0 && area_read(file, &area[0]) && area_read(file, &area[1]);
        if (file >= 0) {
            sceIoClose(file);
        }
        if (!ok) {
            glue_away = 0;
            glue_fatal("sleep: the memory was not read back\n");
        }
    }
    sceIoRemove(path);
    ge_store_release();
    dvd_files_release();
    glue_unlock();
    glue_movie_release();
    mus_pause(0);
    snd_pause(0);
    glue_away = 0;
    glue_log("sleep: %s %s, volatile %u KB, eDRAM %u KB, sums %08x %08x, away %u ms, back %u ms\n",
             rehearsal ? "rehearsal" : "sleep",
             ok      ? "ok"
             : quiet ? "REFUSED: file not written"
                     : "REFUSED: sound busy",
             area[0].size >> 10, edram >> 10, (unsigned)area[0].sum, (unsigned)area[1].sum, (unsigned)(t1 - t0) / 1000,
             (unsigned)(sceKernelGetSystemTimeLow() - t2) / 1000);
    for (logged = logged + 16 < event_count ? event_count - 16 : logged; logged < event_count; logged++) {
        glue_log("sleep: power event %08x\n", (unsigned)events[logged % 16]);
    }
    glue_log_flush();
    return 1;
}

/* gx/frame.inl, the game's thread, before a frame's list is started. 1: the GE must be idle, then call sleep_step */
static int enabled = -1, test_at, test_left, waiting;
int glue_sleep_due(void)
{
    if (enabled < 0) {
        char text[24] = {0};
        enabled =
            strncmp(glue_root, "host", 4) != 0 && !(glue_switch_text("sleep.txt", text, sizeof text) && text[0] == '0');
        if (glue_switch_text("sleeptest.txt", text, sizeof text)) {
            sscanf(text, "%d %d", &test_at, &test_left);
        }
    }
    return waiting || (enabled && switch_moved) || (test_left > 0 && (int)glue_frames_presented >= test_at);
}
void glue_sleep_step(void)
{
    if (!waiting) {
        if (card_writing()) {
            return;
        }
        waiting = 1;
        sceGuDisplay(0); /* black at once, as in other games: packing up takes 3 s. The swaps keep it off */
    }
    me_request_firmware(1); /* handed over when the next list starts; again, a movie that just ended took it back */
    int ready = me_firmware_ready();
    if (!ready) {
        return;
    }
    int rehearsal = !(enabled && switch_moved);
    if (ready > 0) {
        if (!put_away(rehearsal)) {
            return;
        }
    } else {
        glue_log("sleep: REFUSED, the ME stays with the game\n");
    }
    sceGuDisplay(1);
    if (!glue_movie_open()) { /* a movie keeps the firmware on the ME */
        me_request_firmware(0);
    }
    waiting = switch_moved = suspended = resumed = 0;
    if (rehearsal) {
        test_left--;
        test_at = (int)glue_frames_presented + 150;
    }
}
