// SPDX-License-Identifier: MIT
// Sketch-local shim for the shared protocol header in firmware/common/.
// The single source of truth is ../common/wingman_protocol.h; do not copy it here.
#pragma once

#include "../common/wingman_protocol.h"

#ifdef __cplusplus
static_assert(sizeof(wm_imu_sample) == 12, "wm_imu_sample size");
static_assert(sizeof(wm_config) == 4, "wm_config size");
#endif
