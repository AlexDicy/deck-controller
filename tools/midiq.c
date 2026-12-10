// A queue between the thread WinMM calls the MIDI input callback on and the daemon's own thread.
//
// The callback is an Ens function that captures nothing, so it has nowhere of its own to put what it
// receives: Ens has no mutable globals and a capturing function cannot cross to C. This holds the
// messages instead. One thread pushes and one pops, so a barrier between the slot and the index is
// all the locking it needs. When it is full the newest message is dropped.

#include <windows.h>

#define SLOTS 4096

static volatile LONG head = 0;
static volatile LONG tail = 0;
static volatile unsigned int slots[SLOTS];

void midiq_push(unsigned int message) {
    LONG at = head;
    if (at - tail >= SLOTS) {
        return;
    }
    slots[at % SLOTS] = message;
    MemoryBarrier();
    head = at + 1;
}

// The oldest message, or -1 when there is none.
long long midiq_pop(void) {
    LONG at = tail;
    if (at == head) {
        return -1;
    }
    unsigned int message = slots[at % SLOTS];
    MemoryBarrier();
    tail = at + 1;
    return (long long)message;
}

// A flag the tray thread raises to ask the daemon to stop. Like the queue above, it is here because
// Ens has no mutable globals for a window procedure that captures nothing to write to.
static volatile LONG quitFlag = 0;

void midiq_request_quit(void) {
    InterlockedExchange(&quitFlag, 1);
}

long long midiq_quit_requested(void) {
    return (long long)quitFlag;
}

// A flag the daemon raises once it has switched the LEDs off and let go of the deck. The tray thread
// waits on it when Windows is ending the session, because the process is killed as soon as the
// window procedure returns.
static volatile LONG stoppedFlag = 0;

void midiq_mark_stopped(void) {
    InterlockedExchange(&stoppedFlag, 1);
}

long long midiq_is_stopped(void) {
    return (long long)stoppedFlag;
}

// Whether the PC is going to sleep, raised by the tray thread, and whether the daemon has switched the
// LEDs off for it. The tray waits on the second before letting the suspend go ahead.
static volatile LONG asleepFlag = 0;
static volatile LONG blankedFlag = 0;

void midiq_set_asleep(long long asleep) {
    InterlockedExchange(&asleepFlag, (LONG)asleep);
    InterlockedExchange(&blankedFlag, 0);
}

long long midiq_is_asleep(void) {
    return (long long)asleepFlag;
}

void midiq_mark_blanked(void) {
    InterlockedExchange(&blankedFlag, 1);
}

long long midiq_is_blanked(void) {
    return (long long)blankedFlag;
}
