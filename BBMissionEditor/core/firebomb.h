#pragma once
#include "native_map.h"

namespace bbmission
{
// Legacy firebomb (class67): reload expiry creates a replacement fireball.
// Already emitted/linked projectiles stay alive, as in original Update.
QString firebombReloadError(const NativeMap &map, int slot);
void changeFirebombReload(NativeMap &map, int slot, int updates);
} // namespace bbmission
