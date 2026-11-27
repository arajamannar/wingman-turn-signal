// SPDX-License-Identifier: MIT
//
// Build-time override of the ESP32 Arduino core's sdkconfig.h.
//
// The core ships a prebuilt sdkconfig.h that sets the NimBLE host options for its
// own BLE library. NimBLE-Arduino compiles its own host from source and reads
// the same macros, so we adjust them here:
//   - 4 simultaneous connections (wrist L, wrist R, helmet, handlebar);
//     the core default is 3.
//   - periodic advertising sync off: unused by Wingman, and NimBLE-Arduino
//     2.5.x does not compile with it enabled on esp32 core 4.0.0.
//
// It is picked up only when this folder is first on the include path, which
// the build commands in README.md do with compiler.{c,cpp}.extra_flags=-I...
#include_next <sdkconfig.h>

#undef  CONFIG_BT_NIMBLE_MAX_CONNECTIONS
#define CONFIG_BT_NIMBLE_MAX_CONNECTIONS 4

#undef CONFIG_BT_NIMBLE_ENABLE_PERIODIC_SYNC
#undef CONFIG_BT_NIMBLE_ENABLE_PERIODIC_ADV
#undef CONFIG_BT_NIMBLE_PERIODIC_ADV_SYNC_TRANSFER
#undef CONFIG_BT_NIMBLE_MAX_PERIODIC_SYNCS

#define WM_SDKCONFIG_OVERRIDE 1
