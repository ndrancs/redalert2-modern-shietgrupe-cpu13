/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Independent runtime activation of the native extension layers (PLANTOMODS
* M0.2). The engine host configures each layer explicitly at the start of a
* run from the resolved effective state; nothing is derived from a cached
* first environment read. The legacy RA2_NATIVE_EXTENSIONS variable is still
* read as a strict fallback when no explicit configuration was made (test
* runs), never implicitly enabling Ares. */
#pragma once

namespace ra2port {

/* Sets the Phobos layer's state for this run: on/off and whether the frequent
* diagnostics are logged. Also clears any inherited legacy value's effect. */
void ext_configure(bool enabled, bool log);

/* Forgets the explicit configuration so the next read falls back to the
* legacy variable again (host tests; a fresh process configures at start). */
void ext_reset();

/* Whether an explicit configuration was made since the process started. */
bool ext_configured();

}  // namespace ra2port
