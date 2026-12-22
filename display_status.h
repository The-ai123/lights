#ifndef DISPLAY_STATUS_H
#define DISPLAY_STATUS_H

#include <stdbool.h>
#define STATUS_COLUMNS 16u
#define STATUS_ROWS 2u
void display_status_format_adc(unsigned reading, char rows[STATUS_ROWS][STATUS_COLUMNS + 1]);

void display_status_format(unsigned mode, const char *flavor, bool swapped,
                           char rows[STATUS_ROWS][STATUS_COLUMNS + 1]);

#endif
