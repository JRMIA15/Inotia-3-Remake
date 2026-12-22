#pragma once

#include "game_app.hpp"
#include "native_hud_types.hpp"

namespace inotia3 {

void buildNativeHudState(const native::GameApp& app,
                         LivePartyState& outParty,
                         GameUiSnapshot& outUi);

} // namespace inotia3
