#ifndef ADDRESSABLE_H
#define ADDRESSABLE_H
#include <stdbool.h>
#include "volume_bar.h"

void addressable_init(void);
bool addressable_try_show(const bar_pixel_t pixels[ADDRESSABLE_LED_COUNT]);

#endif
