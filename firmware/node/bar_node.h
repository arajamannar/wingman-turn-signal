// SPDX-License-Identifier: MIT
// Handlebar node: MPR121 grip pads, thumb buttons, DRV2605L haptics.
#pragma once

#include <stdint.h>
#include "wm_config.h"

#if WM_ROLE_IS_BAR
void bar_node_begin();
void bar_node_update(uint32_t now);
// Stop the MPR121 and put the DRV2605L in standby before System OFF.
void bar_node_prepare_sleep();
#endif
