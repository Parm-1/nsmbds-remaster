#pragma once

namespace native {
// RefreshBg3FromBottomCopyHalves repeats the upper map page above
// the origin. Tag the vertical offset with a multiple of the 512-line
// map period. This leaves normal projection and the GPU layout intact.
inline constexpr int repeatUpperPage = 1 << 20;
} // namespace native
