#ifndef AUDIO_INPUT_H
#define AUDIO_INPUT_H

#include <stdbool.h>
#include <stdint.h>

void audio_input_init(void);
void audio_input_start(void);
void audio_input_stop(void);
bool audio_input_read(uint16_t *samples, uint32_t *captured_ms);
uint32_t audio_input_dropped_frames(void);

#endif
