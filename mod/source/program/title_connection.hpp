#pragma once
#include <modrelay/transport.h>

namespace ss::connection {
#ifdef MODRELAY_NATIVE_TRANSPORT
mr_transport& transport();
#endif
// Network while the mod's own connection is up, then self is its peer
// number; always memory without the native transport (recompiled game: only
// the Hub connects).
mr_transport_mode mode();
uint32_t self();
// rx, tx and capacity serve the native transport only.
bool initialize(void* rx, void* tx, uint32_t capacity);
void install();
void tick();
}
