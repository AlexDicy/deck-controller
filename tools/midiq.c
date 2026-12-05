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
