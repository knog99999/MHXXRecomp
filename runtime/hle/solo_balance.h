// Opt-in, local only. No game data is needed at build time.
#pragma once
#include <stdint.h>

void solo_balance_init(void);
float solo_hub_factor(uint32_t quest, uint32_t species, float village_hp);
