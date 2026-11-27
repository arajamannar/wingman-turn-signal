// SPDX-License-Identifier: MIT
//
// Pulls in the shared BLE protocol from firmware/common without copying it.
//
// arduino-cli compiles a copy of the sketch in a temporary build folder, so a
// relative "../common/..." path does not resolve there. The build commands in
// README.md add firmware/common to the include path instead; the relative path
// is kept as a fallback for tools that compile the sketch in place.
#pragma once

#if __has_include(<wingman_protocol.h>)
#include <wingman_protocol.h>
#elif __has_include("../common/wingman_protocol.h")
#include "../common/wingman_protocol.h"
#else
#error "wingman_protocol.h not found: add -I<repo>/firmware/common (see firmware/rear_unit/README.md)"
#endif
