#ifndef BOOT_H
#define BOOT_H

#include <stdint.h>

// Which app to trust. Saved in flash as a list of small records: each change
// adds a new one, and the newest good record is the current state.

#define MAX_TRIES 3

enum { NONE = 0, A = 1, B = 2 };

struct boot_state {
    uint8_t good;       // slot whose app has proven it works
    uint8_t trial;      // slot with a new app that hasn't yet
    uint8_t tries;      // how many times the trial app was started
};

int boot_read(struct boot_state *s);        // returns 0 if there are no records
int boot_write(struct boot_state s);        // returns 0 if it worked

// Picks the slot to start and counts the try. Returns its address, or 0 if no
// app can be trusted. Call it once per reset.
uint32_t boot_choose(void);

uint32_t boot_free_slot(void);      // where an update may go, never the good slot
uint32_t boot_min_version(void);    // updates older than this are refused
int boot_new_image(uint32_t slot);  // a complete new image is in this slot
int boot_cancel_trial(void);        // the free slot is about to be erased
int boot_confirm(uint32_t slot);    // called by the app: I work

#endif
