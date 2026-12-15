/*******************************************************************************
 * mic.h — PDM microphone level meter (CM55)
 *
 * PDM/PCM channel 3 as configured in the BSP (16 kHz). Frames of 1024 samples
 * (64 ms) are double-buffered by the ISR; the mic task turns each into an RMS
 * and peak level in dBFS. mic_latest_frame() hands out the raw PCM for audio
 * ML later (keyword spotting, sound classification ...).
 ******************************************************************************/
#ifndef MIC_H
#define MIC_H

#include <stdint.h>
#include <stdbool.h>

#define MIC_FRAME_SAMPLES   (1024U)

bool  mic_start(void);
bool  mic_ok(void);
float mic_level_dbfs(void);
float mic_peak_dbfs(void);
bool  mic_latest_frame(int16_t out[MIC_FRAME_SAMPLES], uint32_t *cursor);

#endif /* MIC_H */
