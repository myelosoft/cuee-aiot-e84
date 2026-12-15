/*******************************************************************************
 * radar.h — BGT60TR13C 60 GHz radar (SPI on SCB3) presence / motion (CM55)
 *
 * One chirp of 128 samples per frame at 200 frames/s (Infineon preset P0).
 * Presence = smoothed frame-to-frame energy change above a threshold; this is
 * a simple motion detector, a good base for a later DEEPCRAFT / own model.
 ******************************************************************************/
#ifndef RADAR_H
#define RADAR_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    bool     ok;           /* sensor initialised and streaming  */
    bool     presence;
    float    energy;       /* mean square of the latest chirp   */
    float    motion;       /* smoothed |delta energy|           */
    uint32_t frames;
} radar_state_t;

bool radar_start(void);                 /* creates the radar task */
void radar_get(radar_state_t *out);

/* Latest raw chirp (128 int16 ADC samples) for your own processing / ML.
 * Returns false if no new chirp since the caller's last cursor value. */
bool radar_latest_chirp(int16_t out[128], uint32_t *cursor);

#endif /* RADAR_H */
