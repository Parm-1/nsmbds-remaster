# Power-up artwork

The game decides which item exists, its timing and its position. The renderer has two observations of that game state. The world sees sprite data and the HUD sees the lower LCD. Both use [PowerArt](../power_art.h) to select artwork by item identity. Neither observation is a substitute for the other. A held item can differ from one emerging from a block.

## Where changes belong

| Change | Owner | Check |
| --- | --- | --- |
| Pack file, dimensions or reserve color correction | [PowerArt](../power_art.h) and the checked reader in [Spawn](../spawn.cpp) | Verify the original world sprite still matches the pack. Compare the reserve against the DS icon at rest. |
| World detection, animation or block occlusion | [PowerItems](../power65.h) | Inspect emergence, pause and release with the block in front and behind. |
| Native disc, paper mask or ink bounds | [ReserveSample](../reserve_sample.h) | Check empty paper, white spots, translucent edges and clipped departure. |
| Reserve identity or movement | [ReservePose](../reserve_pose.h) | Replay arrival, press and departure in both frame orders. Include similar colors as negative controls. |
| Rim, scaling or clipping | [PanelArt](../panel34.h) | Compare 75, 101 and 203 pixel badges. Check the native fallback with the pack removed. |

Keep the original image in the world slot. Prepare a separate badge only when the item has a supported reserve representation. Fire shares its image. The two mushrooms have separate corrections because their DS icons differ in brightness and hue. Apply the corrections to straight color channels and restore premultiplied alpha. Leave unsupported images empty to preserve the LCD cutout.

The [Blue Shell](../power_art.cpp) uses one local mesh and two materials. Its reserve icon uses warm highlights. Its world sprite has a neutral lip and darker underside. The DS sprite transform determines which original pixels may be restored near the HUD. A matching color by itself is insufficient.

## Cache boundaries

The observation owns the last 64 × 64 crop, its silhouette and its pose. The normal RGB32 path compares those rows directly, respecting the source stride. It ignores changes outside the crop. The draw cache also depends on badge width and the selected image's Qt cache key. A resize can reuse the observation. A pack change can redraw the same pose. No pack pointer is kept after drawing.

When adding a supported item, assign its identity and image in PowerArt, then connect only the observations that can identify it reliably. The frontend passes the pack and owns screen placement and input. It should never need an additional image argument.
