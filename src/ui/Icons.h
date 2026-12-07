#pragma once
// Small procedurally drawn icons for the interface (no image files needed).
#include "imgui.h"

namespace fh {

enum class Icon { Coin, Soldier, Prestige, Stability, Literacy, Research, WarExhaustion, Infamy, Calendar, Factory, Swords, Infantry, Cavalry, Artillery, Count };

// draws the icon into a size x size box with its top-left corner at p
void DrawIcon(ImDrawList* dl, ImVec2 p, float size, Icon icon);
// draws the icon at the current cursor position and advances the cursor like an item
void IconItem(Icon icon, float size);

}  // namespace fh
