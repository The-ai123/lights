#include "display_status.h"
#include "config.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

static void line(char *destination, const char *source)
{
    memset(destination, ' ', STATUS_COLUMNS);
    for (unsigned i = 0; i < STATUS_COLUMNS && source[i]; ++i)
        destination[i] = (char)toupper((unsigned char)source[i]);
    destination[STATUS_COLUMNS] = '\0';
}

void display_status_format_adc(unsigned reading, char rows[STATUS_ROWS][STATUS_COLUMNS + 1])
{
    char text[STATUS_COLUMNS + 1];
    // Keep the complete pin/value in the first seven visible character cells.
    snprintf(text, sizeof(text), "%u:%4u", (unsigned)ANALOG_MONITOR_PIN,
             reading > 4095u ? 4095u : reading);
    line(rows[0], text);
    line(rows[1], "");
}

void display_status_format(unsigned mode, const char *flavor, bool swapped,
                           char rows[STATUS_ROWS][STATUS_COLUMNS + 1])
{
    (void)swapped; // Routing swaps are no longer a flavor.
    char title[STATUS_COLUMNS + 1];
    snprintf(title, sizeof(title), "MODE %u", mode);
    line(rows[0], title);
    if (mode == 2) {
        snprintf(title, sizeof(title), "M2 %.13s", flavor ? flavor : "SOLID BLUE");
        line(rows[0], title);
        line(rows[1], flavor ? flavor : "SOLID BLUE");
    } else {
        line(rows[1], mode == 3 ? "ALT BASS" : mode == 4 ? "OFF" : "RAINBOW");
        if (mode == 4) line(rows[0], "MODE 4 OFF");
    }
}
