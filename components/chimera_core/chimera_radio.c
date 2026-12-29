#include "chimera_radio.h"

#include <string.h>

#include "freertos/FreeRTOS.h"

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static char s_owner[24];

bool chimera_radio_claim(const char *owner)
{
    if (owner == NULL || owner[0] == '\0') {
        return false;
    }
    bool ok = false;
    portENTER_CRITICAL(&s_lock);
    if (s_owner[0] == '\0' || strcmp(s_owner, owner) == 0) {
        strncpy(s_owner, owner, sizeof(s_owner) - 1);
        s_owner[sizeof(s_owner) - 1] = '\0';
        ok = true;
    }
    portEXIT_CRITICAL(&s_lock);
    return ok;
}

void chimera_radio_release(const char *owner)
{
    if (owner == NULL) {
        return;
    }
    portENTER_CRITICAL(&s_lock);
    if (strcmp(s_owner, owner) == 0) {
        s_owner[0] = '\0';
    }
    portEXIT_CRITICAL(&s_lock);
}

const char *chimera_radio_owner(void)
{
    return s_owner;
}