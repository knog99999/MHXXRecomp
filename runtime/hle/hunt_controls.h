#pragma once
#include <stdbool.h>
#include <stdint.h>

// Host input after remapping, before the game receives its controller state.
void hunt_deadzone(int *x, int *y, int percent);
uint64_t hunt_controls_pad(uint64_t buttons, bool f5, bool blocked);
void hunt_controls_ending(void);
