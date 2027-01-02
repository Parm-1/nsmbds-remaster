# Native Linux course runtime

`g3_course --play` starts at a course entrance and runs the simulation as native C++ code. Vulkan renders the character models and terrain, composites the scene and presents one 4:3 view. The executable has no melonDS, ARM interpreter, JIT, firmware or trace dependency.

## How much of the decompilation runs on Linux?

The matching project rebuilds the original DS program. This standalone port compiles selected routines from that source for Linux. For example, it uses the [tile writers](../../src/ov000/tile_map_view_ov000.cpp), [pipe and door contact checks](../../src/ov000/tile_contact.cpp) and [movement helpers](../../src/ov010/slot_player.cpp). The [build script](port.py) connects them to native data structures. The [gameplay loop](movement.cpp) and [Vulkan renderer](../src/vulkan.cpp) are new implementations. The DS matching percentage measures the original build. Linux coverage depends on which systems have been brought over and tested.

**Current coverage** — The [linked replay](#world-8-final-bridge-and-rescue) clears 49 main-world course slots, seven in World 1, eight in World 2, six in World 3, seven in World 5, nine in World 6 and twelve in World 8. [World 1-A](#world-1-a-shark-passage), [World 2-A](#world-2-a-spinning-pads), [World 3-A](#world-3-a-water-striders), [World 3-B](#world-3-b-pipe-maze), [World 3-C](#world-3-c-jumping-fish), [World 4-1](#world-4-1-dorrie), [World 4-2](#world-4-2-seesaw-mushrooms), [World 4-3](#world-4-3-morays), [World 4-4](#world-4-4-wigglers), [World 4-5](#world-4-5-bob-ombs-and-drawbridges), [World 4-6](#world-4-6-deep-swamp), [World 4-A](#world-4-a-vines-and-wheels), the [World 4 Ghost House](#world-4-ghost-house), the [World 4 Tower](#world-4-tower), [World 4 Castle](#world-4-castle), [World 5-A](#world-5-a-pulsing-mushrooms), [World 5-B](#world-5-b-ice-fields), [World 5-C](#world-5-c-brick-bridge), [World 6-A](#world-6-a-sand-tornadoes), [World 6-B](#world-6-b-swinging-rods), [World 7-4](#world-7-4-spinning-platforms), [World 7-5](#world-7-5-bob-ombs-and-cannons), [World 7-6](#world-7-6-vine-and-clouds), [World 7-1](#world-7-1-cloud-rails), [World 7-2](#world-7-2-steerable-lift), [World 7-3](#world-7-3-giant-wiggler), [World 7-7](#world-7-7-rail-climb), [World 7-A](#world-7-a-pipe-maze), the [World 7 Ghost House](#world-7-ghost-house), the [World 7 tower](#world-7-tower), [World 7 Castle](#world-7-castle) and five [Warp Cannon courses](#warp-cannons) bring the total to **85 mapped courses**. Direct selection of the spare cannon room in 6-12 brings coverage to **86 of 86 main-world course slots**. Each slot counts once even if multiple exits work. A clear verifies a specific input sequence. Alternate paths, enemy behaviors, collectibles and presentation can still differ from the original. Use [g3_play](../play/README.md) for the full DS runtime.

### Interactive course progression

Press **Enter** after a clear to follow the exit you reached. **Home** restarts the current course. The native player goes directly to the destination. It carries form, reserve item, coins, bonus lives and the running Star Coin count. The course clock, checkpoint and local Star Coin mask reset.

### Course selector

Press **M** during live play or at a clear prompt. **Left** and **Right** cycle through available courses in map order. **Up** and **Down** switch worlds, skipping empty ones. **Enter** starts the highlighted course. **Esc** or **M** returns to play. Choosing your current course during an attempt resumes it. To leave an unfinished course for a different one, press Enter again to confirm. You keep inventory and Star Coins from the last clear and give up pickups from the unfinished attempt.

Green tiles mark clears, red flags mark secret exits and the three coin slots show your best combined collection across visits. After a clear, the selector highlights the next destination. It includes World 1-1, your current and resume courses, previous clears, and destinations reached by normal exits, secret exits and cannon launches. A direct start with `--course` bypasses locks. The spare World 6 cannon appears only after a direct start or a recorded clear. Selecting a course leaves your disk resume point unchanged until the next clear.

The [selector](selector.cpp) reads the 85 playable map nodes in the order generated from the decompilation. It rebuilds availability on opening and uses the existing Vulkan display path for a 256 × 192 menu. Gameplay stops while the window waits for events. Navigating the menu reads no course data from the cartridge. The selected course loads on confirmation.

### World route map

Press **M**, then **Tab** to see the highlighted world. Follow the gold arrows with the direction keys. White roads are open, dotted paths are closed and orange paths lead to [Star Coin gates](#star-coin-gates). Coral dots are intermediate stops. At a green pipe, press **Enter** to travel to its partner. At a course, **Enter** uses the same rules as the list.

* After clearing 1-4, start at 1-5. Press **Left** to reach the junction, then **Down** to inspect the gate to 1-A.
* After the normal exit in 2-A, highlight 2-A in the list and press **Tab**. Press **Right**, **Enter**, then **Up** to reach World 2 Castle through the pipes.

Press **Tab** again to return to the list and change worlds. At a junction or pipe this returns to the last highlighted course. The spare cannon room in 6-12 has no map node and stays in the list.

This static view covers 85 courses and 30 intermediate stops across eight worlds. The build reads positions, directions and path reveals from the [original map tables](../../src/ov008/world_map_scene.cpp). The player checks normal and secret exits separately when you open the map. It keeps junctions on through routes and omits dead ends that only serve unsupported activities. The map waits for input while idle.

### Star Coin gates

Press **M** and select a gold coin tile. **Enter** asks whether to spend five Star Coins. Press **Enter** again to open the path or **Esc** to cancel. Buying the path keeps the selector open. Press **Enter** on the unlocked course to play. **M** returns to the current attempt. A purchase leaves your resume point, inventory and earned coin history intact.

The coin icon shows all Star Coins earned on completed courses. **LEFT** shows what you can still spend after a purchase. Recollecting a remembered Star Coin never increases this balance. With `--progress`, the purchase is saved immediately. If the write fails, the path stays closed and your balance stays intact. Resolve the problem and press Enter to retry.

| Course | Cartridge slot | When the board appears |
|---|---|---|
| 1-A | 1-6 | Clear 1-4 |
| 3-A | 3-4 | Reach World 3 |
| 4-A | 4-7 | Clear World 4 Tower |
| 5-A | 5-5 | Clear 5-1 |
| 5-B | 5-6 | Clear World 5 Tower normally |
| 6-A | 6-7 | Reach World 6 |
| 6-B | 6-8 | Clear the second World 6 Tower |

The [build script](port.py) extracts the seven course gates, their prices and approach paths from the [decompilation](../../src/ov008/world_map_scene.cpp). The selector skips gates leading to Toad Houses. It calculates the spendable balance from earned Star Coins and purchased paths when you use the selector. The gameplay loop keeps its original collection counters.

### Native course saves

Use the same command to start a new campaign or continue the last one. Choose a different filename for another player.

```sh
build/linux/course/g3_course --rom "$rom" --play --progress player1.g3progress
```

The player writes the file when you clear a course, before the Enter prompt. Once the title says **Saved**, you can quit. The next launch starts at the destination entrance with your form, reserve item, regular coins, bonus lives, death count and earned Star Coins. The final castle resumes at its own entrance. Mid-course checkpoints and temporary changes to blocks stay in memory for the current attempt.

Add `--course 7-4` to revisit a course using your saved inventory. Your next clear becomes the new resume point. Without `--progress`, play stays in memory. Scripted routes, headless benchmarks, finite frame counts and custom entrances cannot use a progress file.

**If saving fails**, the game stays open. Check the terminal, fix the problem and press **S** at the clear prompt. Keep the file in a writable directory. The player creates an adjacent `.tmp` file exclusively, closes it, checks that the previous record is unchanged and renames it into place. If a crash leaves a temporary file, close all players and move the temporary file aside before retrying. A changed or damaged record is never silently reset. Use a different filename to start fresh.

The [native format](progress.cpp) is separate from the DS player's `.g3.sav`. Both versions use a 124-byte little-endian record for the USA A2DE cartridge. The first purchase upgrades a version 1 file to version 2. Byte 14 holds the seven path flags in table order, starting at the low bit. Earlier players cannot read version 2 files. It stores normal and secret clears and three Star Coin bits per course, plus a CRC-32 for accidental corruption. The selector uses these flags even when progress is kept only in memory.

```sh
build/linux/course/g3_course_progress_tests "$rom"
build/linux/course/g3_course_selector_tests "$rom"
```

The [selector tests](selector_tests.cpp) check each gate and replay the 1-4 clear, 1-A purchase and 1-A clear. The [progress tests](progress_tests.cpp) cover corrupt and partial files, blocked purchases, concurrent writers and both exit types. With a cartridge they save after 1-1, reopen the file, and compare all 2,956 updates of 1-2 with uninterrupted play before checking the saved destination in 1-3.

### Revisiting a course

Start with `--play --course 7-4` and follow the normal flags through **7-4 → 7-5 → 7-6 → 7-4**. The native player remembers which Star Coins you earned in each course for the rest of the session. **Home** before a clear discards this attempt's pickups. **Home** after a clear keeps the earned Star Coins for the replay. Use [native course saves](#native-course-saves) to keep this progress when you quit.

The [save code](../../src/main/save_blocks.cpp) combines three bits per course. The port keeps those bits separate from the checkpoint snapshot and the pickups on this visit. The [Star Coin actor](../../src/ov054/star_coin.cpp) uses the cartridge's alternate model for a previously earned coin. It disappears on contact without the normal rise and fall. Interactive play loads both models once for courses with Star Coins so replaying requires no extra upload.

The exit report's `star_mask` and `star_coins` describe this attempt. `total_star_coins` counts distinct coins across courses, including new pickups in the current attempt. The [ROM test](core_tests.cpp) plays the World 7 loop twice. Both laps collect the same eight Star Coins. The regular coin count rises from 40 to 80.

### Normal and secret exits

| Start | Normal clear | Secret clear |
|---|---|---|
| World 2-A (`2-7`) | World 2 Castle via the map pipes | World 2 cannon to World 5 |
| World 3 Ghost House (`3-7`) | World 3 Castle | World 3 cannon to World 6 |
| World 5 Ghost House (`5-8`) | 5-4 | World 5 cannon to World 8 |
| World 7 Ghost House (`7-9`) | 7-2 | World 7 Tower |
| 7-5 | 7-6 | World 7-A (`7-8`) |
| 7-6 | Back to 7-4 | 7-7 |

The [map code](../../src/ov008/world_map.cpp) focuses on a node when a path opens. The [build script](port.py) reads both focus indices for every course in the [map tables](../../src/ov008/world_map_scene.cpp). The port uses that focus as the next destination. For a pipe it follows the connection to the course beside the other end. A cannon reads the world number from its actor. The 192-byte lookup table adds no per-frame map traversal. The build checks the destinations against the ungated paths revealed by the map tables. The [Mini Mario castle exits](#mini-mario-castle-exits) use the alternate destination. The animated map and Toad House gates remain incomplete. Some secret flags still need playable routes.

[Live play](course_session.hpp) retains the validated cartridge in memory and prepares the next course on Enter. Its reachable rooms and actor poses stay resident for pipe and door transfers. During a course change, the simulation restores the old cells and the renderer replaces the model bank. The player resets the frame deadline after loading. Timed replays still prepare the specified course chain up front and release the cartridge before timing.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 2-7
build/linux/course/g3_course --rom "$rom" --play --course 7-5
build/linux/course/g3_course_tests --verify-progression "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-progression "$rom" --scale 4 --compact
```

The Vulkan checks play through both exits in Worlds 1-2, 2-A and 7-5, launch from the World 2 cannon and continue through 1-1 and 1-2. They also follow the three normal exits in the World 7 loop. All twelve destination frames must match an independent renderer initialized for that course. On returning to 7-4 the tests move the camera to a Star Coin and check that changing only its model changes the image.

The full ROM test (`g3_course_core_tests "$rom"`) replays the 49-course rescue run twice in lockstep. It compares the live player and camera with the preloaded run at every update and checks every live actor draw against the current model bank. This catches missing poses such as crouching and sliding in World 5 Castle that earlier courses could supply in a preloaded run.

## Normal course order

Run `build/linux/course/g3_course_core_tests --course-order` to list the 49 course slots and map nodes in the linked replay without a ROM or graphics device. Cartridge slots start at one and nodes start at zero.

The [build script](port.py) follows the first forward exit at each junction in the [world map tables](../../src/ov008/world_map_scene.cpp), skips junctions without a course and uses the normal castle exit from `ComputeNextWorldIndex`. It resolves each course’s first area against the [cartridge tables](../../src/main/course_table.cpp). The build checks the ordinary reveal destination against each successive course in this list.

| World 5 node | Cartridge slot | Course | Linked replay | Total ticks |
|---:|---|---|---|---:|
| 1 | 5-1 | Snowfields | `snow-run` | 88,509 |
| 3 | 5-2 | Ice cave | `frost-run` | 91,604 |
| 5 | 5-9 | Tower | `tower5-run` | 98,231 |
| 7 | 5-3 | Ice hills | `glide-run` | 100,560 |
| 8 | 5-8 | Ghost House | `manor-run` | 105,504 |
| 10 | 5-4 | Moving mushrooms | `caps-run` | 114,351 |
| 11 | 5-10 | Castle and Petey Piranha | `petey-run` | 120,259 |

Press Enter after the time bonus to continue. The [World 5 Ghost House](#world-5-ghost-house) normal flag leads to [5-4](#world-5-4-moving-mushrooms), then to [World 5 Castle](#world-5-castle-petey-piranha). The normal castle exit leads to node 2 in [World 6](#world-6-1-cliff-ledges), followed by [6-2](#world-6-2-tides-and-pipe-launchers) at node 4, the [first World 6 Tower](#world-6-first-tower) at node 5, [6-3](#world-6-3-rolling-logs) at node 6, [6-4](#world-6-4-firebars) at node 7, the [second tower](#world-6-second-tower-and-6-5) at node 8, 6-5 at node 10, [6-6](#world-6-6-spin-platforms-and-pipe-cannons) at node 11 and [World 6 Castle](#world-6-castle-monty-tank) at node 12. The normal castle exit leads to [World 8-1](#world-8-1-graveyard) at node 1, followed by [8-2](#world-8-2-cistern) at node 2, the [first tower](#world-8-first-tower) at node 3, [8-3](#world-8-3-moray) at node 4, [8-4](#world-8-4-scuttlebugs) at node 5, the [first castle](#world-8-first-castle) at node 6, [8-5](#world-8-5-balancing-platforms) at node 7, [8-6](#world-8-6-volcano) at node 8, [8-7](#world-8-7-brothers-and-lifts) at node 9, [8-8](#world-8-8-eruptions) at node 10 and the [second tower](#world-8-second-tower) at node 11. The [alternate lift](#world-5-ghost-house-lifts) is playable separately. Use [interactive play](#interactive-course-progression) to continue from optional courses and secret flags outside this replay.

Run `build/linux/course/g3_course_core_tests --coverage "$rom"` with the USA cartridge to reproduce the counts without a GPU. The test records the actual course at each successful exit before loading the next one. It separately loads all 176 areas using the cartridge tables and reports distinct cleared slots per world. A course with several areas counts once. The result measures route coverage. The map, menus, saves, audio and second display need separate checks.

**Playtest scope** — Start with World 1-1. Walk, run, chain jumps, stomp Goombas and hit blocks. Green Koopas walk off edges and red Koopas turn back. Stomp one to leave a shell, then touch it to kick it. Sliding shells rebound at walls and can knock out Goombas and other Koopas. A power-up block gives a mushroom when small and a fire flower when powered up. Super and Fire can break plain bricks and survive a hit. The playtest also handles multi-coin blocks, stars and 1-Up pickups. Falling or taking an unprotected hit while small restarts the attempt.

### Fire Flower and fireballs

In World 1-1, collect the Mushroom and strike the power-up brick above the low passage past the pipe. Jump back onto the pipe and across to the Fire Flower. Press Run to shoot. Hold Run to keep running, then release and press again to fire a second shot. Up to two fireballs can be active.

```sh
build/linux/course/g3_course --rom "$rom" --play --route fire --frames 3040 --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-fire "$rom" --scale 4 --compact
python3 renderer/course/benchmark.py --rom "$rom" --route fire --scale 1 --compare-redraw --runs 4
```

The controller replay collects the flower on update 1,114 and fires on updates 1,220 and 1,245. It takes the underground pipe and earns a 1-Up at the flag with 29 coins, two stomps and no damage. Use `--native-route fire` with the [melonDS comparison](../play/benchmark.py) to send both programs the same inputs. The benchmark checks the native finish and repeatability within each player. Matching inputs alone cannot establish identical gameplay.

[SlotPlayer::AdvanceAddProjectile](../../src/ov010/slot_player.cpp) locks the firing direction before the turn and tests frame four before advancing the animation. The cartridge loader samples joint 11 for that frame. The player uses five resident poses for the 20-frame clip. Movement on the ground can end the follow-through at frame five, and airborne shots can return to falling at frame ten. A blocked launch consumes the attack. Effects, slope bounces and enemy-specific damage still need comparison with the DS.

**Airborne stomp chains** — Bounce across enemies without landing. The eighth ordinary hit and every subsequent hit award a 1-Up. Lakitu and the Hammer, Fire, Boomerang and Sledge Bros. use the shorter reward table on their own hit, starting at five. A normal sixth hit after a fifth-hit Sledge Bro still needs two more hits for another life. Kicking a resting shell counts toward the player's chain. Enemies hit by that moving shell count toward the shell's separate chain.

Landing, wall jumping, starting to swim, grabbing a net, vine or overhead bar, and starting a room reset the player's chain. Boss hits and bouncing on a giant Dry Bones skip the ordinary reward. [The tests](core_tests.cpp) check nine consecutive Goomba rebounds, a mixed chain with a shell kick, and a return to the ground. The World 5 Castle and World 8-1 replays each reach five. Both exits in World 7-5 reach four. The linked World 8-7 route reaches four with a shell kick where the standalone replay peaks at two.

**Star power and downhill slides** — Each has its own hit counter. The same fifth-hit and eighth-hit reward tables apply. While invincible, a player who slides into an enemy gets credit only on the Star counter. A new slide starts at zero, even after an earlier slide earned a life. The World 2-3 sewer route hits five Koopas in one slide. In World 5-3, hold Down on the ice to chain six hits. The controlled tests extend those chains to the 1-Up threshold.

The [Star pickup](../../src/ov010/content_object.cpp) supplies a 600-update timer. Picking up another Star refreshes that timer and preserves the chain until the [player update](../../src/ov010/slot_player.cpp) clears it during the last ten updates. The [World 8-4 test](#world-8-4-scuttlebugs) follows a separate path to check the countdown and three enemy contacts. The [build script](port.py) checks all three player counters against the score tables.

**Carrying shells** — Stomp a Koopa or Buzzy Beetle. Touch the resting shell with Run held (X or Left Shift) to pick it up. Release Run to throw it in the direction you face, or touch it without Run for an immediate kick. A held shell can absorb one contact with a Goomba or another Koopa. It can also wake up in your hands.

[KoopaTroopa](../../src/ov010/koopa_troopa.cpp) pauses the recovery timer for its remaining duration if more than 96 updates remain at pickup. Once the countdown drops below 96, the shell shakes. [SlotPlayer](../../src/ov010/slot_player.cpp) locks the throw direction on release and launches on frame 5, or frame 12 while swimming. The shell inherits half your horizontal speed when moving in the throw direction. The player keeps facing the throw direction through the follow-through, even if you reverse direction.

[Models](models.cpp) loads the original pickup, idle, walking and throwing animations for both player sizes when a course has shells or a jump board. Rooms with water and a carryable object also enable the paddle and swimming throw animations. Stationary pickups start on animation frame 6.

The cartridge loader samples the [hand joints](../../src/ov011/character_model.cpp) once and shares 116 fixed-point offsets across rooms. The simulation and renderer use the same animation key. Pickup and the standing throw use one hand, while the other clips use the midpoint between both hands. A throw starts from the last held position and moves six pixels forward if there is room. Headless simulation needs no Vulkan device, and play needs no per-tick joint decoding or mesh upload. Pose blending, walking cadence on slopes and wall contacts still need comparison with the original.

**Shell chains and 1-Ups** — A kick or throw starts a sliding shell. The eighth enemy hit with that shell earns a 1-Up. Each subsequent hit earns another until the shell stops. Bouncing off a wall preserves the count. Stomping the sliding shell resets it. Two sliding shells that collide both fall away and the longer chain gets credit.

The [build script](port.py) checks the chain limit against the 1-Up index in [ReactiveObject](../../src/ov000/reactive_object.cpp). The [native simulation](movement.cpp) checks enemy contacts after removing offscreen actors, only when a shell is sliding or held and a target exists. It accepts one hit per attacking shell per update and uses the existing flipped pose for defeated Koopas. The native player handles the extra lives. Intermediate score popups and contacts with other enemy families remain incomplete.

**Paratroopas** — The [course loader](course.cpp) reads the motion, initial direction and acceleration fields from each placement. [KoopaTroopa](../../src/ov010/koopa_troopa.cpp) uses the direction field for left or right on hopping and horizontal paths, and up or down on vertical paths. When the field is zero the starting direction depends on the player. A vertical patrol still faces the player horizontally when it spawns.

Horizontal and vertical patrols move before changing velocity. They cruise at one native pixel per update and take 128 updates to reverse, with a 48-update hold at each end. The first hold lasts 24 updates unless the patrol accelerates from rest. The [build script](port.py) reads the wing animation lengths and initial turn frame from the decomp. A horizontal patrol starts its 17-update turn animation eight updates before it stops. A stomp during the turn uses its movement direction. The Vulkan renderer reuses the existing wing poses.

**Multi-coin bricks** — The first hit starts a 200-update window. Keep hitting the brick to get one coin per hit, including the tenth. The first strike after the window closes spends the brick. With fewer than ten previous hits it gives one last coin. With ten or more it releases a mushroom, even when the player is already Super.

The [build script](port.py) reads the duration from [CountdownTimer](../../src/ov010/countdown_timer.cpp) and the bonus threshold and slot count from [AddStrikeAtTile and ResolveTileStrike](../../src/ov000/reactive_object.cpp). [Stage::strike](movement.cpp) checks the elapsed actor updates only when a brick is hit. Changing display resolution or rendering the same frame twice has no effect on the countdown.

The [coverage test](core_tests.cpp) drives three World 1-1 runs from the entrance. After picking up the mushroom, the player lands on three blocks below a multi-coin brick. Jumping every 20 updates produces ten coins and a mushroom. Skipping the tenth jump gives nine coins and a final coin instead. Jumping one update early gives an eleventh coin before the mushroom. A separate test without a ROM covers neighboring bricks, transformation pauses and restarting the course.

The active 4:3 view shows the coin count and time remaining. Every 100 regular coins earns a 1-Up. The clock runs through power changes and pauses during pipe and door transfers. Running out of time costs an attempt even when powered up. Regular coins and earned 1-Ups survive a death. Home restores the form and counters from the start of the current course. Timed levels start with the time specified by the starting area.

The World 1-1 route descends into the underground room and takes a side pipe back to the surface. Where the DS switches the gameplay display, the port keeps the action in the same 4:3 view. A Super jump can break two adjacent bricks and release both coins resting on top. Regular coins, the three Star Coins, spent blocks and power state survive room transfers. An attempt from the course entrance resets local Star Coins. The first is above ground, the second is in the cave and the third is under bricks to the left of the return pipe. Restarting restores both rooms. Ordinary pipe transfers select the destination entrance, camera view and backgrounds. Active enemies, loose items and projectiles reset on transfer.

The route continues up the final staircase to the flagpole. The port reads the goal in the active view, scores the grab height, lowers the flag and runs the player toward the castle. Reaching the top before grabbing the pole earns a 1-Up. During the celebration each remaining second earns 50 points. The port waits at the castle during manual play.

**Continuing into World 1-2** — Press Enter at the first castle. The game skips the world map and carries your form, regular coins, bonus lives and death count into the next course. The clock and local Star Coin mask start fresh. With Super or Fire you break through the opening brick and fall into the coin shaft. Jump back up through the opening. As Small, you land on the bricks. To start there directly with no carryover, use `--play --course 1-2`.

The two seesaws tilt under the player. Cross the first by running along the top of the brick arch and landing on the left edge of the board. Jump off the second before the low ceiling. Take the lower side pipe to the surface and climb the steps to the flagpole. Press Enter here to continue to 1-3. For the [secret exit](#world-1-2-secret-exit), stay on the second seesaw.

**Crossing World 1-3** — Start with `--play --course 1-3` or carry progress from World 1-2. Run and jump between the orange mushroom caps. You can land on their sloping edges, ride them up and down and jump off while they turn. For the high path, land on the blue spinning pad and press Jump again to launch. Steer during the glide. While descending, release Left and Right and press Down to dive onto the second pad. Launch again and dive onto the pink spring mushroom to reach the high Star Coin. You can also stay low and cross the rocking platforms. Press Enter at the third castle to start the tower. Home restarts the current course and Escape quits.

**Climbing the tower** — The cartridge assigns the tower to slot 1-7. Start directly with `--play --course 1-7` or use `--route ascent` to watch the climb from World 1-1. Ride the stone lift, jump up through the one-way ledges and let the sliding walls open before jumping between them. Cross the corridor under the retracting blocks, then climb the left ledges. The route bounces off Dry Bones and jumps to the first Star Coin on the right. The shorter `tower` replay stops here. The `ascent` replay continues up the moving steps, crosses the checkpoint and collects the high Star Coin. It skips the second Star Coin behind a door. The flying question block is still missing. The walking and collapse animations use sampled poses. The detached skull has no separate physics yet.

**Tower side room** — After the first Star Coin, head left to the green launch pipe. Stand near the middle and hold Down. Steer left near the top of the launch and hold toward the wall to slide. Jump to kick away or slide down to collect the coins that appeared after the launch. Stand in front of the door and hold Up without moving sideways. Jump across the moving blocks to the second Star Coin, then use the door on the right to return. The `vault` replay stops on your return. Both doors lead to other views of the same area.

**Hidden passage** — Jump through the upper right gap above the return door. See the [Tower passage replay](#world-1-tower-hidden-passage) for the return pipe and boss fight.

**Upper tower** — The `spire` replay continues from the return door. Climb the moving steps to the right of the first launch pipe for the third Star Coin. Wait for the blocks overhead to open, then jump through the gap. Jump again as each pair closes beneath you. Climb the ledges on the right, jump onto the second green pipe and press Down. The launch takes you to the boss door. This is where `spire` stops.

**First tower boss** — Stand still at the red door and press Up. You drop into a separate room. When the boss starts moving, jump so you land on his exposed head. Stay clear of the shell while he guards. Three stomps win the fight. If you die, the checkpoint returns you to the tower with the Star Coins you had at the flag. Press Enter after the boss escapes to carry your progress into World 1-4.

To practice just the fight, use `--play --course 1-7-2`. A direct start has a fresh timer and no earlier checkpoint. The simulation uses [the original actor's](../../src/ov028/koopa_jr.cpp) chase speeds and acceleration tables. It covers the first tower variant. It uses a local timer for long chases. Turn timing, shell contacts and sampled animation poses are approximate. Later boss variants are unfinished.

**World 1-4** — Use `--play --course 1-4` for a fresh start. Run across the first slopes and jump before the edge of the pit. Time the next jump to land on the hopping Koopa. A stomp removes its wings. Jump up through the brick column and take the high path past the checkpoint. The `ridge` replay demonstrates this route. The [Mini pipe route](#mini-mario-pipes) visits the first Star Coin room. The [three-coin route](#all-three-star-coins-in-world-1-4) also visits the second bonus room. Enemy generators and other paths still need work. Press Enter at the castle to continue.

**World 1-5** — Start with `--play --course 1-5` to practice the spring platforms. Tap Jump as you land to bounce higher. Standing on one pulley lift raises the opposite lift. Jump away before the pair starts to fall. After the checkpoint, pass through the ring to start the timed red coins. The `sky` replay takes the normal route, collects the first two Star Coins and finishes at the castle. The [`sky-stars` replay](#world-1-5-spring-bonus) takes the ceiling pipe for the third Star Coin. Press Enter after the clear to continue into the World 1 castle.

**World 1 castle** — Use `--play --course 1-8` to start in the main hall. The cartridge reserves slot 1-8 for this castle. Let a tightrope sag under your weight to get a higher jump. Time the crossing between moving spikes, watch for Lava Bubbles and jump on Dry Bones to cross the last gap. A fall into lava costs an attempt in every form. The checkpoint works on retries. The `castle` replay collects the second Star Coin and stops at the red door. Stand still at the red door and press Up to enter the fight.

**Bridge fight** — Use `--play --course 1-8-3` to practice without the hall checkpoint. Run right and jump onto the bridge. Wait for the boss to land and roar. Sprint right, jump over him, release Jump, then jump again to land on top of the red switch. Hitting the side leaves the bridge intact. The switch clears the bridge one tile at a time, the boss falls into the lava and the remaining time converts to points. A death after entering from the hall sends you back to its checkpoint. Press Enter after the clear to start World 2-1 with your current form, coins, bonus lives and Star Coin total.

The [native encounter](bridge.cpp) uses the room's actors, the switch event link and the original models from your ROM. The verified route uses Small form. Patrol and attack timing away from that route, the camera, the opening scene and the victory sequence are approximate. Some platforms, effects and alternate combat outcomes are missing.

**All three castle Star Coins** — The `castle-stars` replay starts at the hall entrance. For the first coin, wait for the moving stones to separate, jump into the gap and hold Right against the smooth side of the right stone. Press Jump again to kick left. The checkpoint banks this coin. Cross the moving platforms to the second coin. Let the last rope sag, jump and hold Up under the hanging pipe. Collect the third coin on the right side of the bonus room. Return to the pipe on the left and hold Down to rejoin the hall.

**World 2-1** — Start with `--play --course 2-1` or continue from the first castle. Jump over Pokeys and the Spiny, ride the moving platforms and wall kick onto the ledge beyond the checkpoint. If you land in quicksand, jump promptly. Once your centre sinks below the surface, the jump is shorter. Take the horizontal pipe on the right to the flagpole area. Press Enter after the clear to continue into World 2-2.

The [desert simulation](desert.cpp) reads the enemies and platform paths from the cartridge. The player and enemies use the same moving surfaces. Each Pokey has a separate collision box for each swaying segment. All sizes share two resident meshes. The Vulkan vertex shader rotates each segment, and the platforms share the pulley lift textures. The tested route uses Small form, collects the first Star Coin and takes the normal exit. Separate checks cover both Mini pipe openings. Collecting the bonus room coin, some block rewards and attacks that break off individual segments still need work.

**Checkpoints** — When the flag appears, the game remembers which Star Coins you have collected. After a death you return to the checkpoint in Small form with a fresh clock. Regular coins and earned lives carry over. Star Coins collected after the flag reappear. Home clears the checkpoint and restores the current course's starting state. The port supports ordinary retry entrances in the same view as the flag. The single-screen flag animation follows the player for 48 ticks and arcs toward the bottom edge over 64 ticks.

Some shell contacts, Piranha Plant variants, other enemies and objects, Mega Mario outside the 7-5 bonus room, the other reserve powers, special and path-based pipes, fireworks, map animation, later progression, the full score and inventory displays, audio, DS save compatibility and the second screen still require the [ROM player](../play/README.md). The port counts bonus lives and deaths separately. It has no game-over screen. The camera, actor activation, animation, some contacts and item behavior are approximate. Backtracking can miss an enemy that should reappear.

### Mini Mario castle exits

Finish World 2 Castle in Mini form to open **4-1**. Finish World 5 Castle in Mini form to open **7-1**. Other forms open **3-1** and **6-1** respectively. Press Enter after the clear to travel, or M to inspect the destination. The selector remembers both exits if you clear the same castle both ways.

* **World 2 Castle** — Start with `--play --course 2-9`. In the second room, swing the chain back and forth to land above the low passage. Hit the right question block and collect the blue mushroom. A normal jump on the boss bounces you away. Ground pound the exposed head twice, then take the key.
* **World 5 Castle** — If you have a Mini Mushroom in reserve, press R during the fight and catch it before the clear. The cartridge test starts with a stored mushroom and releases it on update 4,801. It checks the destination after serializing and reloading progress.

The 6,151-update [World 2 replay](mini_castle.hpp) starts in Small form. It uses ordinary controls and collects the mushroom in the castle. Run the replay and check both exits with a matching USA cartridge.

```sh
build/linux/course/g3_course --rom "$rom" --play --route mini-castle
build/linux/course/g3_course_selector_tests "$rom"
build/linux/course/g3_course_tests --verify-mini-castle "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-mini-castle "$rom" --scale 4 --compact
```

The build reads Mini movement and collision tables from the decompilation. [ComputeNextWorldIndex](../../src/ov008/world_map_scene.cpp) supplies both castle destinations. The port uses its existing clear flags and 124-byte progress record. Older builds cannot load a record while Mini is active or stored. Some Mini Mario enemy interactions remain incomplete.

### Mini Mario pipes

Start **World 1-4** in Small form. Just past the narrow pipe, hit the question block on the right and catch the Mini Mushroom. Go left through the low passage, hop onto the narrow rim and press Down. In the bonus room, run right along the bottom, jump and kick off the far wall to reach the first Star Coin. Return along the bottom to the starting ledge. Get a running start, jump onto the shelf and hold Right to enter the return pipe.

The [mini-pipe replay](mini_pipe.hpp) does this from the ordinary entrance, takes the low route to the third Star Coin and clears in Mini form. The 4,556 updates use only direction, Run and Jump. The progress check saves both coins and starts 1-5 in Mini form. The second Star Coin is in a different room.

```sh
build/linux/course/g3_course --rom "$rom" --play --route mini-pipe --window-height 720
build/linux/course/g3_course_selector_tests "$rom"
build/linux/course/g3_course_tests --verify-mini-pipe "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-mini-pipe "$rom" --scale 4 --compact
```

The loader uses a one-tile opening for [short entrances](../../src/main/course_entries.cpp). The [tile probes](../../src/ov000/tile_contact.cpp) select the direction and require Mini form. The [pipe actions](../../src/ov010/slot_player.cpp) center vertical entries and distinguish a short exit from an exit at the end of a path. World 2-4 puts the opening and arrival in different views. World 7-8 lets Mini travel along the same path in both directions.

[Contact tests](selector_tests.cpp) position Small and Mini Mario at 20 openings in 13 courses. They check access and the destination coordinates for all four directions. World 1-4 and [World 2-4](#world-2-4-secret-exit) have complete replays through a Mini pipe. The other routes and exact DS timing still need comparison.

### All three Star Coins in World 1-4

Run `--play --route ridge-stars` to see all three rooms from a fresh Small Mario start. The [5,701-update replay](mini_pipe.hpp) uses ordinary movement, Run and Jump. The first 2,491 updates match `mini-pipe`.

1. Get the first Star Coin as Mini Mario, then return to the surface. Past the pit, hit the middle question block in the row of three. Catch the Super Mushroom.
2. Ground pound the two bricks beside the sideways pipe. Hold Left to enter it. In the bonus room, hit the rightmost brick from below to reveal the P Switch. Jump on the switch and use the temporary brick steps to run back left for the second Star Coin.
3. Return through the pipe on the right. This skips the checkpoint. Go left over the hill and turn back to run downhill. Hold Down as the ground levels out to coast through the low tunnel. Take the third Star Coin, crouch through the tunnel again and take the high path to the flag.

The [cartridge test](core_tests.cpp) checks the hidden switch, the conversion of coins and bricks, both crouches and the four pipe trips. Leaving with the P Switch active restores surviving tiles in the cached room. The struck block stays spent until restart. The [loader](course.cpp) indexes affected cells once. The player only changes those cells when the switch changes state or the player leaves before expiry.

```sh
build/linux/course/g3_course --rom "$rom" --play --route ridge-stars --window-height 720
build/linux/course/g3_course_core_tests --coverage "$rom"
build/linux/course/g3_course_tests --verify-ridge-stars "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-ridge-stars "$rom" --scale 4 --compact
python3 renderer/course/benchmark.py --rom "$rom" --player build/linux/course/g3_course --route ridge-stars --scale 1 --runs 2
```

The benchmark checks the final form, goal, pipe count, Star Coins, checkpoint and timer for each route. Both Vulkan checks compare against the native full redraw path. Exact timing and visual agreement with the DS still need independent verification.

### Running on water as Mini Mario

Keep moving to cross the water. You can walk, run or jump off the surface. Once you stop, the eighth stationary update releases your footing and you start to sink. Ground pound from the air to dive through the surface.

The [player logic](movement.cpp) uses the same unrounded water height as swimming. It checks the feet before the tide moves. The build reads the stop timer from [SLOT_PLAYER_FLAG_CLEAR_FRAMES](../../include/ov010/slot_player.h). The contact and release rules follow [FlagTinyOutsideWater, RefreshSurfaceFlags and AdvanceGroundStopped](../../src/ov010/slot_player.cpp).

Run `build/linux/course/g3_course_selector_tests` for the isolated movement checks. Pass `"$rom"` to also enter **3-1** and **6-2** with Mini form restored from native progress. These checks cover the beach and the moving tide. Static water tiles without a course water level and exact DS timing still need separate checks.

### Reserve items

Collect a mushroom while Super or Fire, or a Fire Flower while already Fire, to store the spare. A Fire Flower replaces a stored regular mushroom. Collecting a second Mini Mushroom in Mini form stores it, replacing a regular mushroom or flower. A mushroom leaves the stored flower in place. The reserve survives damage and travels with you to the next course. Home restores the reserve you had when you entered this course.

The Linux gameplay view shows the stored item between the counters. **Press R** after the 22-update storage animation to release it. After 35 updates the item appears above the player. It follows you during its opening animation, then falls straight down. Stay underneath to catch it or step aside to let it land. A released mushroom moves across the ground and a Fire Flower stays put. The slot can fill again if you catch a power you already have.

The [portable simulation](movement.cpp) handles the action independently of the keyboard and graphics backend. The [build script](port.py) reads the box timers from [SubScreenPanel](../../src/ov000/sub_screen_panel.cpp) and the drop duration from [ContentObject](../../src/ov010/content_object.cpp). The [draw list](models.cpp) uses the existing item sprites and palette. The single-view indicator stands in for the original touch panel. The full panel, touch interaction, other powers and overflow points still need work.

The [World 1-1 test](test_scene.hpp) earns the multi-coin brick's bonus mushroom, catches it twice, takes damage and spends the reserve to grow again. The coverage command checks the simulation without a GPU. The Vulkan check compares every update with a full redraw.

```sh
build/linux/course/g3_course_core_tests --coverage "$rom"
build/linux/course/g3_course_tests --verify-reserve "$rom" --scale 4 --compact
```

## Build and run

Use the [renderer dependencies](../README.md), SDL2, Python 3.9+ and OpenSSL development headers (`libssl-dev` on Debian). From the repository root run

```sh
cmake -S renderer -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DG3_COURSE=ON
cmake --build build/linux -j4
ctest --test-dir build/linux --output-on-failure
rom="/path/to/game.nds"
build/linux/course/g3_course --rom "$rom" --play --course 1-1
```

Use the matching uncompressed USA A2DE dump. The program checks its contents against the project's `nsmb_usa.sha1` before invoking original code that trusts the cartridge's object streams. It reads assets into memory and never writes to the ROM or a save.

| Control | Action |
| --- | --- |
| Left and Right | Move. Hold toward a side pipe to enter |
| Down or Up | Press Down on a pipe or hold Up when jumping against a ceiling pipe |
| Down in midair | Release Left and Right and hold Down for five ticks to ground pound. Up cancels the dive. Super and Fire can break plain bricks from above |
| Down while gliding | Release horizontal input and press Down while descending for a spin dive. The dive continues until contact |
| X or left Shift | Hold to run. Press to throw a fireball in Fire form |
| Z or Space | Jump. Release early for a short hop |
| Enter | Continue after a [normal or secret clear](#interactive-course-progression) |
| R | Release the [reserve item](#reserve-items) shown between the counters |
| Home | Restart the current course at its entrance |
| M | Choose a course or open a [Star Coin gate](#star-coin-gates) |
| Tab in selector | Switch between the list and the [world route map](#world-route-map) |
| S | Retry a failed [native save](#native-course-saves) at the clear prompt |
| P | Pause or resume |
| C | Tint terrain with the base solid flag (`0x10000`) |
| F11 | Toggle full-screen with 4:3 framing |
| Escape | Cancel a gate purchase, close the selector or quit during play |

Use `--fullscreen` for the desktop resolution or `--window-height 720`, `1080`, `1440` or `2160` for a 16:9 window. The [complete 4:3 view](../README.md#display-modes) fits inside it with black bars. The default `--scale 1` keeps all original 256 × 192 pixels. `--scale 2` through `12` increase internal character resolution. A 4K display does not require a high internal scale.

At higher scales the interactive renderer keeps the scenery at 256 × 192 and shades each changed region at native resolution. The detailed actor layer covers occupied 8 × 8 tiles. On windows with [tile comparison](#reduce-window-shading-during-camera-movement), Vulkan selects only the actor tiles that need repainting and draws neighboring tiles together. The two layers share a window render pass. Offscreen runs and `--dump` compose the full image at the requested internal scale for comparison.

The native port prefers an integrated GPU on multi-GPU systems. Use `--gpu performance` to prefer a discrete GPU. The standalone benchmark accepts the same `--gpu low-power` and `--gpu performance` options for both executables. Check the selected device in the output. Both choices require a compatible Vulkan device. The preference does not set a clock or power limit.

Omit `--play` to browse terrain with the arrow keys and hold left Shift to pan faster. `--course W-C-A` selects the world, course slot and area, all starting at one. Table slots include special stages and can differ from map labels. Omitting the area selects the first. Terrain loads cover the 176 main-world areas. Use `--entrance ID` to select a particular entrance and its view. For example, `--play --course 1-1-3 --entrance 0` starts in the underground room. Some themes, wrapping, water effects, random tile variants, palette changes and event-driven terrain are incomplete.

## Profile-guided Linux build

GCC can use branch counts from the [course coverage replay](#portable-core) to choose which functions to inline and how to lay out frequently executed code. This optional build trains `course.cpp`, `movement.cpp` and `models.cpp`. The replay driver, Vulkan backend, shaders and CPU instruction set stay the same. Uncalled functions keep normal release optimization.

Use GCC 11 or newer, Ninja and a fresh build directory. Set `rom` as in [Build and run](#build-and-run). Run these commands from the repository root and stop if any step fails.

```sh
cmake -S renderer -B build/pgo -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DG3_COURSE=ON -DG3_COURSE_PGO=TRAIN
cmake --build build/pgo --target g3_course_core_tests -j4
build/pgo/course/g3_course_core_tests --coverage "$rom"

cmake -S renderer -B build/pgo -DG3_COURSE_PGO=USE
cmake --build build/pgo -j4
ctest --test-dir build/pgo --output-on-failure
build/pgo/course/g3_course_core_tests --coverage "$rom"
build/pgo/course/g3_course --rom "$rom" --play --course 1-1
```

The training run writes GCC counters under `build/pgo/course/profiles`. Only the replay process reads the ROM. Use the same directory for both stages because GCC keys profiles by object path. Start in a new directory when retraining to avoid accumulating counts from previous runs. Missing profiles and incompatible control flow fail the optimized build. The finished player runs without the counter files. The default `G3_COURSE_PGO=OFF` skips both stages.

To compare against the ordinary Release build on the same machine, run

```sh
python3 -B renderer/course/benchmark_cpu.py --rom "$rom" --route tower5-run --pairs 6 \
  --previous build/linux/course/g3_course_core_tests \
  --player build/pgo/course/g3_course_core_tests
```

This measures simulation and scene preparation. To include Vulkan, use `build/pgo/course/g3_course` as the native player in the [melonDS comparison](../../README.md#benchmark-the-port-against-melonds).

## Linux ARM64

For a native ARM64 Linux machine, follow [Build and run](#build-and-run) with the target system’s SDL2, Vulkan and OpenSSL development packages. Leave `G3_NATIVE` off when sharing a build between different CPUs.

To cross-compile, supply a CMake toolchain that selects an AArch64 C++20 compiler, a Linux sysroot and the target libraries. The host runs Python and `glslangValidator`. For testing with QEMU user mode, set `CMAKE_CROSSCOMPILING_EMULATOR` to the emulator followed by its arguments, separated by semicolons. CTest passes this command through the [controller replay test](test_routes.py) as well.

```sh
cmake -S renderer -B build/linux-arm64 -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$toolchain" -DG3_COURSE=ON -DG3_NATIVE=OFF \
  -DCMAKE_CROSSCOMPILING_EMULATOR="qemu-aarch64;-L;$sysroot"
cmake --build build/linux-arm64 -j4
ctest --test-dir build/linux-arm64 --output-on-failure
qemu-aarch64 -L "$sysroot" build/linux-arm64/course/g3_course_tests "$rom"
```

For a software graphics check, select a Mesa lavapipe driver from the ARM64 sysroot with `VK_DRIVER_FILES`. Make sure the emulated process can locate its shared libraries. The Linux ARM64 test build passed all 14 CTest checks under QEMU. The final captures matched x86-64 byte for byte after the 3,116-tick `stars` replay at 1× and after 120 `run` ticks in a 1080p window at 4×. The latter capture checks the internal composite. Measure speed and power on a physical device.

## Portable core

The `g3_course_data` C++20 library reads the ROM, simulates gameplay and produces draw lists. A graphics backend implements [ActorUpload](../include/g3/actors.hpp) to receive textures, palettes and indexed meshes at load time. The core and its tests build independently of Vulkan, SDL and a display server. Linux uses OpenSSL for cartridge identification. Apple builds select CommonCrypto. The Apple build is untested. A Metal renderer and iPad app remain future work.

From the repository root, build and run the CPU tests with

```sh
cmake -S renderer -B build/core -G Ninja -DCMAKE_BUILD_TYPE=Release -DG3_COURSE=ON -DG3_VULKAN=OFF
cmake --build build/core -j4
ctest --test-dir build/core --output-on-failure
build/core/course/g3_course_core_tests --benchmark-history
build/core/course/g3_course_core_tests "$rom"
build/core/course/g3_course_core_tests --coverage "$rom"
build/core/course/g3_course_core_tests --benchmark "$rom"
build/core/course/g3_course_core_tests --benchmark-castle "$rom"
build/core/course/g3_course_core_tests --benchmark-wheels "$rom"
build/core/course/g3_course_core_tests --benchmark-glide "$rom"
```

The `--benchmark-history` option needs no ROM or graphics driver. It measures CPU time for draw comparison, actor coverage, damage, repaint selection and history updates in a generated 17-quad scene. Each scenario alternates between two frames. One changes a palette, one moves the last quad by a tile and one pans the scene by a pixel. The control retains projected bounds, rebuilds the tile mask and copies all 17 records. The incremental path skips unchanged records and reuses the mask on palette changes. Both run the same comparison and repaint planner.

Each of nine pairs alternates which path runs first, warms both paths and measures 32,768 updates per path. The benchmark checks damage totals, replay counts and history writes. It reports median process nanoseconds per update and the median paired percentage saved. Negative percentages indicate higher cost. The measurements cover CPU planning only. Use the ROM and Vulkan benchmarks below for gameplay.

Use `--benchmark` for the first tower fight (`duel`), `--benchmark-castle` for the seven sections through the castle hall, `--benchmark-wheels` through the World 2 tower or `--benchmark-blocks` for all thirteen clears. Each benchmark reports individual sections and the full replay using the process clock at course boundaries. Each section after World 1-1 includes the transfer into that course.

The ROM test also runs each benchmark’s scene preparation once. With the scene clock advancing once on pipe entry, `duel` reuses 1,487 images, `castle` reuses 1,625, `wheels-run` reuses 3,375, `blocks-run` reuses 3,584 and `drift-run` reuses 4,122. A change to these counts now fails the ROM test before timing a release build.

All three benchmarks warm up the two paths and alternate their order for 11 runs each. `median_simulation_ns` covers controls and gameplay. `median_simulation_and_scene_ns` also includes camera sampling, draw lists and frame change detection. The numbers are medians of process CPU time per tick. They exclude course loading, model baking, Vulkan submission and display waits. The full replay median uses complete runs, so it can differ from a weighted average of the section medians. Use a release build on the target device when comparing CPU costs.

Use `--benchmark-forest` for all 32 clears, `--benchmark-tower6` for the first 31, `--benchmark-tide` for the first 30 through 6-2, `--benchmark-cliff` for the first 29, `--benchmark-petey` to stop at World 5 Castle, `--benchmark-caps` to stop after 5-4 or `--benchmark-manor` to stop at the World 5 Ghost House. Use `--benchmark-glide` to stop after 5-3. For shorter runs, `--benchmark-skipper`, `--benchmark-snow`, `--benchmark-frost` and `--benchmark-tower5` stop at the World 3 Castle, 5-1, 5-2 and World 5 Tower respectively. Each run checks the final player state and how many frames can be skipped. The 5-3 section takes 2,329 updates when arriving as Super Mario. A standalone Small Mario run takes 2,312.

The paired CPU script accepts the same replay names as the native CPU benchmark, including `duel` for the first Tower and `firebars-run` for the full route. The original `duel` command reports a single total for the first four courses. Run `g3_course_core_tests --help` to see each option and replay name. Both builds must support the selected replay.

To compare two releases, set `previous` to the older `g3_course_core_tests` executable. Use the same compiler, target CPU and optimization settings for both builds. The CSV path must be new.

```sh
python3 -B renderer/course/benchmark_cpu.py --previous "$previous" \
    --player build/core/course/g3_course_core_tests --rom "$rom" \
    --pairs 12 --csv cpu-pairs.csv
```

The script reverses execution order in each successive pair. The default route covers seven sections. Add `--route wheels-run` for twelve courses, `--route blocks-run` for thirteen or `--route drift-run` for fourteen when both executables support the route. The script checks section lengths, complete route length, repetition counts and timings before writing any samples. Each row contains the medians from one invocation. The report compares the two values in each pair before taking the median percentage change. A negative change means less CPU time. The `castle` row covers the last 1,988 ticks in the hall. The `total` row covers all 21,149 ticks.

### Reducing CPU work during gameplay

Collision, spawning and camera tracking need the top left of the gameplay view. They now share the same clamping routine as the renderer and skip the display camera’s animation, iris, wipe and counter calculations. Rendering still gets the complete camera for the current tick.

The eight coin probes use the original foot, head and side positions. Their offsets are whole pixels, so the player’s pixel within a 16 × 16 cell determines exactly which neighboring cells they sample. At compile time the port builds one 1,024-byte table for the small form and another for the two larger forms. Each entry lists distinct cells in the original contact order. The simulation still reads the live terrain, so earlier block edits and coins appearing from outlines take effect on the same tick.

Moving stones keep their endpoint coordinates during pauses. Their phase advances on every simulation tick, and the player and enemies still test collisions. A stone that leaves the active window and returns recalculates its position from the scene clock. The fixed-point ramp and landing rules are unchanged.

On the 21,149-tick `castle` replay, full camera builds fell from 50,008 to 21,149 and coin cell visits from 134,840 to 67,927. Moving stones reused their position on 56,741 of 92,399 updates. A separate x86-64 Callgrind run with GCC 14.2 in Release mode counted instructions for simulation and scene preparation against `8c05862`. Each column adds one change to the previous column.

| Near sampling | Previous | Camera | Camera and coins | All three | Reduction |
| --- | ---: | ---: | ---: | ---: | ---: |
| Direct | 106,215,921 | 102,637,394 | 97,184,573 | 95,371,201 | 10.21% |
| Masked | 108,959,702 | 105,381,175 | 99,928,354 | 98,114,982 | 9.95% |

In a separate timing test on one logical CPU of a shared Linux x86-64 VM, simulation took less CPU time in all 12 pairs. The median paired reduction was 16.07%. With scene preparation and near masking included, the median paired reduction was 4.85%, with lower CPU time in 11 of 12 pairs. On that path, individual pairs ranged from 22.54% less CPU time to 10.33% more. Both measurements exclude Vulkan submission and rendering.

The full replay took longer with software Vulkan. Four uncapped pairs per setting on llvmpipe at 1× with rectangular actor clears gave the following median paired changes against the same release. Negative values mean less time. Both builds issued the same number of draws and terrain workgroups on each route.

| Route | Near sampling | Main thread CPU | Whole process CPU | Elapsed time | Lower elapsed time |
| --- | --- | ---: | ---: | ---: | ---: |
| `castle` | Masked | +1.17% | +0.82% | +1.88% | 0/4 |
| `castle` | Direct | +2.31% | +5.18% | +1.58% | 2/4 |
| `walls` | Masked | −4.81% | −0.94% | −2.83% | 3/4 |
| `hall` | Direct | +0.08% | +6.58% | +2.75% | 2/4 |

On this VM, median CPU time for simulation and scene preparation together was under 0.7 µs per tick. Software Vulkan took about 800 µs per tick on the complete route. The isolated CPU savings are small compared with the variation in those runs. A [paced hardware test](#check-power-use-on-hardware) is needed to measure energy per route.

### Actor visibility and background coverage

[Stage::place](movement.cpp) records which groups of sprites a room can produce. [Models::draw](models.cpp) skips their loops together while preserving draw order. A block that releases a Boo and enemies that scatter coins count as sources even when their pools are empty. The player can throw fireballs in any room, so that check stays live. Recompute the groups on room entry and restart. When adding a spawn source, include it in the corresponding group and extend the [room sprite tests](core_tests.cpp).

On Linux x86-64 with GCC 14 and profile-guided Release builds, Callgrind counted fewer instructions than [14964a0](https://github.com/Parm-1/nsmbds-remaster/commit/14964a0160b008e7ec02593390369cfca7ce0d4c). Counts start after loading courses and preparing models. The draw column covers instructions directly attributed to `Models::draw`. The full loop includes input, gameplay, transitions, scene preparation and replay bookkeeping, excluding Vulkan execution.

| Linked replay | Updates | Draw instructions before → after | Full loop before → after | Full loop reduction |
|---|---:|---:|---:|---:|
| `skyway-run` | 64,897 | 42,571,720 → 37,396,309 | 252,179,628 → 247,228,666 | 1.96% |
| `rescue-run` | 227,692 | 150,266,235 → 133,017,952 | 924,847,721 → 907,827,459 | 1.84% |

The rescue replay preserved camera values, actor order and attributes, terrain damage, scroll offsets and all 20,221 unchanged scenes. A separate comparison of the ROM coverage suite matched 2,234,775 actors across 542,142 draw calls. These comparisons check the native renderer against its previous output. Hardware frame times and energy use require separate measurements.

The draw list checks the screen bounds before copying a pose into the list. Sprite palette offsets apply to the visible copy, keeping the shared pose available for other instances. Star Coins keep their horizontal position throughout the vertical animation, so an offscreen coin can skip the vertical calculation. Moving stones keep the separate fixed-point rounding rules on each axis.

In [Models::draw](models.cpp), the camera check uses the pipe rim before looking up a plant's emergence animation. A stream of three platforms shares one horizontal check, then each platform gets its own height check. Ground plants use their normal or giant width before projecting their height. These checks only affect drawing. The simulation still moves the lifts and updates the plants. The portable tests exercise partial visibility, clipping at the rim and a single fixed-point step across a boundary (1/4096 pixel).

An 8 × 8 screen tile can overlap one map character, two side by side, two vertically, or a square of four. The room loader records those four cases for opaque and transparent near scenery. It intersects neighboring bits across the horizontal map seam and repeats rows for the vertical seam. During a pan, each scroll band selects the matching case and rotates one row of bits for the visible columns. A mixed character prevents both shortcuts. Direct sampling skips construction of the extra transparency masks.

The six extra 88-row masks take 4,224 bytes per active scene tracker. The Vulkan upload layout and shader interfaces are unchanged. The `nearFootprints` test uses an independent corner lookup at all 64 offsets across both seams. The portable tests check Star Coin visibility at each clipping boundary, the distinct X and Y rounding rules for moving stones and repeated draws from two sprite palette banks.

The [Linux checks](../../.github/workflows/linux-vulkan.yml) run on the runtime branch with x86-64 and ARM64 runners. The Vulkan test builds a scene from four triangle poses and two background layers. It compares 128 frames at each of 1× and 4× with a full redraw. The optimized path uses instancing, split-span clears, paired terrain pixels and the near-layer mask. The reference uses fixed draws, rectangular clears, one terrain pixel per invocation and direct sampling. These tests need no ROM. The full gameplay replay still requires a local cartridge dump.

### Native route coverage

The optional ROM run checks the main exits through World 2-6, the scrolling lifts and bellows, the Blockhopper stack and boomerang contacts, backtracking to the checkpoint, both earlier desert clears, the cannon shot into the World 2-2 bonus room, all five tower routes, the boss positions, fireball damage, a loss in the arena, complete runs of World 1-4 and World 1-5, the castle approach and camera, a lava death and checkpoint retry, the pulley controls, red coin timer, spring activation when backtracking, texture and palette overlap checks, a separate wall jump, a held Down input through the second launch, checkpoint retries, the two-course relay, both three-course routes, two World 1-1 castle routes, two ways through the first Koopa encounter and four shorter slope sequences. Linux x86-64 and Linux ARM64 under QEMU produced the same results. The checksum covers position, form, regular coins, area and camera. Separate assertions check Star Coins, ground-pound phases, brick removal, restart, the clock and goal bonuses. Tile counts exclude warmup.

| Route | Ticks | State checksum | Actor tiles | Star Coins | Time bonus |
| --- | ---: | --- | ---: | ---: | ---: |
| `finish` | 2,725 | `ef180e94` | 71,963 | 1 | 18,050 |
| `stars` | 3,116 | `168583d3` | 85,677 | 3 | 17,600 |

### World 1-1 camera and enemy timing

Both rooms use the [horizontal lead](../../src/ov000/tile_map_view_ov000.cpp) from the DS game. The view looks up to 32 pixels ahead, relaxes against a scroll limit and stays at the same height through high jumps. A pipe latches the destination scroll on the final black frame. The [native simulation](movement.cpp) checks the previous view when activating walkers. A newly visible Goomba stands still for one update. On slopes it projects its speed along the ground using the original fixed-point angles.

The [ROM tests](core_tests.cpp) compare both routes with scroll values from a clean USA boot starting at frame 4,200. The standard finish matches for 2,541 updates and the three-Star-Coin detour for 2,932. The scroll check excludes the 184-update victory zoom in each route. The native view stays full size while the DS zooms in. The state checksums above still cover each complete replay.

The [reserve route](test_scene.hpp) also checks all 1,600 updates of player position, scalar speed, vertical velocity, coins, form, stored item and camera position. It checks each slope and the first hit after the Mushroom returns to the reserve.

### World 1-1 music cues and Goomba hops

The [cartridge loader](course.cpp) reads the surface song’s tempo and cue track once when loading the room. The simulation schedules the next cue in integer sound-clock cycles. It keeps the fractional timing across loops and runs independently of input, audio output and Vulkan presentation. This lets the [Goomba movement code](../../src/ov010/goomba.cpp) trigger a grounded hop even in a headless replay. The native player still has no music playback.

The USA tests check 49 cues across four runs, including an 8,000-update loop test, the two pipe routes and the reserve route. All 910 updates with a Goomba present on the reserve route check its lifetime, position and velocity through the hop, power loss and recovery. The entrance timing and contact order are calibrated for these World 1-1 routes. Other songs and enemies still need their own checks.

### Moving walls on Vulkan

Moving walls share nine stone tiles. The [model loader](models.cpp) checks all rooms in the linked route for spikes and expands only the strips those walls use. Meshes keep the same four edge slots. Each used slot points to a [packed tile](stone_textures.hpp) after the nine faces. The loader resolves each 4 × 4 block's palette selector and interpolation mode, rounds the final channels to RGBA8 and preserves transparent spike pixels. Each visible wall still uses up to nine quads and two spike strips.

The bank starts at byte `0x72000` in the existing texture buffer. The standalone World 8 first tower uses 9,216 bytes with no spike strips. The World 4 frame tower uses 10,240 bytes with one strip. A route with all four directions uses 13,312 bytes. One upload covers every room in the route. The [fragment shader](../shaders/g3.frag) reads a single word per sample, with no palette lookup. In the native actor path, texture format zero and palette value `0x4001` select a 16 × 16 tile that repeats in both directions. The lava surface uses `0x4000` to clamp Y. These values apply to the translated Metal shader too.

#### Tower camera during pipe launches

The [course loader](course.cpp) looks up the active view's follow record, using the first record as the fallback. In the first tower, the player can move between rows 96 and 136 before the view scrolls. Entering a launch pipe holds the camera at the rim. The target then approaches the carried player by one eighth of the gap per tick, with a minimum step of one pixel.

After 16 carry steps and one turn, [the pipe](../../src/ov010/carrying_segment_chain.cpp) selects the alternate follow distances. The [camera](movement.cpp) approaches rows 64 and 128 in half-pixel steps following [TileMapView](../../src/ov000/tile_map_view_ov000.cpp). It restores the regular distances after the apex. Positions stay in fixed point until the final subtraction. Returning from the side room places the player on the upper follow line.

A clean DS boot and the standalone climb both ended at camera position (256, 117). Across 4,540 ticks, the horizontal position matched every time. The corrected vertical position matched on 4,534 ticks, up from 3,961. The six exceptions were single ticks at zero-based offsets 384, 1,509, 1,702, 2,072, 2,085 and 4,121. Each difference was at most three pixels. The native scroll checksum in the [portable test](core_tests.cpp) is `7cf497cd`.

The last top LCD image of the DS replay was compared with the full `spire` route so both HUDs showed 17 coins and 406 seconds. The vertical offset at the door fell from five pixels to zero. Exact RGB matches rose from 7,325 to 27,184 of 49,152 pixels. Mean absolute channel error fell from 29.57 to 9.35 on a scale of 0 to 255. The torch behind the door area is still missing, and some shading and animation differ.

#### Tower replay results

The `walls` replay sends the same 4,540 controller inputs to two builds with the [corrected camera](#tower-camera-during-pipe-launches). The control uses the [previous model loader and shader](https://github.com/Parm-1/nsmbds-remaster/commit/4f513718cee6c24ece4f3bce5669cd8e10f4301e). Each run submitted 29,623 actor draws and 1,270,510 terrain workgroups. The test alternated which build ran first in four pairs per scale. It used three logical CPUs on Linux x86-64, Mesa llvmpipe with two workers, headless rendering and no timestamp queries.

Times are median microseconds per tick. The `median` line of the benchmark compares the two medians. The `paired` line reports the median of the four percentage changes computed within pairs. The last column counts pairs where the new build used less time. With `--timestamps`, the benchmark also reports paired GPU times when both runs have valid measurements.

| Scale | Metric | Packed | RGBA8 | Change | Paired change | Lower in |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 1× | Main thread CPU | 45.87 | 43.95 | −4.2% | +11.1% | 1/4 |
| 1× | Process CPU | 2,303.31 | 1,976.61 | −14.2% | −2.5% | 2/4 |
| 1× | Elapsed time | 2,150.38 | 1,902.16 | −11.5% | +5.0% | 2/4 |
| 4× | Main thread CPU | 76.44 | 67.20 | −12.1% | −12.9% | 2/4 |
| 4× | Process CPU | 13,713.50 | 10,504.20 | −23.4% | −23.4% | 3/4 |
| 4× | Elapsed time | 9,036.24 | 7,235.52 | −19.9% | −20.6% | 3/4 |

At 4×, the new textures reduced process CPU and elapsed time in three of four pairs. At 1×, both measures improved in two pairs and regressed in two. The 1× results do not establish a consistent speedup. Process CPU includes the software rasterizer. A hardware GPU and power measurements are still needed to estimate battery impact.

Separate pixel checks matched all 4,540 frames against the control at both 1× and 4×. At both scales, `--verify-walls` also matched incremental rendering against full redraws, skipping 351 unchanged frames. The ARM64 Linux build under QEMU matched x86 player states and camera positions on all 4,540 ticks and rendered identical pixels on 78 sampled frames.

Window checks covered 504 frames across 720p, 1080p, 1440p and 2160p. All 12 cases matched the centered 4:3 reference including the side bars. Four of the cases focused on the camera movement during the two launches.

To repeat the texture comparison with the same camera on both sides, first [build the current player](#build-and-run). From the repository root, use a temporary directory for a second build with the previous model loader and fragment shader. This requires commit `4f51371` in your local Git history.

```sh
control=$(mktemp -d)
git archive HEAD | tar -x -C "$control"
git archive 4f51371 renderer/course/models.cpp renderer/shaders/g3.frag | tar -x -C "$control"
cmake -S "$control/renderer" -B "$control/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DG3_COURSE=ON
cmake --build "$control/build" --target g3_course -j4
python3 renderer/course/benchmark.py --rom "$rom" --player build/linux/course/g3_course \
  --previous "$control/build/course/g3_course" --route walls --scale 4 --gpu low-power --runs 4
```

### Castle animation on Vulkan

The hall has eight tightropes, sixteen moving stone blocks, eight Lava Bubble spawns and three Dry Bones. The CPU simulates contacts in fixed point and keeps the camera level over the lava. It updates the list of nearby stone blocks when the camera crosses a tile boundary. Bubbles outside the activation region sleep.

The surface uses a single resident mesh with 137 pairs of vertices at two-pixel intervals. The vertex shader adds the two waves from [SurfaceWaves](../../src/ov054/surface_waves.cpp). The final eight bytes of each 28-byte actor instance carry both phases and the texture frame. When the camera rests, the renderer can update just those eight bytes. The mesh bounds include the maximum crest, so a phase change alone can reuse them. The 9,864 bytes of vertex data and 1,632 bytes of indices stay on the device. The ropes use the same instance layout. Their pins stay fixed and the shader moves the bend under the player. Both effects use the normal actor pass.

The [surface texture loader](wave_texture.hpp) expands eight 16 × 16 A3I5 frames into 8,192 bytes of RGBA8 once when loading the castle. The original texture and palette took 2,112 bytes in the same fixed allocation. Each eight-bit input encodes a five-bit palette index and three bits of opacity. The decoder expands each nonzero five-bit color to an odd six-bit value, then replicates the high bits for eight-bit output. The 3D color rule differs from the 2D background palette rule. Index zero can be opaque.

The [fragment shader](../shaders/g3.frag) reads one word per surface sample. It skips the dependent palette read and color conversion. Native actor materials with texture format zero and palette bit 14 set select this path. The texture starts at byte `0x70000`. Each frame adds 128 eight-byte units. X repeats every 16 texels and Y clamps to the last row. The same addressing and color data apply to the translated Metal shaders.

The surface phases, particle effects and timing of individual Lava Bubbles can differ from the DS. The port uses its own deterministic random sequence for those actors. The gameplay and camera checks below cover one route through the hall.

#### Cost of the surface texture

Six alternating pairs compared [the indexed texture](https://github.com/Parm-1/nsmbds-remaster/commit/82124d46cb0d82027ed4acc6782e679dbe81b7ec) with [the resident RGBA8 texture](https://github.com/Parm-1/nsmbds-remaster/commit/82a9ae0b6afc9955650ca664356c8f433f4db239) on the same 1,988-tick `hall` route. Both builds used the same input reader. Each submitted 12,687 actor draws and 1,134,309 terrain workgroups. The x86-64 Linux VM used Mesa llvmpipe, two software graphics workers and three logical CPUs. The tests ran headless without timestamp queries. The times below are median microseconds per tick. The change column gives the median of the six paired percentage changes.

| Scale | Measurement | Indexed | RGBA8 | Paired change |
| --- | --- | ---: | ---: | ---: |
| 1× | Main thread | 43.05 | 43.75 | +7.8% |
| 1× | Process CPU | 3,180.55 | 2,746.61 | −12.8% |
| 1× | Elapsed | 2,654.62 | 2,280.06 | −10.2% |
| 4× | Main thread | 76.54 | 80.12 | +1.4% |
| 4× | Process CPU | 17,058.20 | 17,165.45 | −1.8% |
| 4× | Elapsed | 10,828.50 | 11,080.55 | −2.0% |

At 1×, process CPU fell in five pairs and elapsed time fell in four. At 4×, elapsed time fell in three pairs. The separate 4× medians rose slightly. A second test with the surface alone over a fixed background took 6.4% longer at 4× in the median pair. The 4× results are inconclusive. These software graphics runs include the driver in process CPU time. [Measure power on hardware](#check-power-use-on-hardware) before drawing conclusions about battery life.

The portable `--benchmark-castle` test excludes the driver and asset loading. Across all seven sections, simulation plus scene preparation took 615 ns per tick, compared with 612 ns before the change. The hall alone took 691 ns per tick, compared with 685 ns before. These figures are medians of six runs on one logical CPU. Each run measured eleven repetitions.

### World 1-5 CPU time

The loader sorts the 51 spring platforms by their horizontal positions. Collision and drawing share a range that moves with the camera. This includes nearby enemies and the full width of each cap. Across the 2,608 ticks in World 1-5 the range contains 10,182 platform entries in total, compared with 133,008 for a scan of every platform on every tick. The mean is 3.9 platforms and the peak is ten. These counts measure candidate platforms. CPU time also depends on the player, enemies and other systems. The three pairs of [pulley lifts](../../src/ov106/s_pulley.cpp) share one uploaded platform mesh. The vertex shader scales the cables and rotates each wheel and lift.

On a shared Linux x86-64 VM, limiting the spring range reduced median process CPU time for World 1-5 in 20 of 24 paired runs. The control build changed only `Stage::selectSprings` to select the full array. Both builds produced the same gameplay trace. The harness timed the 2,608 inputs in one block on a single logical CPU. It discarded four warmups and recorded the median of 21 measurements per workload, alternating build order between pairs. The table compares the medians across pairs. Scene preparation includes the camera, draw lists and frame change detection. Both rows exclude loading, Vulkan calls and presentation. Timing and power on physical devices remain unmeasured.

| World 1-5 CPU work | All 51 platforms | Nearby platforms | Reduction |
| --- | ---: | ---: | ---: |
| Simulation | 280.2 ns/tick | 223.2 ns/tick | 20.3% |
| Simulation plus scene preparation | 672.1 ns/tick | 548.3 ns/tick | 18.4% |

## Measure work at gameplay speed

Input and simulation target 60 Hz. Each tick consumes one input and advances the simulation by one fixed step. The [frame clock](frame_clock.hpp) keeps the original deadline through short stalls, allowing up to two ticks of immediate recovery. If the player falls further behind, it can retain up to 100 ms of additional delay. It shortens subsequent sleeps by at most 1/16 of a tick (about 1.04 ms) and always leaves at least half the available sleep. It never schedules a tick ahead of the original timeline. There is no busy wait.

A deadline miss of 15 ticks (about 250 ms) or more clears the pending correction. Pausing or minimizing suspends simulation and waits for an SDL event. Restoring the window starts a fresh schedule. The timing counters distinguish time recovered from time still outstanding. Neither a late tick nor a discarded delay removes an input, changes the simulation step or skips a changed image.

To locate stalls on your device, supply a new CSV path for a finite paced run. A route supplies the frame count automatically. For a live session add `--frames N`. Headless tracing also needs `--realtime`.

```sh
build/linux/course/g3_course --rom "$rom" --play --route run --window-height 720 --scale 4 --frame-times sprint.csv
```

Each row records a zero-based tick. `start_us`, `deadline_us` and `end_us` are relative to the start of the run. `events_us` includes input polling. `simulation_us` covers gameplay, scene preparation and damage tracking. `render_us` is host time inside rendering and presentation, including any waits on the driver. `wait_us` covers the pacing call and wake-up delay. `late` marks a missed deadline before sleep. `rendered` marks a new game image, excluding repaints of a retained frame. Times are rounded down to whole microseconds. Use `--timestamps` separately to inspect GPU work.

The player allocates trace storage before timing and writes the file after the queue drains. It refuses to overwrite an existing file. Without `--frame-times` it skips the extra clock samples and per-tick storage.

The [camera tracker](frame_changes.hpp) marks 8 × 8 tiles affected by animated panels, moving background bands, the counters and the moving edge of a pipe transition. During a door transition Vulkan samples a 128 × 128 mask decoded at load time. The camera tracker includes the old and new mask bounds so the black area outside them stays untouched. During paced play the window keeps its last image if both scenery and actors are unchanged. In a combined image, moving or removing an actor also marks its old and new tiles. At higher window scales the actors have their own layer, so they can move without repainting the scenery.

When a room loads, the tracker classifies the animations in each 16 × 16 panel. It maps the five coin and timer digits to tile columns using the ROM layout. With the camera still, a single digit change marks two or four tiles across the top two rows. Showing or hiding the counters also marks their fixed symbols. These masks combine with any moving background and actor tiles.

The port keeps linked rooms resident. When two consecutive rooms have identical panel tables, [FrameChanges](frame_changes.hpp) can reuse the animation types. Reusing the foreground masks also requires identical character data. The two background maps, their characters and the scroll rates on every line must match before the tracker can reuse the background masks. A new room always starts with a full redraw and fresh cell, camera and actor history. Loading into the same room object forces reclassification.

When the camera rests and a background scrolls, the tracker checks the edges of the sampled tiles in each moving layer. A flat strip of sky can stay on screen while a cloud moves across it. The tracker advances the scroll position even when every pixel stays the same, so the next check covers just the latest step. A jump of more than eight background pixels redraws the affected band. Foreground animations and map edits still mark their own tiles.

For [camera steps](pan_damage.hpp) of up to eight pixels per axis, the tracker checks both parallax layers and the foreground. It accounts for the one-line delay in horizontal scrolling, map wrap and negative velocities. It checks panel zero in the ROM before treating empty cells as transparent. Larger camera jumps, screen wipes and debug tinting during movement trigger a full update.

Each 8 × 8 screen tile samples at most four foreground characters in each view. The tracker combines the old and new footprints to decide which tiles to redraw. On a diagonal step it can ignore corners that neither view samples. A tile filled with the same static, opaque colour in both views can stay on screen. Animated characters always count as potentially visible.

The CPU caches a 512 × 272 pixel window of foreground cells. It keeps that window while both 256 × 192 views fit, including when the camera reverses. A cell edit invalidates the window. On a refill the tracker leaves extra space in the direction of travel. Each tile can touch one character, a horizontal pair, a vertical pair or a 2 × 2 block. The cached masks record visible ink and uniform fill across those four footprints.

The two parallax maps each wrap at 64 columns. For each row the tracker stores the change mask starting at column 0 and a copy starting at column 32. It selects the starting half once per band and shifts by at most 31 bits, preserving the extra column a vertical step can touch. The copies use 12,672 bytes per tracker. All rooms in a run share that storage.

The shader needs only the **current** foreground. For example, when a platform scrolls out of a tile, Vulkan restores the background there and skips the cell map and panel atlas reads. A 96-byte mask records where all 64 pixels can skip those reads. Actors, counters and scrolling layers still draw. The mask remains valid while the camera rests. Cell edits invalidate it. The collision view needs panel flags even on invisible tiles, so it disables the shortcut. The full redraw path disables it too.

On room entry the CPU stores an eight-byte record per panel. Six bytes describe visible ink, solid colour and repeating horizontal strips for the two halves of the panel. The 1,536 records take 12 KiB. Combining four adjacent panels gives eight columns of each mask at once. When rebuilding the nearby coverage cache after a camera move or map edit, the tracker can skip four empty cells with one 64-bit test.

A platform with a bright top edge and a dark underside can slide sideways without changing any visible pixels. For a **horizontal pan**, each scanline must repeat the same opaque colour across the whole camera step. The tracker selects one common strip for upper panel halves and another for lower halves. A step of one to eight pixels crosses one or two boundaries between 8 × 8 characters. Each boundary must join matching strips, including on the second row of characters if the screen tile straddles two rows. Two 272-byte masks hold those results.

Animation, transparent pixels, a palette mismatch or a change in vertical orientation prevent strip reuse. Horizontal flips preserve a constant row. Vertical and diagonal movement still require the stricter solid-colour check. [Portable tests](core_tests.cpp) cover all eight alignments and step sizes in both directions, the map seam, cell edits and room changes.

The tracker shares a horizontal scroll offset with the [terrain shader](../shaders/terrain.comp) when it can prove that the same offset applies to all eight lines of a tile row. The GPU can then index the background atlas without reading scroll rates or repeating fixed-point products for each visible pixel. The first line precedes the first horizontal blank. It can share the offset for lines 1–7 when both phases land on the same whole pixel. Otherwise the shader computes each line separately.

When the incremental renderer refreshes the whole screen, the tracker can fill all 24 offsets at once for a layer with a single static scroll rate. A vertical camera step can leave one layer on the same map lines. The tracker keeps that layer’s offsets if its horizontal position also stays fixed. When a new scroll rate enters the view, the tracker clears any offsets that no longer apply. At room load, the tracker checks a pair of uniform tile rows once for all 64 columns, including the seam between the last and first rows.

Before the [actor coverage change](#actor-tile-coverage), both builds in the scroll comparison dispatched 6,469,335 terrain tiles on the 21,149-tick headless `castle` replay at 1×. Each tile can use a shared offset independently for the distant and near layers.

| Shared offset coverage | [6b07438](https://github.com/Parm-1/nsmbds-remaster/commit/6b0743826b238b687a983baa22d45101221a47d3) | With retained offsets |
|---|---:|---:|
| Distant layer | 5,525,019 (85.4%) | 6,319,820 (97.7%) |
| Near layer | 5,791,086 (89.5%) | 6,309,940 (97.5%) |

Across both layers, the number of tile and layer combinations without a shared offset fell from 1,622,565 to 308,910 (81.0%). This measures where the shader can avoid the calculation. Opaque pixels can already hide either layer. Use `--timestamps` to collect the counts and `--full-redraw` to force the per-line calculation for comparison.

On a single Linux x86-64 logical CPU, `--benchmark-castle` measured a median of 654 ns per tick for gameplay and scene preparation before the change and 631 ns after it. The baseline uses [8e8092c](https://github.com/Parm-1/nsmbds-remaster/commit/8e8092ce8c854a5326c54aee7a59ba9303033711) for the corrected image reuse checks. The median paired reduction was 3.05% across 16 alternating pairs. Eleven pairs improved. The castle hall alone took 1.51% longer at the median of the paired changes. This test excludes graphics submission.

During a climb the tracker tests vertical movement at the old horizontal position, then horizontal movement at the new height. Both checks must preserve the sampled colors for the tile to stay on screen. A striped wall can scroll along the stripes without changing the image. A change of palette, tile orientation or pattern can require a redraw. The tracker splits a band wherever the scroll rate changes in either view. A vertical background jump of more than eight pixels marks every tile of that layer.

During a one-pixel horizontal pan, an eight-pixel output row samples nine source pixels across the two frames. If those nine pixels all have the same color, the row can stay on screen. The next row can have a different color. For example, a vertical sky gradient can scroll horizontally without changing any pixels. Even a cloud at the far end of a source tile can stay outside the sampled strip.

A vertical step can also cross a boundary between two different map entries without changing the image. When every row of a character is identical, a vertical flip preserves those rows. A horizontal flip or palette change can still affect the image. Two fully transparent characters always match, even across different character IDs and palette banks. [The wrap test](core_tests.cpp#L2905) checks both directions on each background layer.

The tracker classifies each 8 × 8 background character the first time either layer uses it. Moving one column to the right reuses the profile of the tile shared by the two pairs. If both the current row and the row below repeat every 16 or 32 columns, the tracker analyzes one copy and repeats its bits across the 64-column mask. Checking both rows keeps vertical pans correct at pattern changes and at the wrap from row 63 to row zero.

For each character the tracker measures the width of its constant left and right strips and records their edge colors. It accounts for mirroring and requires matching palettes for visible pixels. From those strips it builds eight 64-bit masks per map row, one per possible horizontal starting offset. Each bit covers all eight scanlines of a tile. For a step of two to eight pixels, checking the first and last one-pixel steps covers the entire sampled strip. The first scanline of the screen can scroll separately, so its check excludes the following tile row.

Compared with [b3d5152](https://github.com/Parm-1/nsmbds-remaster/commit/b3d51529553dde382f2f6988e41029a921fb7080), an x86-64 Callgrind replay of the 64,897 `skyway-run` updates used 256,880,587 instructions before and 251,246,649 after (2.19% fewer). This measured native simulation and scene preparation, including room changes. It excluded Vulkan submission. Camera masks and offsets matched through 135,168 additional camera updates across all 176 areas, with near-layer masking on and off.

The [pan tracker](pan_damage.hpp) reads a second row of character masks only when the samples cross a row boundary. When checking near-layer coverage, a 32-column view starting at column 0 through 32 fits in one right shift. Later starts rotate the 64-bit source so the opposite edge stays visible. Vertical motion still keeps the extra column needed for unaligned samples.

On the same x86-64 simulation and scene replay, these changes reduced the count from 251,246,649 to 249,370,657 instructions (0.75%). The [coverage test](core_tests.cpp) checks every horizontal starting pixel at eight vertical alignments against the source characters. The replay count measures CPU work before Vulkan submission. Elapsed time varies with the device.

The tracker projects a whole band of equal scroll rates at once. For a single rate with no time-dependent movement, one projection covers all 192 lines. The two maps use 9,856 extra bytes in the active room for the additional offsets, including their wrapping rows. These edge masks stay on the CPU. Vulkan receives the existing list of affected tiles without extra passes or texture reads.

The tracker discards distant changes only when every near character touched by an 8 × 8 output tile is opaque in the new view. It then adds the near layer’s own changes, including any newly exposed pixels. Equal scanline rates share one projection even across the 512-line map seam. Screen lines zero and one share a rate entry but sample different ticks. The first tile row can use the shortcut when those ticks select the same wrapped column and all seven rate entries agree. Rows crossing a rate change retain their distant updates.

For backgrounds with several scroll rates, the [tracker](pan_damage.hpp) computes each band’s position once per view. It derives the position after horizontal blank by adding one tick of velocity. When both views sample the same column before and after that tick, the first band already accounts for line zero. If either view crosses a column boundary, the tracker checks line zero separately.

After projecting every band at a fixed map height, the tracker can keep offsets and near-layer transparency masks for bands that stay on the same texel. A vertical step can split a tile row at an old rate boundary. A stationary update can skip static rows. The [regression test](core_tests.cpp) checks that the next horizontal step restores those rows, including after a full refresh.

On the 227,692-update `rescue-run` replay, Linux x86-64 Callgrind counted 921,478,178 instructions for simulation and scene preparation, down 1.13% from 932,031,946 in [459284f](https://github.com/Parm-1/nsmbds-remaster/commit/459284f72cd51aa06880d9f70a162921248d4c52). Both near-mask settings produced matching terrain masks and scroll projections against that build. The count excludes loading and Vulkan execution. Elapsed time and energy require separate measurements.

On a horizontal camera step, each layer can have its own fixed rate across the whole screen. When both do, [the tracker](pan_damage.hpp) keeps the map rows from the previous view and computes each horizontal offset once. The new near offset serves both the visibility test and the near layer’s redraw. A half-speed near layer can stay on the same texel for a tick and still hide a change behind it.

On the 61,998-update `coast-run` replay, 24,977 of 36,078 eligible camera steps used this path. Compared with [b487e6d](https://github.com/Parm-1/nsmbds-remaster/commit/b487e6dcc385c2d8d22c1341b173c034dffa4b77), x86-64 Callgrind counted 29,647,752 instructions in `PanDamage::trim` including its callees, down from 31,361,721. Simulation and scene preparation together fell from 247,536,124 to 245,822,155 instructions. These counts exclude Vulkan execution. The per-frame tile masks and scroll offsets matched in both near-mask modes.

During a climb or diagonal jump, the tracker checks whether each layer still has a single static rate across all 192 lines. If both do, it updates the map origins and keeps the horizontal offsets that still apply. The near layer can reuse its transparency mask while each tile samples the same set of characters. For example, moving from map line 505 to 511 still covers the same two character rows. At line 512 the map wraps and the tracker recomputes the mask. A split rate sends the tracker back to the band checks. The [portable tests](core_tests.cpp) cover a split on the last visible line, wraparound in both directions and a ten-pixel background step.

On the 67,137-update `loft-run` replay, x86-64 Callgrind measured these instruction counts against [b513c79](https://github.com/Parm-1/nsmbds-remaster/commit/b513c793a5e18e7ee8bdfac520110826c48be8f5). The full CPU column includes simulation, actor preparation and redraw decisions. Both columns exclude Vulkan submission and execution.

| Near-layer mask | `PanDamage::trim` including callees | Full CPU replay |
| --- | ---: | ---: |
| On | 31,286,057 → 30,545,866 (−2.37%) | 259,414,930 → 258,674,739 (−0.29%) |
| Off | 29,208,213 → 28,789,006 (−1.44%) | 256,968,556 → 256,549,349 (−0.16%) |

The per-update redraw decisions, terrain masks, foreground masks and scroll projections matched the previous build byte for byte in each mode. These counts measure CPU work. Frame time and power draw need separate hardware measurements.

If only the distant layer scrolls while the camera rests, the tracker caches a 96-byte visibility mask until the next camera move or full refresh. Complete cover lets it skip the distant projection on the CPU. Partial cover limits Vulkan work to exposed tiles plus independent updates from actors, counters, animations and cell edits. If both layers move, the tracker checks the new cover each tick.

The generated wall test holds a moving gradient behind an opaque wall for 32 frames, then exposes the rightmost eight tile columns for another 32 frames. It checks 31 retained images, two full submissions and 31 updates of 192 tiles. That totals 7,488 terrain workgroups against 49,152 for full redraws. The Vulkan test compares every RGBA byte at 1× and 4×. These counts describe this synthetic scene only. Gameplay timing and device power require separate measurements.

#### Animated panels after the camera stops

When the camera pans, the [foreground tracker](pan_damage.hpp) already reads the cells in a 32 × 17 window. It now records which cells contain animated coins, bricks or question blocks in 17 additional 64-bit words (136 bytes). On the first stationary animation change, [frame preparation](frame_changes.hpp) visits just those cells. The renderer still clips each 8 × 8 character separately. A cell edit invalidates the index. A view outside the window uses the original scan, as does a tileset with an animated panel zero.

The [edge tests](core_tests.cpp) compare both paths across map seams, cell edits and camera jumps. The 37-course replay produced identical camera values, redraw decisions, masks, projections and actor lists with near-layer masking enabled and disabled. On Linux x86-64, GCC 14 Release and Callgrind measured the following instruction counts for simulation and CPU scene preparation, including the work to build the index. Loading and Vulkan were excluded.

| Replay | [d51925f](https://github.com/Parm-1/nsmbds-remaster/commit/d51925fb904b5228b037afccb4279554afd7e1d4) | With index | Change |
| --- | ---: | ---: | ---: |
| `spin-cliffs-run` | 637,688,366 | 630,936,451 | −1.06% |
| `tank-castle-run` | 657,857,098 | 650,927,250 | −1.05% |

#### Skipping transparent near backgrounds

The [terrain shader](../shaders/terrain.comp) can skip the near background on a tile even when the tile needs a redraw. For example, an actor moving over a gap in the near scenery can reveal the distant layer directly. A tile can skip both foreground and near-layer reads.

At room load the tracker identifies characters whose 64 palette indices are all zero. Horizontal and vertical flips preserve this property. It builds a second 704-byte map for the near layer from those characters. A tile containing even one visible texel is ineligible. During scroll projection the tracker intersects all characters touched by each output tile, up to four at an unaligned position. The mask wraps at the 512-pixel map boundaries. Rows without a common horizontal offset retain the per-line shader path.

The tracker adds 800 bytes of persistent CPU state per active room, including the 96-byte screen mask. On Linux x86-64 `FrameChanges` grew from 19,480 to 20,280 bytes. With masking enabled, each terrain dispatch gets the mask in the existing upload slot. It needs no extra Vulkan submission, texture allocation or compute pass.

The default `--near-mask auto` enables masking on GPUs and keeps direct sampling on Vulkan CPU devices. Use `--near-mask on` or `--near-mask off` to override it. Direct mode skips the per-frame projection of transparent tiles and the extra upload. Pipeline specialization removes the mask test in the shader. Both modes preserve the same output size and use the same actor clears.

A diagnostic Vulkan build counted near-layer lookups after the HUD, wipe and foreground decisions. It sampled every proposed omission and found zero nontransparent texels. Each route below ran separately at 1× with default actor clears. Counts exclude the 32 warm-up frames. The two shorter routes overlap the castle replay.

| Replay | Ticks | Near lookups without the mask | With the mask | Reduction |
|---|---:|---:|---:|---:|
| `castle` | 21,149 | 296,600,996 | 169,582,579 | 42.82% |
| `walls` | 4,540 | 55,695,524 | 25,697,268 | 53.86% |
| `hall` | 1,988 | 56,402,833 | 21,613,366 | 61.68% |

On `castle` the distant layer still needed 155,693,739 lookups. Across both backgrounds, the reduction was 28.08%. These are logical shader reads. Caching and execution across GPU lanes affect the actual memory traffic and energy cost. The release player omits the per-pixel diagnostic counters.

On a Linux x86-64 VM, four alternating pairs per route compared direct and masked sampling in the same executable. The runs used Mesa llvmpipe with two driver workers, default rectangular actor clears, offscreen output and no timestamps. The table shows the median change within pairs. Negative values mean less time per tick.

| Replay | Scale | Main thread CPU | Process CPU | Elapsed | Pairs with lower process CPU |
|---|---:|---:|---:|---:|---:|
| `castle` | 1× | −2.66% | −4.10% | −3.73% | 4/4 |
| `walls` | 4× | −3.91% | −6.15% | −10.48% | 3/4 |
| `hall` | 1× | +5.48% | −3.26% | −4.12% | 3/4 |

An earlier always-masked development build used 1.83% more process CPU on `castle` across ten pairs against [0fa3629](https://github.com/Parm-1/nsmbds-remaster/commit/0fa362926ca3ca07613cb0fb6ad157cb32348b4d). With this variation, CPU Vulkan keeps the existing direct path by default. On GPUs, automatic mode prioritizes the measured reduction in shader reads. Physical GPU time and energy use remain unmeasured.

Four additional `castle` pairs compared both releases at their defaults on llvmpipe. Both used direct sampling. Median paired process CPU fell 1.43%, with two wins out of four. The main thread used 0.90% more CPU and elapsed time fell 5.16%. In isolation, the new tracker with masking enabled added a median 3.4 ns per tick over eight pairs. Six CPU-only pairs with simulation and scene preparation took 10.95% longer with the new tracker. The simulation-only control also slowed by 6.39%. These runs do not establish a consistent CPU improvement.

To isolate the effect on a device, alternate direct and masked sampling in the same build. The benchmark checks that both modes use the same device, terrain workload, actors, final game state and image. Use a separate timestamp run for instrumentation.

```sh
python3 renderer/course/benchmark.py --compare-near-mask --rom "$rom" --route castle --scale 1 --runs 4 --gpu low-power
python3 renderer/course/benchmark.py --compare-near-mask --rom "$rom" --route walls --scale 4 --runs 4 --gpu low-power
python3 renderer/course/benchmark.py --compare-near-mask --rom "$rom" --route hall --scale 1 --runs 1 --timestamps --gpu low-power
```

#### Retaining the displayed image

The [Vulkan renderer](../src/vulkan.cpp) retains one terrain image on the graphics queue. The native course player shares an actor image by default. Each slot has its own command buffers, staging memory and synchronization. The next terrain dispatch waits on the GPU for earlier reads and writes of the shared image. This allows the CPU to prepare later frames while the queue processes the current frame. Actor coverage for compositing is relative to the previous submission, even if an older slot already contains the correct actor poses.

One 12-byte indirect dispatch covers either complete rows or scattered tiles. A width of 32 selects a row grid of up to 24 rows. A width of one indexes the list of changed tiles. Both paths reuse the same command buffer and shader. An empty update skips the pass. At a fixed camera position a visible 16 × 16 cell edit usually needs four to nine 8 × 8 workgroups, depending on alignment and clipping. If the camera moves during an edit, Vulkan redraws the union of the old and new footprints. This clears any remaining pixels when an item disappears. Edits outside both views update the map without adding visible work. More than 32 pending edits, a new atlas or other VRAM changes trigger a full refresh. Full-resolution window captures also refresh the complete view.

At 1× the standalone headless output uses one 192 KiB RGBA plane. Earlier builds reserved three pairs of planes totaling 1,152 KiB. These figures exclude actor attachments, assets, optional capture staging and driver allocation overhead. Dual-screen rendering retains its own output per slot so that the lower LCD can reuse sprite history.

A single queue submission contains the rendering and window batches. Only the latter waits for the acquired image. Each swapchain image tracks changes since its last presentation. After the first clear the [direct window pass](../src/window_damage.hpp) preserves the bars and can redraw one or two rectangles. A second rectangle lets clouds and a moving actor update separately, preserving the gap between them. The driver receives these rectangles when it supports `VK_KHR_incremental_present`.

For the relay, the loader prepares the four reachable World 1-2 room views before releasing the ROM. Single-course benchmarks skip this preload. Both courses share the resident meshes and textures. The [matching seesaw code](../../src/ov089/seesaw.cpp) supplies the angle update. The CPU projects player contact onto the moving line in fixed-point coordinates. Vulkan rotates a single platform mesh with the same sine and cosine. Short strips bound tilted boards so empty corners of their bounding boxes can skip shading.

The `canopy` route also preloads World 1-3. The [rocking mushroom code](../../src/ov090/rocking_mushroom.cpp) supplies the motion settings for 17 platforms. The CPU updates collision lines from the original fixed-point sine table and carries a rider by distance along the contacted segment. The [vertex shader](../shaders/actor.vert) bends the stalk and rotates the cap from one instance record. The four widths in this course add 128 vertices and 276 indices at load time. Each visible platform reuses its mesh and textures. The shader receives no per-frame vertex uploads. The coverage mask bounds the cap in strips and each half of the stem separately.

The `summit` route takes the high path in the same course. The portable core uses the [launcher rotation](../../src/ov010/rotating_platform.cpp), [spin jump parameters](../../src/ov010/slot_player.cpp) and [spring timing](../../src/ov090/spring_mushroom.cpp) from the matching sources. The two launchers share one mesh. Their root vertices stay fixed vertically and the other two joints compress together. Each visible pad needs one instance with an angle and a displacement. The pink mushroom uses a 14-vertex strip and stem with opposite displacement weights along the two edges of its cap. The spring effect, player yaw and launcher rotation all run in the vertex shader. Collision and controller input still run on the CPU. The player uses a single spinning pose per size. Camera framing, lighting and animation are approximate.

The tower view contains 49 moving stone blocks. The [original mover](../../src/ov020/damaging_edge_mover.cpp) supplies the speed ramps and damage edges. The portable simulation computes the initial displacement from the scene tick and keeps subpixel precision for contact. Player collision, enemy movement and rendering share one list of blocks near the camera. The list changes only when the edges of the activation region cross tile boundaries.

Each distinct block size and spike pattern has one resident mesh. The [nine-part drawing routine](../../src/ov010/carrying_segment_chain.cpp) supplies the layout. Vulkan repeats the centre and edge texels from [predecoded RGBA8 tiles](#moving-walls-on-vulkan). Each visible block needs one instance even when it spans the screen. Sprites that still use indexed textures select their preloaded palette through the instance data.

### Reduce window shading during camera movement

A moving camera often leaves much of the sky or cave wall unchanged. At 1080p, the centered 4:3 view has 1,555,200 pixels. Vulkan can compare 49,152 source pixels before scaling. Each 8 × 8 source tile it keeps saves shading a 45 × 45 window region. At 4K the same tile covers 90 × 90 window pixels.

With `--window-tiles auto` (the default), the [presentation pass](../src/swapchain.hpp) uses this check for full and partial updates when the game view is at least 720 pixels high and each native tile has integer output dimensions. At 1280 × 720, the centered 960 × 720 view maps each tile to 30 × 30 pixels. The threshold applies to the actual 4:3 view, so a narrow window can still use rectangles. Use `--window-tiles on` to test tile comparison at smaller aligned sizes, or `--window-tiles off` for rectangles at any size. Fractional tile edges, captures and dual LCD presentation use the existing path. The aspect ratio and complete native view stay the same.

Each swapchain image keeps its own [snapshot and draw lists](../src/window_history.hpp). With the default lists, each entry takes 197 KiB at 1× actor scale and 101 KiB at higher scales, including alignment. The host accumulates a 96-byte mask of tiles that might have changed since that image last appeared. Recreating the swapchain or switching from software output requires a new snapshot. The first comparison initializes all 96 groups of eight adjacent tiles.

On the tiled path, the CPU skips the search for two scissor rectangles. It submits the GPU work first. If the driver supports `VK_KHR_incremental_present`, the CPU then builds presentation hints from the accumulated mask. Consecutive rows with the same bits share a band. Each band skips its widest gap of unchanged tiles. This minimizes the hinted area for a limit of two rectangles per band. A span continues across adjacent bands when its horizontal bounds match, even if the other span moves. The result has at most 48 disjoint rectangles on exact tile boundaries. Snapshot initialization and empty masks use the full 4:3 view. The hints add no draw calls or GPU readback.

Use `present_regions` and `present_region_pixels` together when comparing drivers. Smaller regions can reduce the area the compositor copies, while processing more rectangles can cost CPU time. Drivers can also ignore the hints. The GPU independently compares the actual pixels and determines what to draw. Enable `--timestamps` to measure that work separately.

For later comparisons the host [packs the active groups](../src/window_damage.hpp) when the 96-byte mask changes. A repeated mask reuses the comparison list and compositor rectangles. Each frame slot remembers which list it holds, so a repeated mask can still require an upload when the producer advances to a different slot. A resize invalidates the rectangles and a geometry pass invalidates the slot it overwrites. Vulkan reads the count directly from the 16-byte header with `vkCmdDispatchIndirect`. The same recorded command handles zero through 96 groups. The shader still checks the latest pixels on every comparison.

In a 450-tick `run` replay at 1080p and 4× actor scale on Linux with Xvfb and lavapipe, the host reused 43 lists across 449 comparisons. Writes fell from 62,930 to 62,554 bytes. Both runs dispatched 28,177 groups and reported the same 375,680,025 pixels in compositor hints. Reuse depends on movement and the order in which the driver returns images.

| Active groups | Window comparison upload when the slot needs a new list |
| --- | --- |
| Fewer than 96 | 16 bytes plus a group index and an eight-bit mask per active group |
| All 96, varying rows | 112 bytes including the 24 row masks in raster order |
| All 96, identical rows | 16 bytes with the shared row mask in the header |

Every group of a full dispatch has a known index. Its mask comes from the shared row when the last header word is nonzero, or from the row array when it is zero. This avoids constructing and copying 96 indexed entries. The allocation stays at 208 bytes to preserve the camera layout. The largest sparse upload is 206 bytes. A single changed group still needs 18 bytes and launches 64 threads.

Each group in the [compute shader](../shaders/changes.comp) preserves the overlay state of unchanged tiles. The shader compares selected pixels against the snapshot, updates it and joins adjacent changed tiles into runs. It trims each run to the smallest rectangle containing its changes and packs its native pixel coordinates into one 32-bit word. The vertex shader maps both edges to window pixels using the same nearest-neighbor rounding as a full redraw.

At higher actor scales a second indirect draw samples the detailed actors and the scenery visible through them. When every changed tile in an eight-tile group belongs to that draw, the [compute shader](../shaders/changes.comp) records the overlay mask and emits the actor runs immediately. The entire group skips all shared-memory barriers and the background reduction. This also works for translucent water because the overlay draw reads the current scenery. A new snapshot initializes only the visible scenery. The overlay mask identifies tiles whose saved colors may be stale or uninitialized.

When a tile becomes visible again, the shader restores all 64 pixels and writes the 32 current color pairs directly into the snapshot. It skips the old colors because no comparison could reduce the redraw. A workgroup barrier shares the previous overlay mask before incremental comparisons at higher actor scales. Resets, actor-only groups and the 1× path skip this extra barrier. The [window test](../tests/window_pixels.cpp) edits a tile under an actor, removes the actor, checks for zero snapshot reads on that reveal and undoes the edit to check the saved colors.

On Linux x86-64 with Xvfb and Mesa llvmpipe, the first 700 updates of `dodge` at 720p and 3× actor scale read 34,948,608 snapshot bytes, down from 35,612,928 in [e6ee54d](https://github.com/Parm-1/nsmbds-remaster/commit/e6ee54def566d092912436b9be47de2ea630adc7). In the first 450 updates of `run` at 1080p and 4× the count fell from 19,823,744 to 19,583,360. Both comparisons used `--timestamps` and kept the same background tiles, overlay runs and final player state. These counters measure logical reads only. Directly seeding a tile can add stores when its colors are unchanged. Frame time and energy need separate measurements on hardware.

The [overlay fragment shader](../shaders/present.frag) uses a fixed actor scale for the lifetime of the pipeline. Set unsigned specialization constant 0 on this Vulkan stage, or function constant 0 on the translated Metal function `g3_tileFragment`, to the actor attachment width divided by 256. The shader clamps each sample to its run before mapping it back to native coordinates. This keeps fractional display ratios and internal scales such as 3× aligned at tile edges.

The [game view height](../src/window_damage.hpp) determines how Vulkan groups neighboring background tiles. One indirect draw consumes all the rectangles. The rules affect which pixels are redrawn. They preserve the same 4:3 image and nearest-neighbor sampling.

| Aligned game view | When two changed tiles share a rectangle |
| --- | --- |
| Below 720 pixels with comparison forced, or any height with `--window-tiles joined` | The tiles are adjacent in the same eight-tile group. |
| 720–1079 pixels | Each tile has changes in the four columns nearest the shared edge. Both have changes in the same row bands, either the top four rows, the bottom four or both. |
| 1080 pixels and above | Both changes reach the shared edge and have identical first and last changed rows. The interior rows can differ. |

At 720p a single 8 × 8 tile covers 900 output pixels. If one tile changes near the top and its neighbor changes near the bottom, the shader can draw two short rectangles and leave the space between them alone. It still trims each rectangle to the exact changed pixels at the outside edges. The test uses the row and column masks already in GPU shared memory. It adds no CPU scan, buffer allocation or GPU readback.

The fourth 32-bit push constant in [the comparison shader](../shaders/changes.comp) carries the grouping rule. Both Vulkan and the translated Metal functions use `0` for joined runs, `1` for halves and `2` for exact edges. Only the exact rule permits a second rectangle in split mode.

By default the two lists occupy 4.5 KiB per swapchain image. The background list can hold all 768 tiles separately. Each comparison group covers eight consecutive tiles and contributes at most four disjoint actor runs. The actor list still needs at most 384 entries.

#### Comparing scenery at higher actor scales

At 1× the LCD can contain blended actors. The shader keeps the full 256 × 192 RGBA8 snapshot for that path. The same specialization constant that selects the snapshot format also removes the separate actor list writes and overlay mask accesses at 1×. The history buffer layout stays the same. At higher scales the renderer draws actors separately. The comparison then needs only the visible RGB of the native scenery. The [overlay shader](../shaders/present.frag) always reads HUD priority and fade opacity from the live LCD when it needs them.

The [terrain shader](../shaders/terrain.comp) expands a five-bit channel `n` into `(n << 3) | (n >> 3)`. The comparison shader checks that the low bits match this expansion in **all three channels** before storing an RGB555 value. A fade or collision tint outside that set gets a marker that always requests a redraw, even against the same marker. This can redraw extra pixels during effects. The renderer samples the original full-precision image for every draw. The snapshot never supplies display colors.

One shader invocation compares four pairs of vertically adjacent pixels. Each pair occupies a 32-bit word, with the earlier row in the low half. The two rows keep independent change bits. Adjacent lanes access consecutive words and no pair crosses an 8 × 8 tile boundary. This needs only 32-bit storage. For the translated Metal functions `g3_changes` and `g3_splitChanges`, match Vulkan's Boolean specialization constant 0. Set it to true for packed scenery with 24,576 words and false for a full composite with 49,152 words.

These Linux x86-64 checks used Mesa llvmpipe, Xvfb, compact vertices, near masking and 4× actor scale. The [previous](https://github.com/Parm-1/nsmbds-remaster/commit/8af06051ccbf011fafded0efb66d3e34a837f30c) and [updated](https://github.com/Parm-1/nsmbds-remaster/commit/9d06c925b9d5ef9539640c33ab7468389c442cda) builds produced the same final images, player state, window groups, background pixel counts and overlay draws. Each row covers the start of the named route.

| Route | Window height | Tile mode | Updates | Submitted frames | Snapshot bytes read |
| --- | ---: | --- | ---: | ---: | ---: |
| `tower3` | 720p | `auto` | 450 | 414 | 22,941,568 |
| `run` | 1080p | `auto` | 450 | 449 | 21,113,728 |
| `coast` | 1080p | `split` | 600 | 490 | 15,833,856 |
| `tower3` | 2160p | `auto` | 150 | 150 | 5,166,208 |

The shader read 65,055,360 bytes from the snapshots. The same pixel comparisons at four bytes per pixel required 130,110,720 bytes. The calculation excludes texture samples, stores, draw lists and cache effects. A changed pixel can cause a write of both halves of its word. Use [hardware measurements](#check-power-use-on-hardware) for timing and energy.

The CPU also packs the four entries of a complete row together inside a sparse dispatch. An isolated GCC 14 x86-64 Callgrind test replayed 2,319 window masks from the first 450 updates of `run`, `tower3`, `coast`, `drain`, `skyway` and `idle` at 720p. Preparing the lists and copying them into simulated upload slots took 1,154,660 instructions, down from 1,280,146 (9.8%). Both versions wrote 209,546 bytes. The active lists matched byte for byte on x86-64 and under ARM64 emulation.

To reproduce the first row from the repository root, run the following with a local ROM.

```sh
build/linux/course/g3_course --play --rom "$rom" --route tower3 --frames 450 \
  --window-height 720 --window-tiles auto --scale 4 --skip-unchanged \
  --actor-vertices compact --near-mask on --timestamps
```

#### Joining actor overlays across comparison groups

The GPU intersects the affected tiles with the actor coverage mask. Only the first covered column in a run emits a quad. A dense dispatch shares a whole 32-tile row, so one quad can cover all four groups. A sparse dispatch checks the two entries already in each 32-bit camera word. They can join when both are live, touch each other and belong to the same row. A missing group, a gap or an unpaired last entry ends the run. This preserves each group's ownership of its own history and needs no synchronization between groups.

The [vertex shader](../shaders/present.vert) and its generated Metal counterpart use the same 32-bit layout. Bits 0–9 hold the starting tile in raster order, bits 10–14 hold the width minus one, bit 15 marks a transition and bit 16 enables water blending. Direct presentation and repaints use the same origin and width, with the flags supplied by the indirect draw's first vertex. The [host list](../include/g3/actors.hpp) holds at most 16 runs per row. Its allocation per frame slot fell from 3,088 to 1,552 bytes, including the 16-byte draw command.

On the 700-update `dodge` replay, the 720p window at 3× and the 1080p window at 4× both drew 66,330 actor tiles across 664 GPU comparison passes. Joining across groups reduced overlay quads from 15,441 to 9,994 (35.3%). Both builds checked 45,941 groups and uploaded 28,410 bytes of comparison data. These counts measure submitted work on Mesa llvmpipe. The effect on GPU time and energy needs hardware measurements.

```sh
python3 renderer/course/benchmark.py --rom "$rom" --route dodge --window-height 1080 --scale 4 --timestamps --runs 1
```

To measure both paths on the same GPU, alternate run order with

```sh
python3 renderer/course/benchmark.py --rom "$rom" --route relay --window-height 1080 --compare-window-tiles --runs 3 --timestamps
```

Use `--route run` for a shorter 450-tick test. For detailed 3D characters add `--scale 4`. The script checks the final game state and offscreen capture. It rejects a tile comparison when the window never used it. Check the reported drawable size, particularly with desktop scaling or fullscreen. For power tests, repeat without timestamps and measure energy at the same frame rate and brightness. The timing report separates the scene and the window pass.

To isolate background grouping, run the following command on an aligned display. The benchmark alternates `--window-tiles joined` and `--window-tiles on` in the same executable. It checks that both runs used GPU tile comparison and that the second mode used the tighter grouping rule for the actual game view. Each run must reach the same final state and offscreen pixels.

```sh
python3 renderer/course/benchmark.py --player build/linux/course/g3_course --rom "$rom" --route run --scale 4 --window-height 720 --compare-window-runs --runs 4 --timestamps
python3 renderer/course/benchmark.py --player build/linux/course/g3_course --rom "$rom" --route run --scale 4 --window-height 2160 --compare-window-runs --runs 4 --timestamps
```

Compare `background_pixels` with `background_runs`. Tighter rectangles reduce fragment work but can generate more vertices. Use `device_to_window_us_per_tick` to see the combined device cost. Then repeat without `--timestamps` to measure CPU time and pacing under normal playback.

These 720p results cover the first 450 ticks of each route at 4× actor resolution on Linux with Xvfb and Mesa software Vulkan. The counts include snapshot initialization. The actor draw is separate. The previous build used the `joined` rule at 720p.

| Route | Background pixels with `joined` | Background pixels with `auto` | Reduction | Quads with `joined` | Quads with `auto` |
| --- | ---: | ---: | ---: | ---: | ---: |
| World 1-1 (`run`) | 125,888,414 | 113,387,185 | 9.93% | 29,550 | 50,175 |
| World 2-3 (`drain`) | 14,080,770 | 13,510,390 | 4.05% | 6,106 | 8,146 |
| World 3-1 (`coast`) | 31,036,428 | 29,323,186 | 5.52% | 8,286 | 11,047 |

On `run`, the 720p rule saves about 27,842 background pixels per rendered frame at the cost of 46 extra quads in the same draw.

In four alternating pairs on this shared host, the median paired window time changed by −2.5% and scene plus window time by +3.4%. With timestamps off, paired process CPU time fell by 2.2% and main thread CPU time by 4.3%. Both CPU numbers were lower in three of four pairs. Comparing the two groups of runs by their separate medians instead gives +3.0% and +8.9%. The pixel counts were repeatable. Measure time and energy on the target GPU before drawing conclusions about speed or battery use.

#### Share columns between adjacent rectangles at 1080p and above

In `auto` and `on` modes, two adjacent rectangles can have different heights. Suppose the left rectangle spans all eight rows and the right one spans rows 2 through 6. If only row 4 changed in the last column on the left, the shorter rectangle can draw that column and skip three rows. Both rectangles move their shared edge by the same amount.

The [comparison shader](../shaders/changes.comp) checks up to three native columns from each end of a run. It stops at the first changed pixel outside the shorter rectangle’s rows. The two ends cannot meet even on a single eight-column tile. An actor leaving a tile requires complete restoration, so those boundaries stay fixed. The shader uses the column masks already in shared memory. It needs no additional barrier, draw, upload or readback.

These counts compare the first 450 ticks of each route against [66f6031](https://github.com/Parm-1/nsmbds-remaster/commit/66f6031cebbf41847a723851922f1ed5fa26f5f5) at 4× actor scale on Linux with Xvfb and Mesa lavapipe. The 720p control uses the existing half-tile rule. The number of quads stayed the same in both builds. The extra checks run on the GPU, so pixel savings alone cannot predict frame time or power.

| World | Window | Background pixels before | After | Saved | Reduction | Quads per replay |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 1-1 | 1280 × 720 | 113,387,185 | 113,387,185 | 0 | 0.00% | 50,175 |
| 1-1 | 1920 × 1080 | 239,483,506 | 236,333,616 | 3,149,890 | 1.32% | 83,925 |
| 1-1 | 3840 × 2160 | 960,719,826 | 948,311,920 | 12,407,906 | 1.29% | 83,925 |
| 2-3 | 1920 × 1080 | 29,681,451 | 29,505,162 | 176,289 | 0.59% | 10,514 |
| 3-1 | 1920 × 1080 | 64,574,543 | 64,177,476 | 397,067 | 0.61% | 15,037 |

#### Test split background rectangles

With `--window-tiles split`, the [compute shader](../shaders/changes.comp) can draw two smaller rectangles for a single tile at 1080p and above. It collects changes in four quadrants during the same comparison. It tries a horizontal and a vertical cut through the middle of the tile and takes the cheaper cut when it saves at least 16 of the 64 native pixels. Adjacent rectangles can still join within each half. Both halves use the existing indirect draw. This mode reserves 1,536 background rectangles, increasing history storage to 200 KiB per swapchain image at 1× or 104 KiB at higher scales. The default and `on` modes keep the smaller allocation.

```sh
python3 renderer/course/benchmark.py --rom "$rom" --route run --scale 4 --window-height 1080 --compare-window-splits --runs 4 --timestamps
```

The benchmark alternates `on` and `split` and checks the final player state and offscreen image. Repeat at `--window-height 2160` on a 4K display. The following historical counts predate the column sharing above. They come from the 450-tick route on Linux with Xvfb and lavapipe. The actor draw is separate.

| Output | Background pixels with `on` | Background pixels with `split` | Reduction |
| --- | ---: | ---: | ---: |
| 1920 × 1080 | 239,483,506 | 225,642,919 | 5.78% |
| 3840 × 2160 | 960,719,826 | 905,080,886 | 5.79% |

At both sizes, 17,389 of 158,103 background tiles split. The draw grew from 83,925 to 109,261 quads. In four preliminary alternating pairs before host list caching, median paired process CPU time changed by −0.27% at 1080p and +3.42% at 4K. That process includes the software Vulkan driver. Split mode remains opt-in pending GPU timing and energy measurements on hardware.

#### Test the displayed window without a ROM

The [window test](../tests/window_pixels.cpp) runs on an isolated 24-bit Xvfb display. It checks the actual X11 window, including both side bars and every nearest-neighbor sample of the 4:3 picture. It checks six background images per resolution in both default and split modes, with 12 presentations of each to exercise swapchain reuse. At 720p each mode adds six images to check the threshold between columns three and four on both sides of a seam. The test repeats the first six with `joined` as a reference. At 1080p and above the split tests add six images covering both cuts, adjacent runs and all 1,536 background rectangles. The generated pattern covers repeated, varying and sparse row masks. Thirteen additional images per resolution check the separate 4× actor overlay. At 1080p the test repeats at 3× and checks the 4× actor list in split mode. The cases cover overlapping squares, translucent water, adjacent and disjoint actor runs in one group and a background tile edited behind a stationary actor. Removing the actor must reveal the new color at 720p, 1080p, 1440p and 2160p. The [Linux workflow](../../.github/workflows/linux-vulkan.yml) enables the Khronos validation layer with synchronization checks for this window test. It also runs the existing actor and swapchain tests with presentation timestamps enabled.

With X11 development headers, Xvfb and xauth installed, run the following from the repository root.

```sh
cmake -S renderer -B build/linux -DCMAKE_BUILD_TYPE=Release -DG3_COURSE=ON -DG3_TEST_X11=ON
cmake --build build/linux --target g3_presentation g3_window_pixels
G3_TEST_WSI=x11 G3_TEST_TIMESTAMPS=1 xvfb-run -a -s "-screen 0 1920x1080x24 -nolisten tcp" build/linux/g3_presentation
SDL_VIDEODRIVER=x11 xvfb-run -a -s "-screen 0 3840x2160x24 -nolisten tcp" build/linux/g3_window_pixels
```

In the first transition two adjacent columns change on different interior rows in every pair of tiles. The test verifies the background area against GPU counters for each changed image, excluding snapshot initialization. At 720p, separating the two row bands replaces 96 wide rectangles with 768 small ones. At 1080p and above the tighter bounds replace 384 background rectangles with 768 in the same indirect draw. The earlier comparison checked only whether the first and last scanlines changed.

| Window | [Previous area](https://github.com/Parm-1/nsmbds-remaster/commit/feab3486cdf879add3801d44ce8584cfece45e94) | Current area | Reduction |
| --- | ---: | ---: | ---: |
| 1280 × 720 | 397,056 | 10,752 | 97.3% |
| 1920 × 1080 | 152,064 | 23,040 | 84.8% |
| 2560 × 1440 | 259,200 | 43,392 | 83.3% |
| 3840 × 2160 | 574,464 | 97,152 | 83.1% |

These are window pixels for one synthetic pattern on Mesa software Vulkan. The extra vertices can cost time too. Use the gameplay benchmark above to measure the combined cost and check energy on the target device.

### Verify incremental rendering

Run the optional pixel test with a USA cartridge. It compares instanced draws, a shared actor image and incremental terrain updates against individual fixed-count draws, three independent actor images and a full terrain redraw. The reference also rebuilds the complete atlas whenever the source graphics change. The comparison covers every RGBA pixel on every tick, including frames reused on screen. Use `--verify-castle` for the first castle hall (21,149 ticks), `--verify-sky` for World 1-5 (19,161 ticks), `--verify-ridge` to continue through the World 1-4 castle (16,553 ticks), `--verify-duel` for the boss fight and escape (14,517 ticks), `--verify-spire` to cover the climb to the boss door (12,985 ticks), `--verify-vault` for the side room round trip (11,566 ticks), `--verify-ascent` for the high tower Star Coin (11,226 ticks), `--verify-tower` for the first tower Star Coin (10,176 ticks), `--verify-summit` for the high route (8,445 ticks), `--verify-canopy` for the lower route (7,873 ticks) or `--verify-tiles` for the two-course relay (6,072 ticks). It uses two Vulkan devices and readback, so keep it separate from timing runs.

```sh
build/linux/course/g3_course_tests --verify-castle "$rom"
build/linux/course/g3_course_tests --verify-castle "$rom" --scale 4
build/linux/course/g3_course_tests --verify-sky "$rom"
build/linux/course/g3_course_tests --verify-sky "$rom" --scale 4
build/linux/course/g3_course_tests --verify-ridge "$rom"
build/linux/course/g3_course_tests --verify-ridge "$rom" --scale 4
build/linux/course/g3_course_tests --verify-duel "$rom"
build/linux/course/g3_course_tests --verify-spire "$rom"
build/linux/course/g3_course_tests --verify-walls "$rom"
build/linux/course/g3_course_tests --verify-vault "$rom"
build/linux/course/g3_course_tests --verify-ascent "$rom"
build/linux/course/g3_course_tests --verify-tower "$rom"
build/linux/course/g3_course_tests --verify-summit "$rom"
build/linux/course/g3_course_tests --verify-canopy "$rom"
python3 renderer/course/benchmark.py --rom "$rom" --compare-redraw --route canopy --runs 3
```

The verification commands accept `--scale 1` through `--scale 12` after the ROM path. The default is 1× (256 × 192). The 4× run compares all four channels at 1024 × 768 before window scaling. A mismatch reports the first differing pixel in the scaled image and the tick that produced it.

The Python command alternates incremental rendering and `--full-redraw` in one executable. Full redraw sends all 768 terrain tiles for each submitted frame and refreshes the whole 4:3 viewport. Both modes use the same actor cache, simulation and input sequence. Add `--window-height 720` to include presentation. Unpaced runs submit every tick. In paced runs both modes can skip identical images.

Before the pipe clock adjustment, `--verify-castle` matched every RGBA pixel of the 1× full redraw on all 21,149 ticks. It reused the previous image on 1,623 ticks. Incremental terrain rendering dispatched 6,338,485 workgroups. A redraw on every tick needs 16,242,432 groups, so this saves 61.0% of terrain workgroups. If the baseline also skips unchanged frames, the reduction is 57.7%. These are work counts. Both paths use the same game simulation and model loader. The [ROM trace checks](#compare-with-the-original-game) cover gameplay separately.

Before the [foreground mask update](#world-3-1-beach-and-underwater-opening), the 1× headless `castle` replay showed how much work the mask could save. In that run, 4,066,725 of 6,338,485 groups (64.2%) could bypass the foreground. The shorter `stars` replay marked 301,131 of 593,837 groups with either workgroup size. These fractions describe coverage. Actual time and energy savings depend on the device and scene.

```sh
python3 renderer/course/benchmark.py --rom "$rom" --route castle --timestamps --runs 1
python3 renderer/course/benchmark.py --rom "$rom" --route stars --compare-terrain-threads --timestamps --runs 1
```

Four alternating pairs against [9ac6863](https://github.com/Parm-1/nsmbds-remaster/commit/9ac686384a786e53462ecc7441408950d9903627) used Mesa llvmpipe with two workers on a shared Linux x86-64 VM. The headless 1× runs used the same inputs and omitted timestamp queries. Both builds produced identical final captures and issued the same terrain groups and actor draws. The table gives medians in microseconds per tick.

| Route | Main thread before | Main thread with mask | Process before | Process with mask | Elapsed before | Elapsed with mask |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `sky` | 17.55 | 18.05 | 912.91 | 893.58 | 783.25 | 768.37 |
| `castle` | 18.31 | 19.72 | 1,018.00 | 976.43 | 851.54 | 828.74 |

Process CPU time fell in three of four `sky` pairs and all four `castle` pairs. Main-thread medians increased on both routes. The CPU also executed Vulkan in these tests. VM load varied between runs. Repeat the [hardware checks](#check-power-use-on-hardware) before drawing conclusions about physical GPU performance or battery use.

The castle window checks sample 42 ticks starting at route ticks 19,272, 19,670, 20,504 and 20,711 at 720p, 1080p, 1440p and 2160p respectively. At 1× and 4× all 336 presented frames matched the centered 4:3 reference including the side borders. The checks used Mesa software Vulkan on Linux. The x86-64 and emulated ARM64 builds also produced identical 1× images at 27 points in the hall.

Before the [tower camera change](#tower-camera-during-pipe-launches), the shorter `--verify-sky` test matched the full RGBA redraw on all 19,161 ticks at both 1× and 4×. It reused 1,646 images.

| Full redraw baseline for `sky` | Full workgroups | Incremental workgroups | Reduction |
| --- | ---: | ---: | ---: |
| All 19,161 ticks | 14,715,648 | 5,330,455 | 63.8% |
| Only the 17,515 submitted frames | 13,451,520 | 5,330,455 | 60.4% |

The World 1-5 window checks sample 42 ticks each at the springs, pulley lifts, red ring and vertical Koopa. The samples start at route ticks 16,750, 17,394, 17,979 and 18,197 at 720p, 1080p, 1440p and 2160p respectively. At 1× and 4×, all 336 presented images matched the centered 4:3 reference, including the side borders. The tests used Mesa software Vulkan on Linux.

Before the tower camera change, `--verify-ridge` at 1× matched all 16,553 full redraws through World 1-4 and reused 1,570 images. The two-course `--verify-tiles` check matched all 6,072 ticks and reused 481 images.

The following comparison counts terrain workgroups before and after tracking the horizontal starting offset within each source tile. Both builds used the older padded actor bounds. The baseline [99b6cb9](https://github.com/Parm-1/nsmbds-remaster/commit/99b6cb949f01ea5306f815f1a04fb2fd7100d657) already skips hidden background tiles and reuses a shared actor image.

| Route | Ticks | Before | After | Reduction |
| --- | ---: | ---: | ---: | ---: |
| `idle` at the start of World 1-1 | 450 | 13,164 | 12,625 | 4.1% |
| `stars` through World 1-1 | 3,116 | 626,306 | 601,024 | 4.0% |
| `relay` through World 1-2 | 6,072 | 1,567,921 | 1,516,114 | 3.3% |
| `ridge` through World 1-4 | 16,553 | 4,466,328 | 4,390,137 | 1.7% |
| `sky` through World 1-5 | 19,161 | 5,450,937 | 5,330,455 | 2.2% |

On `sky`, the difference of 120,482 groups saves 7,710,848 terrain shader invocations. The display, actor draws, atlas setup and CPU simulation have separate costs. Use [hardware measurements](#check-power-use-on-hardware) for GPU time and energy.

In an isolated CPU test on a Linux x86-64 VM, median background tracking time fell from 148.08 to 132.47 ns per tick. The new tracker used less CPU time in 30 of 32 pairs. The test replayed the camera positions and cell edits 16 times per sample, including tracker setup at all 12 room entries. The two versions ran in alternating order on the same logical CPU after two warm-up pairs. This measurement excludes simulation, actor updates and Vulkan calls.

The broader [portable core benchmark](#portable-core) on `duel` showed a smaller difference. Simulation and scene preparation together took 546.7 ns per tick before the change and 541.2 ns after it, with lower CPU time in 14 of 24 pairs. Simulation alone varied by more than that difference. These timings do not establish a whole-game speedup.

**The complete native player ran slower on software Vulkan.** The table compares the release builds for [99b6cb9](https://github.com/Parm-1/nsmbds-remaster/commit/99b6cb949f01ea5306f815f1a04fb2fd7100d657) and [0f4a560](https://github.com/Parm-1/nsmbds-remaster/commit/0f4a560263e886744ea7e57ca62a8951b0e24228) on the same shared x86-64 VM. Each row gives medians from four alternating pairs of the uncapped, headless `sky` replay at 1×. Mesa llvmpipe used two worker threads. The second test ran after the other checks finished.

| Available logical CPUs | Previous FPS | Current FPS | Throughput change | Process CPU time per tick |
| --- | ---: | ---: | ---: | ---: |
| 0 and 4 | 1,130.09 | 1,069.78 | −5.3% | 1,013.78 to 1,039.54 µs |
| 0, 2 and 4 | 1,311.66 | 1,243.53 | −5.2% | 934.53 to 949.96 µs |

Here the same CPUs run gameplay and execute the Vulkan shaders. The measured reduction in terrain work did not translate to lower overall CPU time in either test. See [actor instancing](#actor-instancing-on-the-six-course-replay) for the subsequent renderer comparison. The effect on frame time and energy with a physical GPU is still unknown.

With `--previous`, the benchmark checks both players’ controller inputs and route lengths before timing. The linked `glide-run` and `tower5-run` inputs changed when the Tower moved before 5-3. Use `frost-run` or either standalone course to compare against an earlier build.

To compare release builds on one device, set `previous` to the path of the earlier `g3_course` executable and run

```sh
python3 renderer/course/benchmark.py --player build/linux/course/g3_course --previous "$previous" --rom "$rom" --route sky --runs 3
```

Run the paced test without a window to measure the cost of the simulation and rendering. Set `--route` to `idle`, `run`, `mushroom`, `hill`, `damage`, `triple`, `pipe`, `finish`, `fire`, `stars`, `relay`, `canopy`, `summit`, `tower`, `ascent`, `vault`, `spire`, `walls`, `duel`, `ridge`, `sky`, `castle` or `hall`.

```sh
python3 renderer/course/benchmark.py --rom "$rom" --route idle --realtime --timestamps --runs 3
```

To include the cost of displaying the game, run the same fixed route in a window. Use `--fullscreen` in place of `--window-height 720` for the current desktop. Both options pace gameplay. The three short routes run for 450 ticks. The hill route runs for 1,017 ticks and the two Koopa routes for 1,293 each. The pipe route runs for 1,932 ticks. The World 1-1 castle routes take 2,725 ticks for `finish` and 3,116 for `stars`. The two-course `relay` takes 6,072 ticks. Escape still exits. Keep the window size fixed and check the reported `drawable` value.

```sh
python3 renderer/course/benchmark.py --rom "$rom" --route run --window-height 720 --scale 4 --runs 3
```

For a longer gameplay sample, run

```sh
python3 renderer/course/benchmark.py --rom "$rom" --route pipe --window-height 720 --scale 4 --runs 3
```

This 32.2-second sequence at 60 Hz starts at the default World 1-1 entrance, collects the mushroom, enters the underground room and returns to the surface. The expected result is two transfers, 26 coins, two stomps, Super form and zero deaths. The benchmark rejects an incomplete round trip.

To continue from the return pipe to the castle, run

```sh
build/linux/course/g3_course --rom "$rom" --play --route finish --window-height 720 --scale 4
python3 renderer/course/benchmark.py --rom "$rom" --route finish --scale 4 --timestamps --runs 3
```

The finish route uses ordinary controller inputs. The benchmark checks for 29 regular coins, one Star Coin, two stomps, Super form, zero deaths and a top-of-pole 1-Up at the end.

To collect all three Star Coins on the way to the castle, run

```sh
build/linux/course/g3_course --rom "$rom" --play --route stars --window-height 720 --scale 4
python3 renderer/course/benchmark.py --rom "$rom" --route stars --scale 4 --timestamps --runs 3
```

The 51.9-second route at 60 Hz uses a high jump in the cave and a ground pound on the surface. It finishes with 32 regular coins, five stomps, Super form, zero deaths and a 1-Up. `star_coins` counts collected Star Coins and `star_mask` gives their bits in course order. A mask of 7 means all three. `cleared`, `goal_points` and `goal_one_up` describe the goal result. `seconds` reports the time left rounded up and `time_bonus` reports points from the countdown separately from the flagpole award.

### Play multiple courses with scripted controls

```sh
build/linux/course/g3_course --rom "$rom" --play --route relay --window-height 720 --scale 4
python3 renderer/course/benchmark.py --rom "$rom" --route relay --timestamps --runs 3
```

The relay uses the 3,116 inputs of `stars` followed by 2,956 inputs in World 1-2. It starts the second course in Super form, collects nine coins in the shaft, takes the first Star Coin and loses the power-up to a Koopa before the low pipe. It rides the seesaws for 185 ticks in total. The expected result is Small at the second castle with 54 regular coins, four Star Coins across both courses, one bonus life and zero deaths. The final pole earns 200 points and the second countdown earns 17,450. `final_course` identifies the last course. `star_mask`, `star_coins`, `pipes` and `stomps` refer to that course. `total_star_coins` includes earlier clears.

To continue through World 1-3, use the longer route.

```sh
build/linux/course/g3_course --rom "$rom" --play --route canopy --window-height 720 --scale 4
python3 renderer/course/benchmark.py --rom "$rom" --route canopy --timestamps --runs 3
```

The `canopy` route adds 1,801 inputs, with 99 ticks on moving mushrooms and one stomp. It reaches the third castle with 64 regular coins, four Star Coins across three courses, one bonus life and zero deaths. The goal awards 400 points plus an 18,500-point time bonus.

For the high route, use

```sh
build/linux/course/g3_course --rom "$rom" --play --route summit --window-height 1080 --scale 4
python3 renderer/course/benchmark.py --rom "$rom" --route summit --timestamps --runs 3
```

The `summit` route shares the first 6,072 inputs with `canopy`. The next 2,373 inputs include 890 ticks of spin flight, 88 of them diving. It collects all three Star Coins in World 1-3 and finishes with seven across the three courses, 78 regular coins, one bonus life and zero deaths. The goal awards 4,000 points and a 17,900-point time bonus.

To continue past the tower checkpoint, run

```sh
build/linux/course/g3_course --rom "$rom" --play --route ascent --window-height 1080 --scale 4
python3 renderer/course/benchmark.py --rom "$rom" --route ascent --compare-redraw --runs 3
```

The 10,176-tick `tower` route adds 1,731 inputs after the third castle. It stops with 96 regular coins, eight Star Coins, one bonus life, zero deaths and 462 seconds remaining. The `ascent` route adds 1,050 more inputs. It reaches the third tower Star Coin with 99 regular coins, nine Star Coins, one bonus life, zero deaths and 438 seconds remaining. Neither test clears the tower.

To include the launch pipe, wall slide and both doors, run

```sh
build/linux/course/g3_course --rom "$rom" --play --route vault --window-height 1080 --scale 4
python3 renderer/course/benchmark.py --rom "$rom" --route vault --compare-redraw --runs 3
```

The 11,566-tick `vault` route follows `ascent` for 10,639 inputs. It takes a different path to the checkpoint and visits the side room. Collecting 11 coins in the shaft earns a second bonus life. The player returns to the main view at (472, 1344) with seven regular coins, nine Star Coins across the four courses, no deaths and 437 seconds remaining. The tower Star Coin mask is 3 for this path and 5 for `ascent`.

To watch the climb through the upper shaft or measure window shading on your GPU, run

```sh
build/linux/course/g3_course --rom "$rom" --play --route spire --window-height 1080 --scale 4
python3 renderer/course/benchmark.py --rom "$rom" --route spire --window-height 1080 --compare-window-tiles --runs 3 --timestamps
```

The 12,985-tick `spire` route adds 1,419 inputs to `vault`. It finishes at (327, 224) with 406 seconds left, 17 regular coins, ten Star Coins across the four courses, two bonus lives and zero deaths. The player is standing still in front of the red door.

To measure the moving walls without playing the three earlier courses, use `walls`. It starts at the tower entrance in slot 1-7 with fresh counters and replays the final 4,540 inputs of `spire`. It passes through both side room doors and reaches the same red door with 39 regular coins, all three tower Star Coins and zero deaths.

```sh
build/linux/course/g3_course --rom "$rom" --play --route walls --window-height 1080 --scale 4
python3 renderer/course/benchmark.py --rom "$rom" --route walls --gpu low-power --scale 4 --timestamps --runs 3
```

To enter the arena and watch the clear, run

```sh
build/linux/course/g3_course --rom "$rom" --play --route duel --window-height 1080 --scale 4
python3 renderer/course/benchmark.py --rom "$rom" --route duel --compare-redraw --runs 3
```

The `duel` route adds 1,532 ticks. Its jumps produce three hits, with the second rebound setting up the last jump. It finishes at (353, 496) after the boss leaves the screen. The final state includes 17 regular coins, ten Star Coins, two bonus lives, zero deaths and a time bonus of 19,600. The benchmark stops before the transition to World 1-4.

```sh
build/linux/course/g3_course --rom "$rom" --play --route ridge --window-height 1080 --scale 4
python3 renderer/course/benchmark.py --rom "$rom" --route ridge --compare-redraw --runs 1
```

The `ridge` replay adds 2,036 ticks after the tower. It keeps the ten earlier Star Coins, takes the upper route in World 1-4 and finishes at (3816, 480) with 27 regular coins, two bonus lives, zero deaths, 8,000 flagpole points and a time bonus of 18,250. It does not collect a Star Coin in World 1-4.

```sh
build/linux/course/g3_course --rom "$rom" --play --route sky --window-height 1080 --scale 4
python3 renderer/course/benchmark.py --rom "$rom" --route sky --compare-redraw --runs 1
```

The `sky` replay adds 2,608 ticks in World 1-5 for a total of 19,161. It reaches the castle at (6376, 752) with 41 coins, twelve Star Coins, two bonus lives and zero deaths. It collects two red coins, earns 1,000 points at the pole and gets a time bonus of 17,600.

To cross the first castle hall, run

```sh
build/linux/course/g3_course --rom "$rom" --play --route castle --window-height 1080 --scale 4
python3 renderer/course/benchmark.py --rom "$rom" --route castle --gpu low-power --scale 1 --timestamps --runs 3
```

The `castle` route appends 1,988 inputs to `sky`. After 21,149 gameplay ticks the player stands still at (4280, 432) with 57 coins, thirteen Star Coins, two bonus lives, 456 seconds remaining and no deaths. The benchmark checks that the checkpoint is active and the castle remains uncleared.

To measure the hall alone, use `--route hall`. It starts at the default World 1-8 entrance with a fresh inventory. The controller inputs are identical to the final 1,988 ticks of `castle`. The player collects 16 coins and one Star Coin, activates the checkpoint and reaches the same door with 456 seconds left. A paced run takes about 33 seconds. Use the verification command separately from timing runs because it reads back every frame.

```sh
build/linux/course/g3_course --rom "$rom" --play --route hall --window-height 1080 --scale 4
build/linux/course/g3_course_tests --verify-hall "$rom" --scale 4
python3 renderer/course/benchmark.py --rom "$rom" --route hall --gpu low-power --scale 1 --runs 5
```

To play through the boss door, use `bridge` for the 4,223 ticks from the hall entrance or `castle-clear` for all 23,384 gameplay ticks from World 1-1. Both end in area 3 at (1288, 464) with the second castle Star Coin, no deaths and a time bonus of 22,350. The full run brings 41 regular coins into the hall and finishes with 57 regular coins, thirteen Star Coins and two bonus lives.

```sh
build/linux/course/g3_course --rom "$rom" --play --route castle-clear --window-height 1080 --scale 4
build/linux/course/g3_course_tests --verify-bridge "$rom" --scale 4
build/linux/course/g3_course_tests --verify-castle-clear "$rom" --scale 1
python3 renderer/course/benchmark.py --rom "$rom" --route bridge --compare-actor-clears bounds,retained --runs 2
```

The optional ROM test compares the red door and exit sequence with a clean-save USA replay. It checks 2,234 player samples including fixed-point position, velocity, form, both coin counts and remaining time (`d6cf4db2`). It skips the black tick between removal and creation of the player. A second check covers the boss's position on all 1,079 ticks from the encounter trigger through the defeat (`b7773035`). The Vulkan commands compare each incremental frame with a full native redraw. Original DS graphics differ from the native view.

On software Vulkan, `bridge` at 1× and 4× reused 153 frames and ran 1,563,775 of the 3,243,264 terrain workgroups needed for full redraws. The 1× `castle-clear` run reused 1,778 frames and ran 6,571,673 of 17,958,912 terrain workgroups. These counts measure how much terrain the renderer processed. Hardware timings and power use depend on the device.

For the alternate route from the hall entrance, include the bonus room and both pipe transfers.

```sh
build/linux/course/g3_course --rom "$rom" --play --route castle-stars --window-height 1080 --scale 4
build/linux/course/g3_course_tests --verify-castle-stars "$rom" --scale 4
python3 renderer/course/benchmark.py --rom "$rom" --route castle-stars --compare-actor-clears bounds,retained --runs 2
```

The 3,189-tick route reaches the boss door at (4278, 432) with 20 coins, all three Star Coins, two stomps, 438 seconds and no deaths. The Vulkan check compares every pixel of the incremental image with a full native redraw, including frames where the renderer reuses the previous result. At 1× and 4× it reused 165 frames and dispatched 1,279,735 terrain workgroups instead of 2,449,152. This counts workgroups and does not measure power use.

The optional `g3_course_core_tests "$rom"` run carries 41 regular coins from World 1-5. It checks the player’s fixed-point position, velocity, form, coin counts and clock against the USA game for all 3,189 ticks (checksum `246c73ca`). The camera check covers the 3,103 visible ticks (`d062abbb`). The two cameras switch rooms one tick apart during the first blackout. Timing comes from a clean save. Resuming from an emulator snapshot can change pipe loading times. The checks cover this input sequence only.

The portable tests also check 522 ticks against the ROM through the first gap to the next wall. Two shorter runs check the jump cutoff at the edge. The game accepts a jump on the last grounded tick. A tick later, the player starts falling even though vertical speed briefly stays at zero.

### World 1-2 secret exit

Stand on the left side of the second seesaw to raise the right end. Jump across the board, then leap onto the ceiling above the ordinary exit. Drop below the upper pipe for the third Star Coin, jump back up and take the pipe outside. The red flag leads to the World 1 Tower (slot `1-7`). Press Enter after a live clear to follow that path.

```sh
build/linux/course/g3_course --rom "$rom" --play --route relay-secret --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-relay-secret "$rom" --scale 1 --compact
python3 renderer/course/benchmark.py --rom "$rom" --route relay-secret --runs 3
```

The [replay](relay_secret.hpp) follows `relay` from 1-1 until the player brakes on the seesaw. It carries three Star Coins into 1-2 and collects the first and third there. Both flags are in area 2. The secret route ends in view 1 with 49 coins, one bonus life and zero deaths. The flag awards 200 points and the clock adds 16,800.

### World 1 bonus rooms

**World 1-1** · After the first Star Coin, jump onto the row of blocks before the green pipe. Hit the middle block in the row above. Jump up beside the vine and hold Up to grab it. Hold Run to climb faster. In the cloud room, jump through the red ring, collect the eight red coins and turn back to catch the Fire Flower.

The two gaps return to different places. Drop through the inner gap and steer left as you fall to reach the underground pipe. Running to the far gap picks up three more coins on the last cloud and returns beyond that pipe. The [`opening-vine` replay](world_one_stars.hpp) takes the inner gap, visits both bonus rooms and reaches the flag in Fire form with 40 coins and three Star Coins.

**World 1-2** · Jump onto the first pipe after the checkpoint and hold Down. In the bonus room, jump toward the low brick row and hit it from below. Walk right into the side pipe. The `relay-bonus` replay starts with the usual 1-1 clear, takes this detour as Super, then rejoins `relay-stars` on the way to the red flag. It ends with 60 regular coins and six Star Coins across both courses.

```sh
build/linux/course/g3_course --rom "$rom" --play --route opening-vine
build/linux/course/g3_course --rom "$rom" --play --route relay-bonus
for route in opening-vine relay-bonus; do
    for scale in 1 4; do
        build/linux/course/g3_course_tests "--verify-$route" "$rom" --scale "$scale" --compact
    done
done
```

The native tests cover both cloud-room returns and compare incremental Vulkan output with full redraws on the two complete routes. Matching DS captures for these detours are still needed.

### World 1 Star Coin clears

The [two longer replays](world_one_stars.hpp) use ordinary button inputs. Each starts a new game in its starting course. The shorter `relay-secret`, `castle-stars` and `bridge` inputs remain available for earlier measurements.

* **World 1-2** · Start in 1-1 and keep Super through the pipe into 1-2. Stomp the Koopa under the low ceiling, jump to break the bricks and carry the shell across the gap. Stand on the seam above the second Star Coin and release the shell. Jump straight up, then hold Down through all three brick rows. Jump back out and use the seesaw route above for the third coin. The red flag banks six Star Coins across the two courses.
* **World 1 Castle** · Follow `castle-stars` through the bonus room and back to the red door. The longer route goes through that door, crosses the bridge and hits the switch with all three Star Coins. It finishes with 20 regular coins and a 21,500-point time bonus.

```sh
build/linux/course/g3_course --rom "$rom" --play --route relay-stars
build/linux/course/g3_course --rom "$rom" --play --route castle-stars-clear
for route in relay-stars castle-stars-clear; do
    for scale in 1 4; do
        build/linux/course/g3_course_tests "--verify-$route" "$rom" --scale "$scale" --compact
    done
done
```

The tests check the native run and compare incremental rendering with full redraws. These two inputs have no corresponding frame-by-frame DS reference capture.

### World 1 Tower hidden passage

Start with `--play --course 1-7`. After the first Star Coin, use the launch pipe and slide down the left wall to the door. In the moving-block room collect the second Star Coin, then jump right above the return door as the stones open. The gap is three tiles high. In the next room jump over the step, stand under the ceiling pipe and jump while holding Up. The pipe leads back to the upper shaft. Jump left onto the last launch pipe and hold Down to reach the boss door.

```sh
build/linux/course/g3_course --rom "$rom" --play --route tower-passage --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-tower-passage "$rom" --scale 1 --compact
python3 renderer/course/benchmark.py --rom "$rom" --route tower-passage --runs 3
```

The [5,601-input replay](tower_passage.hpp) starts with fresh counters and uses the first 2,924 inputs of `walls`. It clears the Tower with the first two Star Coins, 29 coins and a 20,200-point time bonus. The third Star Coin is on the staircase this route skips. Press Enter after the boss in live play to continue to 1-4.

For the secret exit, start with a Blue Shell in reserve. In the hidden room press **R** and wait under the item. Hold Run and Right, jump over the step and keep Run held while the shell rebounds through the three bricks. Jump to hit the lowest brick above the ledge, then jump into the opening on the next approach. The wall pipe leads to the red flag. Jump over the step at the flag and clear the course to open the World 1 cannon in slot `1-9`.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 1-7 --shell-reserve
build/linux/course/g3_course --rom "$rom" --play --route shell-passage
build/linux/course/g3_course_tests --verify-shell-passage "$rom" --scale 4 --compact
python3 renderer/course/benchmark.py --rom "$rom" --route shell-passage --runs 3
```

The [Blue Shell replay](shell_passage.hpp) follows the first 3,070 updates of `tower-passage`. It releases the reserve before update 3,070 (counting from zero) and clears in 4,754 updates with two Star Coins, 29 coins and a 20,700-point time bonus. `--print-inputs` exports buttons only. Replaying those inputs interactively also needs the reserve and the R press.

`--shell-reserve` supplies a practice item at a fresh course entrance. Use a new file with `--progress` to save the clear, then omit `--shell-reserve` when resuming. Older builds cannot read a save containing the new form or reserve. The [World 1-A replay](#world-1-a-shark-passage) earns the form from a roulette block. Other sources of items, enemy interactions and slope behavior still need work. The replay checks the native passage and unlock. Original DS timing and appearance remain unverified.

### World 1-5 spring bonus

Start in World 1-5 and collect the first two Star Coins. Before the checkpoint, stand on the left pulley lift to raise the platform under the ceiling pipe. Jump across, then jump again and hold Up under the pipe. In the bonus room, ride the rocking mushroom and tap Jump as you land on the spring below the third Star Coin. Falling past the springs returns you just above the checkpoint.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 1-5
build/linux/course/g3_course --rom "$rom" --play --route sky-stars
build/linux/course/g3_course_tests --verify-sky-stars "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-sky-stars "$rom" --scale 4 --compact
```

The [replay](sky_stars.hpp) starts small with an empty reserve. It reaches the flag in 3,506 updates with three Star Coins, 23 regular coins, four stomps and no deaths. The existing `sky` replay still starts in World 1-1 and takes the shorter path past the pipe.

The bonus room uses the [traveling mushroom](../../src/ov090/traveling_rocking_mushroom.cpp) and the same 13 spring platforms parsed from the cartridge. Six adjacent return zones below the room share one destination in the main area. This route checks the native simulation and Vulkan redraws. Exact DS timing and visual fidelity still need comparison.

### World 1-A shark passage

World 1-A uses internal slot `1-6`. Hold Down on the opening pipe. Swim up into the first ceiling pipe after the first Star Coin to reach the island. Jump up the brick platforms for the second Star Coin and take the right-hand pipe back underwater. The third coin sits on a high ledge before the final ceiling pipe.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 1-6
build/linux/course/g3_course --rom "$rom" --play --route sharks --frames 5518
build/linux/course/g3_course_tests --verify-sharks "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-sharks "$rom" --scale 4 --compact
build/linux/course/g3_course --rom "$rom" --play --route shark-shell --frames 6443
build/linux/course/g3_course_tests --verify-shark-shell "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-shark-shell "$rom" --scale 4 --compact
```

The [`shark-shell` replay](shell_passage.hpp) starts small with an empty reserve. Swim under the roulette block after returning from the island. Strike it when the Blue Shell appears, let the shell catch up on the seabed and approach the third Star Coin from the right. Release Run to climb the steps after the final pipe. This route finishes in 6,443 updates with all three Star Coins, eight regular coins and no deaths. With `--progress` in interactive play, the earned form carries into World 1 Castle.

The [original roulette block](../../src/ov054/roulette_block.cpp) defines two rows. Each cycles through Mushroom, Fire Flower and Star, then Blue Shell or Mini Mushroom. The native block holds each icon for ten updates while near the camera. A hit from below or a ground pound locks the prize. When the bump ends, the block becomes a used tile. The renderer reuses the item sprites and clips the rising prize to the top of the tile. Camera activation, special strikes and exact timing against DS hardware still need comparison.

The `sharks` replay reaches the flag in 5,518 updates with four pipe transfers, all three Star Coins, nine ordinary coins and no deaths. A second test stays underwater, skips the island and reaches the flag in 5,216 updates with the first and third Star Coins. The main replay covers both [shark creators](../../src/ov078/hojiro_creator.cpp) and all four attacks from behind. The [native simulation](shark.cpp) uses the [decomp movement tables](../../src/ov078/hojiro.cpp). It reserves the shark list at room entry and shares a single set of swim poses across the actors. The bubble bumpers use the same collision and recoil as the moray course.

Ambush timing, the underwater random sequence, tilted collision and defeat effects can differ from the DS. Flying item blocks are still missing. The Vulkan tests compare the port's full and incremental render paths. Matching DS footage has not been verified.

### World 2-A spinning pads

Start World 2-A with `--play --course 2-7`. Jump from a spinning pad to glide over the river. Near the end, hold Down on the green pipe to swim through the submerged passage. For the secret exit, slow down over the last Koopa and rebound onto the ledge. Hold Right to enter the upper pipe. Grab the third Star Coin before leaving the small room.

| Replay | Flag | Updates | Star Coins | Stomps | Pipe transfers |
|---|---|---:|---:|---:|---:|
| `spin-river` | Normal | 2,877 | 2 | 1 | 1 |
| `spin-river-secret` | Secret | 2,943 | 3 | 2 | 2 |

```sh
build/linux/course/g3_course --rom "$rom" --play --course 2-7
build/linux/course/g3_course --rom "$rom" --play --route spin-river-secret --frames 2943
for route in spin-river spin-river-secret; do
  build/linux/course/g3_course_tests "--verify-$route" "$rom" --scale 1 --compact
  build/linux/course/g3_course_tests "--verify-$route" "$rom" --scale 4 --compact
done
```

Both [replays](desert.cpp) cross the checkpoint, collect eight ordinary coins and clear without a death. Idle pads share one rotation angle. Each pad still tracks contact, compression and its return to the [original rotation cycle](../../src/ov010/rotating_platform.cpp). The tests compare the port's incremental and full Vulkan output. They do not verify DS timing, pixel accuracy or world map unlocks.

### World 2-1

To explore the Mini maze, use `--play --course 2-1 --mini-reserve`. After the checkpoint, drop beside the tall step and press **R**. Take the Mini Mushroom, hold Down on the small pipe and work your way down the left side of the maze. Cross the bottom and climb back through the middle. Jump while holding Up at the top right pipe. A controller test returns to the desert with 36 coins and one Star Coin.

The [`desert-stars` replay](desert_stars.hpp) takes all three Star Coins to the flag. Jump between the hanging pipes and hold Jump a little longer for the second coin. Past the checkpoint, run off the edge onto the low ledge to collect the third. Brake, jump left and turn back to the right to clear the last Pokey. This route takes 2,381 updates and finishes with 21 regular coins, 800 flag points and a time bonus of 13,100.

When a horizontal lift crosses a one-way ledge, a player centered on the ledge keeps their footing. A player with just a trailing foot over the edge can still board the lift. The cartridge test checks the fixed-point position, velocity, form, coin counts and remaining time on all 2,381 updates of `desert-stars` through the flag sequence. The reference excludes the 57 regular coins earned before World 2. Start the DS comparison from a fresh boot. Restoring a save state before World 2-1 can shorten the pipe transition by one update. The [paired benchmark](../play/README.md#world-2-1) runs the same controls from a clean DS boot.

Use `desert` for the 2,357 ticks from the desert entrance to the clear. Use `dunes` for the 25,741 gameplay ticks from World 1-1. These routes use the same desert inputs. Starting directly earns 24 coins and one Star Coin. The full run finishes with 81 coins, fourteen Star Coins, two bonus lives and zero deaths. Both take one pipe and earn 800 flagpole points and a time bonus of 13,100.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 2-1 --window-height 1080 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route dunes --headless --scale 1
build/linux/course/g3_course --rom "$rom" --play --route desert-stars --window-height 720
build/linux/course/g3_course_tests --verify-desert-stars "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-desert "$rom" --scale 4
build/linux/course/g3_course_tests --verify-dunes "$rom" --scale 1
python3 renderer/course/benchmark.py --rom "$rom" --route desert --compare-actor-clears bounds,retained --runs 2
```

The optional cartridge test compares the player position, velocity, form, coins, Star Coin count and remaining time with a clean USA replay across all 2,357 ticks. It checks the integer camera position outside the room switch under black and the final close-up. The native view keeps its full 4:3 framing during the salute. Separate checks cover a missed opening jump and a fall into quicksand.

The Vulkan tests compare every pixel of the incremental renderer with a full native redraw at the selected scale. The [paired benchmark](../play/README.md#world-2-1) times the original game and the native port on the same controller sequence.

### World 2-2

Press Enter after World 2-1 or start with `--play --course 2-2`. Run under the first group of Koopas. After the second group, jump across the pipe and use the next jump to stomp Lakitu above the red pipe. Cross the checkpoint, jump from the cannon rim and ride both rocking mushrooms. Press Enter after the flagpole exit to continue into World 2-3.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 2-2 --window-height 1080 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route cloud-run --headless
build/linux/course/g3_course --rom "$rom" --play --route cloud-stars --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-cloud-stars "$rom" --scale 4
build/linux/course/g3_course_tests --verify-cloud "$rom" --scale 4
build/linux/course/g3_course_tests --verify-cloud-run "$rom" --scale 1
```

| Replay | Start | Gameplay ticks | Coins | Star Coins | Bonus lives |
|---|---|---:|---:|---:|---:|
| `cloud` | 2-2 | 1,896 | 6 | 0 | 0 |
| `cloud-run` | 1-1 | 27,637 | 87 | 14 | 2 |
| `cloud-stars` | 2-2 | 4,353 | 43 | 3 | 0 |

The two surface routes clear World 2-2 with one stomp, the checkpoint, 100 flagpole points, 18,400 time bonus points and zero deaths. The cartridge test compares fixed-point position, velocity, form, both coin counts and the clock against a clean USA replay for every tick of the surface route (checksum `4bc94868`). It checks Lakitu's movement on both approaches and checks the camera outside the victory zoom. The native view keeps the full 4:3 frame during that zoom.

The [cloud encounter](cloud.cpp) runs on fixed simulation ticks. Models, animation poses and the two platform widths are prepared once. Spinies reuse four slots. The loader maps static pipe graphics from the ROM into unused terrain characters. Vulkan bakes the pipe tiles with the rest of the terrain, so scrolling past a pipe requires no separate draw. The [paired benchmark](../play/README.md#world-2-2) uses the same inputs in both runtimes.

The [three-coin route](cloud_stars.hpp) starts in Small form. Collect the Mushroom. Wait for Lakitu to pass the Flower block before hitting it. Collect the Fire Flower, shoot Lakitu and land on the empty cloud. Steer up and right for the first Star Coin. Jump off before the cloud disappears. Ground pound through both rows of bricks and run right for the second coin. Past the checkpoint, press Down on the cannon rim and hold Up near the top of the launch to enter the ceiling pipe. Use the second cannon to reach the last coin, drift right onto the return pipe and finish in Fire form.

The USA cartridge in melonDS and the native player received the same 4,353 inputs from the World 2-2 entrance. On every tick through the clear, both runs agree on player X and Y to 1/4,096 of a pixel, player form, Star Coin count and ordinary coins gained. The melonDS save starts with 81 coins. Subtract that starting balance modulo 100 to compare the 43 coins collected here.

The [cartridge test](core_tests.cpp) checks the full position and coin histories using checksums. It also checks the Star Coin pickups on ticks 1,469, 2,114 and 3,301, the room transfers on ticks 2,930 and 3,589 and a deathless finish. The player checks for coins before the cloud moves. The return pipe holds the closed iris ten ticks longer than the outbound pipe.

The shorter 1,582-tick cartridge comparison covers the first launch and entry to the bonus room. Platform bumps from below, hand positions during throws, shell bounces and some enemy animations differ from the DS. The Vulkan tests compare two native render paths. They do not establish pixel identity with the DS.

On the 1,896-tick replay at 1× and 4×, Vulkan dispatched 677,170 terrain workgroups out of 1,456,128 and reused 136 frames. Across all nine courses at 1×, it dispatched 7,939,143 out of 21,225,216 and reused 2,126 frames. These counts measure the work skipped by the incremental renderer. Device power and frame time require hardware measurements.

### World 2-3

Press Enter after clearing World 2-2, or start at the surface with `--play --course 2-3`. Run right, jump onto the pipe and press Down. Release the controls as you enter. The slope carries the player through five green Koopas. Run right at the bottom, jump above the manhole cover and press Down in midair. The ground pound breaks the cover and starts the second slide. Hold Left to pass through the first swinging gate.

Jump past the diving bat. Jump left again and stop above the stack of three covers. Jump and press Down to break through all three in one dive. Follow the slide to the right and wait for the yellow gate to swing down. It forms a bridge. Jump before the plant, turn back left and jump through the upward gate. Run right above the plant and drop through the two downward gates. Continue right through the side passage to reach the checkpoint. If you backtrack, the covers reset. A subsequent death still returns you to the checkpoint.

In the next room, run right for the two coins against the wall. Turn left into the shaft and head right under the overhang. Double back and jump through the ledge. Tap Jump to step on the orange switch. Turn right and keep running as the water rises. Tap Jump repeatedly to swim up the shaft and right through the line of seven coins. The second side passage takes you to area 2, view 2.

Jump across the giant plant as the tunnel opens. Jump up the diagonal passage, then climb the platforms at the right wall. Before the gate, jump up the next shaft. Leap over the trapdoor and turn left to land on the red switch. It makes five red blocks solid for 540 ticks. Hold Left, drop through the flaps and loop back along the bottom. Climb two ledges, then run right through the gate and over the blocks. Keep moving right to exit through the wall. Jump from the surface to grab the flagpole.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 2-3 --window-height 1080 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route chute --headless
build/linux/course/g3_course --rom "$rom" --play --route chute-run --headless
build/linux/course/g3_course_tests --verify-chute "$rom" --scale 4
build/linux/course/g3_course_tests --verify-chute-run "$rom" --scale 1
build/linux/course/g3_course --rom "$rom" --play --route sewer --headless
build/linux/course/g3_course --rom "$rom" --play --route sewer-run --headless
build/linux/course/g3_course_tests --verify-sewer "$rom" --scale 4
build/linux/course/g3_course_tests --verify-sewer-run "$rom" --scale 1
build/linux/course/g3_course --rom "$rom" --play --route flood --headless
build/linux/course/g3_course --rom "$rom" --play --route flood-run --headless
build/linux/course/g3_course_tests --verify-flood "$rom" --scale 4
build/linux/course/g3_course_tests --verify-flood-run "$rom" --scale 1
build/linux/course/g3_course --rom "$rom" --play --route drain --headless
build/linux/course/g3_course --rom "$rom" --play --route drain-run --headless
build/linux/course/g3_course --rom "$rom" --play --route drain-secret --headless
build/linux/course/g3_course_tests --verify-drain-secret "$rom" --scale 4
build/linux/course/g3_course_tests --verify-drain "$rom" --scale 4
build/linux/course/g3_course_tests --verify-drain-run "$rom" --scale 1
```

| Replay | Start | Gameplay ticks | Coins | Star Coins | Bonus lives |
|---|---|---:|---:|---:|---:|
| `chute` | 2-3 | 1,007 | 0 | 0 | 0 |
| `chute-run` | 1-1 | 28,644 | 87 | 14 | 2 |
| `sewer` | 2-3 | 2,110 | 0 | 0 | 0 |
| `sewer-run` | 1-1 | 29,747 | 87 | 14 | 2 |
| `flood` | 2-3 | 3,424 | 9 | 0 | 0 |
| `flood-run` | 1-1 | 31,061 | 96 | 14 | 2 |
| `drain` | 2-3 | 5,305 | 19 | 0 | 0 |
| `drain-secret` | 2-3 | 4,335 | 22 | 0 | 0 |
| `drain-run` | 1-1 | 32,942 | 6 | 14 | 3 |

The two `chute` routes stop after the first gate with 483 seconds left. The two `sewer` routes finish just past the checkpoint, at (1858, 304) in area 2, view 1, with 460 seconds left. The `flood` routes finish through the second side exit at (1817, 1744) with 432 seconds left. The `drain` and `drain-run` routes cross a third side exit and emerge from a horizontal pipe in area 1, view 1. They end at (936, 240) with 800 flagpole points and a 20,200-point time bonus. The combined route earns an extra life when its coin count reaches 100. All nine replays have zero deaths.

The combined replay verifies the first ten main-path clears. Press Enter on the World 2-3 clear screen to continue into [World 2-4](#world-2-4). The remaining collectibles still need verification. Sliding dust, score popups and some enemy animations are incomplete.

The [sewer simulation](sewer.cpp) reads the cover positions, all eight gate orientations, paired camera stops and side passages from the course. The loader orders enemies by height for the descent. Each tick advances the spawn list only as new enemies reach the camera margin. The movement code uses fixed-point slope and ceiling profiles from the decompilation. Vulkan rotates a shared mesh around each gate hinge and draws signs from the ROM's sprite sheet. Each gate needs one byte of mutable state. The loader bakes bat and plant poses into the actor buffers. The port builds `ComputeAngleFromComponents`, its angle table and `ApproachTargetAngleByDivisorNoMin` from the decompiled source. The plant uses a single ratio lookup per turn. Its 454 sampled angles from activation to the room exit match the DS replay (checksum `641769e1`). The vertex shader handles their facing angles. Collision uses a 90-frame table of jaw offsets derived from the original joint animation so the CPU can test the bite without rebuilding the model or reading GPU memory.

The giant and ordinary plants share their pose buffers. Vulkan applies the size and facing angle per instance. The giant has separate jaw and stalk hitboxes and takes three fireballs. The red switch uses the cartridge's alternate tile graphics. Changing the timer updates just the five affected cells on activation and expiry. The renderer reuses the resident terrain atlas between those events.

#### World 2-3 secret exit

Start at the front entrance in Small form. After the checkpoint, press the orange floor switch. Swim up the right side of the flooded chamber. Jump left onto the ledge and turn right to hit the ceiling switch before the first timer runs out. Let the water carry you into the upper passage, then run right. Jump for the red flag after landing outside the pipe. Press Enter to continue to World 2-A (slot 2-7).

[`drain-secret`](drain_secret.hpp) follows the normal inputs through tick 3,080. The ceiling switch starts the second rise just before the first flag expires. The water finishes that stroke at row 224 and then drains. The replay collects five delayed coins on the return pass through the dotted outlines. The secret flag awards 800 points and a 21,200-point time bonus.

The [paired benchmark](../play/README.md#world-2-3-secret-exit) sends the same 4,335 inputs to both players. The [cartridge regression test](core_tests.cpp) covers DS frames 42,142 through 46,476. The opening recording and the recording from the flooded room agree for all 370 overlapping updates before the paths diverge. The DS enters with 87 coins, earns a life and finishes with nine. The native replay starts with zero and finishes with 22. Subtracting the initial inventory modulo 100 gives the same pickup history.

| Reference check | Course updates, inclusive | Checksum |
|---|---|---|
| Position, velocity, form, coin counts, fixed-point time and gameplay clock | 1–4,335 | `66ec0216` |
| Water height through the closed iris | 2,711–3,728 | `b3abe7ed` |
| Camera origin outside the victory zoom | 1–4,078 and 4,263–4,335 | `74b842fb` |

Both camera axes match for 4,151 updates. During the other 184 updates the DS zooms in and the native camera retains the full field of view. These checks cover simulation and camera coordinates. Vulkan redraw tests separately verify that incremental updates produce the same image as a full native redraw.

#### World 2-3 water and rendering

The floor switch and water surface share an event in the room data. Two contacts start the switch animation. The water rises by 224 pixels, reaching the first plateau on update 2,965. [RefreshSurfaceFlags](../../src/ov010/slot_player.cpp) checks the player before [AdvanceMoveByFlags](../../src/ov054/surface.cpp) moves the water. The native simulation keeps the signed fixed-point step so the next swim update can recover the contact height while Vulkan displays the new surface. A fast plunge slows on contact. The upper passage takes 89 updates to transfer to its flagpole room, one fewer than the standard passage. Submerging the player's centre changes the speed limit and gravity. The swimming pose lowers the centre sensor. The faster test cadence breaks the surface, strikes the ceiling and falls back into the water.

Vulkan draws the crest from a resident strip and eight A5I3 texture frames. The vertex shader uses the two wave phases from the original game. The actor pass blends the water over the character, and the final pass composites the result over the scenery while keeping counters in front. When the last texture row is uniform and the crest is entirely above the display, a constant-color quad replaces the strip. The CPU never rebuilds water geometry or streams per-pixel colors during play.

The cartridge test compares the combined replay with the USA game from a fresh save. World 2-3 starts on DS frame 42,142. The state checksum covers position, velocity, form, regular and Star Coin counts and the fixed-point clock. The camera checksum covers both axes.

| Segment | Last DS frame, inclusive | State | Camera |
|---|---:|---|---|
| First gate | 43,148 | `025a053e` | `e5c43305` |
| Checkpoint | 44,251 | `83724955` | `5b96b35f` |
| Backtrack from the checkpoint | 44,411 | `7c4b8c61` | `629c465f` |
| Flooded passage, strokes every 26 ticks | 45,565 | `26fd2e1d` | `2dac988f` |
| Alternate swim, strokes every 18 ticks | 45,501 | `fae916db` | `115a4a73` |
| Main exit before the victory close-up | 47,189 | `f098c299` | `edb472fb` |
| Main exit through the final castle step | 47,446 | `7b276923` | `d5a3f9a7` (native) |

Player state matches the reference through the final step. Both scroll axes match through frame 47,189. The port retains the full field of view while the DS zooms in during the victory pose for 184 ticks. Camera positions agree again from frame 47,374 through the finish. The last row records the native camera checksum for regression testing. Two additional runs check a fatal collision with the giant plant and waiting for the red bridge to disappear.

Two alternate inputs test the bat collision at tick 1,317 and plant collision at tick 1,664, including the start of the death animation. Tick numbers start at zero. On Mesa llvmpipe, `--verify-sewer` at 1× and 4× reused 152 frames and dispatched 787,859 of 1,620,480 terrain workgroups. Every frame matched a full Vulkan redraw of the native scene. This checks rendering consistency. Visual differences from the original game remain. The `flood` checks at 1× and 4× matched every full redraw, reused 173 frames and dispatched 1,374,341 of 2,629,632 terrain workgroups. The 1× `flood-run` check matched all 31,061 frames and dispatched 9,317,026 of 23,854,848 terrain workgroups. These counts measure how much terrain work the incremental renderer skipped. Hardware timings and energy use need separate measurements. The comparison against the DS covers simulation and camera state. Water ripples, bubbles, switch particles and animation timing still differ visually.

When all eight frames have the same uniform last row, every pixel at least 17 native pixels below the waterline has a fixed tint. This allows 15 pixels of texture and two pixels of wave displacement. The renderer keeps whole 8-pixel rows that were fully covered in both views. The crest, moving sprites and changed scenery still update. With `--actor-clears retained`, Vulkan also preserves the unchanged part of the actor image. Each rotating image uses its own previous waterline.

Both `--verify-drain` runs at 1× and 4× on Mesa llvmpipe matched a full Vulkan redraw on all 5,305 ticks. Each reused 435 unchanged images. The following counts compare the same offscreen route with [b9305e7](https://github.com/Parm-1/nsmbds-remaster/commit/b9305e77c432697dd63d1b06303998e1ff53346d). The terrain saving applies to both the default and retained modes. The actor clear savings require retained mode.

| Work over World 2-3 | Previous | With water reuse |
|---|---:|---:|
| Terrain workgroups | 2,154,974 | 2,019,559 |
| Actor pixels cleared at 1× | 99,074,112 | 81,895,488 |
| Actor pixels cleared at 4× | 1,423,115,264 | 1,156,711,424 |
| Terrain tile ID and band uploads in bytes | 1,308,249 | 1,410,168 |
| Commands recorded at 4× in retained mode | 1,700 | 1,787 |

The extra tile IDs replace some full rectangular dispatches with smaller lists of tiles. These counts measure work submitted to Vulkan. Frame time and energy depend on the driver and hardware.

For a [paired gameplay benchmark](../play/README.md#world-2-3-main-exit), use `--native-route drain` or `--native-route drain-run`.

#### Drawing deep water with a flat color

The [model loader](models.cpp) checks the bottom row of all eight animation frames after applying each pool's opacity. When those pixels have one RGBA value per pool, the moving strip ends 17 native pixels below the waterline. A pair of triangles fills the rest of the original 480-pixel depth with that color. The same vertex and fragment shaders draw both parts. If a loaded bank needs more than one color on its bottom row, the mesh keeps the full textured strip.

World 2-3 and World 3-1 use different opacities. Loading both adds eight vertices and twelve indices to one shared mesh. The pool quad comes before the animated strip in the index buffer and the beach quad comes after it. Each draw selects the strip and its own quad. This keeps one draw per surface and requires no extra per-frame uploads. Lava keeps its original 32-pixel strip because its texture coordinates advance at a different rate.

A diagnostic build counted calls to the [fragment shader's](../shaders/g3.frag) RGBA8 water texture lookup on Mesa llvmpipe. Both players ran headless at 1× with the default attachment clears.

| Replay | Updates | Lookups in [21a5bfb](https://github.com/Parm-1/nsmbds-remaster/commit/21a5bfb96b09ee4876d58443826cfb4f88b81163) | Lookups with the flat quad | Reduction |
|---|---:|---:|---:|---:|
| World 2-3 `drain` | 5,305 | 26,732,294 | 3,461,894 | 87.05% |
| World 3-1 `coast` | 4,828 | 3,508,473 | 2,338,809 | 33.34% |

These counts cover water sampling only. The GPU still rasterizes and blends the tinted pixels. Driver optimizations, texture caches and other work affect frame time and power. The regular player omits the diagnostic counters.

#### Reusing solid terrain during a pan

The [damage tracker](pan_damage.hpp) selects the most frequent uniform, opaque palette entry in the panel definitions. A cached bit mask identifies 8×8 characters filled entirely with that entry. For each output tile, the tracker intersects the masks across both camera positions and the intervening characters. If the entire footprint matches, the foreground hides both backgrounds and Vulkan can skip the tile. A palette change, transparency or animation disqualifies the character. The tile stays marked as foreground so an actor moving away or a changing counter still exposes the correct colour.

Across `chute` at 1× and 4×, this reduced terrain workgroups from 402,415 to 301,170 (25.2%). A full redraw uses 773,376. Both incremental runs reused 125 frames and matched every output pixel of the full redraw. On the 28,644-tick run at 1×, 2,251 frames were reused and 8,240,313 of 21,998,592 workgroups were dispatched.

To reproduce this historical comparison with the same actors and inputs, build `g3_course` from `bc7d6b6` as the baseline and use `12e27f6` for the benchmark and candidate executable.

```sh
python3 renderer/course/benchmark.py --rom "$rom" --route chute --scale 1 \
  --previous "$baseline" --actor-clears retained --runs 9
```

At 1× the sparser dispatches increased tile ID uploads from 13,831 to 249,580 bytes over the route. Two batches of nine alternating pairs on Linux x86-64 with llvmpipe and retained actors reduced median process CPU time from 705 to 597 µs per tick and from 790 to 688 µs per tick. This includes the software GPU workers. Main-thread time went from 15.55 to 15.42 µs and from 20.64 to 21.12 µs, so these runs do not establish a main-thread speedup. The second batch shared the VM with a DS replay. Physical GPU timing and energy use remain unmeasured.

### World 2-4

Start at the entrance or press Enter after the World 2-3 clear. Swim through the passage with repeated jump presses. After the checkpoint, turn back and hit the brick next to the question block from below. Wall jump off the exposed switch, return from the left and land on it. Both sand hills rise together. Use the crests to clear the plants and reach the high ledge.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 2-4 --window-height 1080 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route oasis --headless
build/linux/course/g3_course --rom "$rom" --play --route oasis-run --headless
build/linux/course/g3_course_tests --verify-oasis "$rom" --scale 4
build/linux/course/g3_course_tests --verify-oasis-run "$rom" --scale 1
```

| Replay | Start | Gameplay ticks | Coins | Star Coins | Extra lives |
| --- | --- | ---: | ---: | ---: | ---: |
| `oasis` | 2-4 | 3,382 | 2 | 0 | 0 |
| `oasis-run` | 1-1 | 36,324 | 8 | 14 | 3 |

Both finish at (4696, 480) with five stomps, zero deaths, 400 flag points and a 16,750 time bonus. The [paired benchmark](../play/README.md#world-2-4-main-exit) reuses the same controls from a clean save. The linked run covers 11 main paths out of 86 main-world course slots. The loader reads all 176 areas. Alternate exits, collectibles and other enemy interactions still need work. In particular, the two Hammer Bros. near the exit and their projectiles are absent from this simulation.

The cartridge test checks the linked route against USA frames 48,354–51,735 inclusive. The state hash covers fixed-point position, velocity, form, coin counts and timer. The camera follows the original through frame 51,478. During the victory zoom, the port keeps the full playfield in view.

| End frame | Player state | Camera |
| ---: | --- | --- |
| 51,478 | `d284583c` | `e3de3505` |
| 51,735 | `98232fd4` | `bc072539` (native), `05d8b794` (DS) |

Vulkan draws a flat sand surface and its fill with two quads. Once a switch moves the surface, the same textures feed a resident strip mesh. The vertex shader scales the rise at each point using one height parameter per hill. The simulation uses the same [surface profile](../../src/ov097/suna_surface.cpp) for the player's feet. All four pipe orientations share the same plant meshes. Winged sprites are assembled from the cartridge once at load time.

### World 2-4 underwater room

The [`oasis-stars` replay](oasis_stars.hpp) starts at the regular entrance as Small Mario. It collects all three Star Coins in a single visit. The submerged room connects two parts of the main area. The second Star Coin is back in the main area, left of the return pipe.

1. Run underneath the first low roof and wall jump twice up the narrow shaft. Wait for the plant to retreat, drop down and climb back over the roof from the left.
2. Swim right below the wall. Paddle over the tall pipe, settle on the next opening and hold Down. In the second area, stay below the low ceiling and swim up the right shaft while holding Up.
3. From the return pipe, go left and jump over the step. Collect the second Star Coin at the far end. Run right again, turn on the raised step and chain three jumps to the left. Land on the platform above the tunnel and turn right toward the checkpoint.
4. Raise the sand hills as on the ordinary route. Land between the two rows of bricks, jump for the last Star Coin and finish at the normal flag.

```sh
build/linux/course/g3_course --rom "$rom" --play --route oasis-stars --window-height 1080 --scale 4
build/linux/course/g3_course_tests --verify-oasis-stars "$rom" --scale 4 --compact
python3 renderer/course/benchmark.py --player build/linux/course/g3_course --rom "$rom" --route oasis-stars --scale 1 --compare-redraw --runs 3
```

The [progress test](selector_tests.cpp) checks the following zero-based updates using ordinary controls. The [Vulkan test](tests.cpp) compares incremental rendering with full redraws.

| Event | Update |
| --- | ---: |
| First Star Coin | 546 |
| Enter area 2 | 2,358 |
| Return to area 1 | 3,214 |
| Second Star Coin | 3,586 |
| Checkpoint | 4,635 |
| Third Star Coin | 4,951 |
| Normal clear | 5,787 |

After 5,788 updates the player has four regular coins, four stomps, no deaths, 400 flag points and a 14,550 time bonus. Native progress saves all three Star Coins and selects the World 2 Tower (slot `2-8`). The route has no matching DS capture yet. The original `oasis` and `oasis-run` comparisons above still use their original inputs.

### World 2-4 secret exit

Enter in Mini form. Cross the first two gaps, bounce high over the first pipe plant and run to the high wall. Wait for the plants below to retreat. Turn left just long enough to drop into the gap, then steer right down the steps. Reverse before reaching the water. Keep holding Left and Run across the surface to enter the short pipe. Jump right over the pipe in the next room and jump again for the red flag. The normal flag leads to the Tower. The red flag leads to World 2-6.

The [practice replay](mini_pipe.hpp) starts at the ordinary 2-4 entrance with Mini form and fresh counters. It reaches the flag for 800 points and clears in 1,783 updates with no deaths. It uses the same movement and collision code as live play. The input masks alone assume that initial form.

```sh
build/linux/course/g3_course --rom "$rom" --play --route mini-oasis --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-mini-oasis "$rom" --scale 1 --compact
python3 renderer/course/benchmark.py --rom "$rom" --player build/linux/course/g3_course --route mini-oasis --runs 3
```

For live play, clear [World 1-4](#mini-mario-pipes) in Mini form using `--progress`. Start 2-4 with the same file to keep that form and the collected Star Coins. The [progress test](selector_tests.cpp) checks the save after each clear and loads 2-6. This uses explicit course selection between 1-4 and 2-4.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 1-4 --progress mini.g3progress
build/linux/course/g3_course --rom "$rom" --play --course 2-4 --progress mini.g3progress
```

### World 2 tower

Press Enter after the World 2-4 clear or start at `2-8`, the tower's cartridge slot. Ride the turning platforms, drop from the bars and press Jump as the springboard compresses. Take the pipe to the checkpoint. Hit the switches from below and land on the rotating squares to climb to the second pipe. Enter the door with Up. The replay defeats the boss with a stomp and a ground pound.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 2-8 --window-height 1080 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route wheels --headless
build/linux/course/g3_course --rom "$rom" --play --route wheels-run --headless
build/linux/course/g3_course_tests --verify-wheels "$rom" --scale 4
build/linux/course/g3_course_tests --verify-wheels-run "$rom" --scale 1
build/linux/course/g3_course_core_tests --benchmark-wheels "$rom"
```

| Replay | Start | Gameplay ticks | Coins | Star Coins | Extra lives |
| --- | --- | ---: | ---: | ---: | ---: |
| `wheels` | 2-8 | 4,575 | 23 | 0 | 0 |
| `wheels-run` | 1-1 | 40,899 | 31 | 14 | 3 |

Both end in area 3 with two hits, zero deaths and an 11,200 time bonus. The [paired benchmark](../play/README.md#world-2-tower) plays through the preceding courses on the DS to preserve the original progression. The cartridge test also checks a low springboard bounce, spike damage and a checkpoint restart with the switches reset.

During a clean boot of the USA game, the tower spans DS frames 52,682–57,256 inclusive. The camera moves to the arena on tick 3,464 of the tower and the player follows on tick 3,465, counting from zero. The linked cartridge test checks both sides of that transition.

| Compared state | Samples | Native and DS checksum |
| --- | ---: | --- |
| Player position, velocity, form, coins, Star Coins and timer | 4,575 | `7417456d` |
| Camera coordinates | 4,575 | `db2dae55` |
| Boss position from tick 3,471 | 1,104 | `3e493e45` |

The wheels and square platforms use a fixed-point turn shared by the collision checks and Vulkan draw list. The renderer loads the springboard mesh once and changes its height in the vertex shader. On Linux with Mesa software Vulkan, all 4,575 frames matched a full native redraw at both 1× and 4×. Reusing unchanged images and updating only affected tiles reduced terrain compute workgroups from 3,513,600 to 1,472,393 at each scale, a 58.1% reduction. This counts dispatched workgroups. It does not measure power use or establish pixel parity with the DS.

#### Carrying a springboard

Hold Run (X or Left Shift) and touch the side of a springboard. Release Run while moving to throw it. Release while standing still to set it down. Mini and Mega players cannot pick it up. The [player](../../src/ov010/slot_player.cpp) uses one carry slot for boards and shells. The [springboard](../../src/ov054/jump_step.cpp) gives a landing priority over pickup and sets a four-tick delay on launch. You can keep Run held during a bounce.

The [tower test](board_throw.hpp) starts at the entrance. Release Jump early on the way up to the springboard so you land beside it. Turn left and throw it onto the lower floor. Wait for it to settle, jump onto it and press Jump again during compression. The test ends four updates after the boosted launch. The normal tower clear follows the original path.

```sh
build/linux/course/g3_course_tests --verify-board-throw "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-board-throw "$rom" --scale 4 --compact
```

The verifier compares each of the 2,292 updates with a full native redraw. The player reuses the existing hand animation and the board changes position and scale on the same mesh. Some enemy and block interactions, alternate boss behavior and the full victory presentation remain incomplete.

#### World 2 Tower rail frames

In the first shaft, stay on the last wheel past the bars. Jump left toward the narrow shaft, wall-jump to the upper door and press Up. In the bonus room, jump inside the moving frame. Alternate wall jumps as it climbs. Drop onto the ledge on the right, climb the steps and jump left onto the returning frame. Use it to reach the second Star Coin. Climb inside the upper frame and leave through the door on the right. The lower door returns to the wheel room.

The upper door skips the checkpoint. Drop to the right of the switch, then jump into it from below. Bounce off Dry Bones to reach a rotating platform and hold Up as you jump into the ceiling pipe. The `wheel-bonus` replay clears in 5,466 updates with 20 regular coins, the second Star Coin, three stomps and a 10,650-point time bonus.

```sh
build/linux/course/g3_course --rom "$rom" --play --route wheel-bonus --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-wheel-bonus "$rom" --scale 1 --compact
python3 renderer/course/benchmark.py --rom "$rom" --player build/linux/course/g3_course --route wheel-bonus --runs 3 --scale 1
```

The [rail follower](../../src/ov088/w_negi.cpp) starts on contact. At the gap, the lower frame falls for 32 updates and rejoins the horizontal rail below. The loader calculates the flight using [TileFollower::AdvanceFall](../../src/ov010/tile_follower.cpp) and stores the return index on the same path. The frame reverses without a pause on landing. It waits eight updates at the other end. Both frames share a three-quad mesh and a rotating hub.

Side contact uses the previous frame bounds and the current power-up’s collision table. A player can keep sliding briefly after releasing the direction button. The wall-jump timer also works when no slide is active. On a rotating platform, the player moves with the edge and takes off along its angle at contact.

**DS comparison.** From a clean USA A2DE boot, all 5,466 Tower gameplay updates match melonDS for player position, velocity, countdown, elapsed course ticks and both coin counts. The [paired benchmark](../play/benchmark.py) holds the previous input for two extra DS display frames at the upper door and one before the boss introduction drop. The table counts gameplay updates from zero and excludes those three frames. The comparison subtracts the eight regular coins carried into the Tower on DS.

| Event | Native | DS |
|---|---:|---:|
| Collect Star Coin 2 | 3,136 | 3,136 |
| Arrive in the switch room | 3,639 | 3,639 |
| Stomp Dry Bones | 3,936 | 3,936 |
| Reach the pipe destination | 4,047 | 4,047 |
| Enter the boss room | 4,360 | 4,360 |
| Start falling in the boss room | 4,437 | 4,437 |

Both players finish at (353, 448) with 20 new ordinary coins, one Star Coin and 4,502 elapsed course ticks. A separate fresh boot of the ordinary `wheels` route matches the same fields on all 4,575 updates without extra holds. The extra frames affect only the bonus DS recording and its timing intervals. Pixel accuracy, enemy positions and other inputs need separate checks.

### World 2-5

Press Enter after the World 2 tower clear or start directly at `2-5`. Run across the stacks, slow down to ride the last vertical lift and jump past the Boomerang Bro. Jump while holding Up under the overhead pipe to enter the second area.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 2-5 --window-height 1080 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route blocks --headless
build/linux/course/g3_course --rom "$rom" --play --route blocks-run --headless
build/linux/course/g3_course_tests --verify-blocks "$rom" --scale 4
build/linux/course/g3_course_tests --verify-blocks-run "$rom" --scale 1
build/linux/course/g3_course_core_tests --benchmark-blocks "$rom"
```

| Replay | Start | Gameplay ticks | Coins | Star Coins | Extra lives |
| --- | --- | ---: | ---: | ---: | ---: |
| `blocks` | 2-5 | 2,247 | 17 | 0 | 0 |
| `blocks-run` | 1-1 | 43,146 | 48 | 14 | 3 |

Both routes pass the checkpoint, take one pipe and earn 100 points on the pole plus an 18,200-point time bonus. The collision test also runs a failed jump that reaches the patrol too early. The [paired benchmark](../play/README.md#world-2-5) uses the same gameplay inputs on the standalone port and melonDS.

On the USA cartridge replay from a fresh save, position, velocity, form, regular coin count, Star Coin count and timer matched the DS on all 2,247 ticks (frames 58,754 through 61,000). The player checksum is `7061ab65`. Camera origins agree through tick 1,989, then differ for 184 ticks during the victory zoom. The native camera checksum for the whole course is `8b37c365`.

With Mesa software Vulkan, the incremental image matched a full native redraw on every tick at 1× and 4×. Both scales reused 209 frames and dispatched 578,171 of 1,725,696 terrain workgroups, a 66.5% reduction. These counts measure submitted work. Power and battery life need hardware measurements.

The renderer reads each stack height from the room and builds one shared mesh per height at load time. Each resting Blockhopper takes one instance. The patrol uses eight cached poses, two reusable projectile slots and a fixed-point turn for the blade.

The tested path takes the upper exit. A separate quicksand replay matches the DS through a fatal boomerang hit below the pipe. A successful lower exit remains unverified. Bonus content, enemy variants, head removal and item drops remain incomplete or unverified. Blockhoppers use a stage clock in place of audio cues. The patrol starts in a fixed cycle and the throwing hand uses approximate attachment points. The victory sequence keeps a wide camera while the DS zooms in.

### World 2-6

Press Enter after clearing 2-5, or start with `--play --course 2-6`. Take the pipe in the ceiling. The long platform starts when you step onto it. Jump to the second carrier, then use the descending lifts to avoid the plant's fireballs. At the far end, jump over the yellow bellows and press Down in the air to ground-pound them. Repeat until the cork flies out. Land on the open pipe and cross the final lifts to the flagpole.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 2-6 --window-height 1080 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route drift --headless
build/linux/course/g3_course --rom "$rom" --play --route drift-run --headless
build/linux/course/g3_course_tests --verify-drift "$rom" --scale 4
build/linux/course/g3_course_tests --verify-drift-run "$rom" --scale 1
build/linux/course/g3_course_core_tests --benchmark-drift "$rom"
```

| Replay | Start | Gameplay ticks | Coins | Star Coins | Extra lives |
| --- | --- | ---: | ---: | ---: | ---: |
| `drift` | 2-6 | 8,756 | 13 | 0 | 0 |
| `drift-run` | 1-1 | 51,902 | 61 | 14 | 3 |

Both routes finish as Small with two pipe transfers, 200 points on the pole and a 6,200-point time bonus. The linked test checks the player and clock checksum `0d7465d8` and the camera checksum `ec45c5bf` for 2-6. A separate replay jumps early into the second fireball and checks the location and timing of the hit.

For timing comparisons use the fresh-save movie. At the bellows exit the camera switches to the destination room one frame before the player arrives. The player starts moving again at tick 8,132 of the zero-based `drift` replay. Resuming melonDS from an intermediate save state can change the duration of these transfers.

The camera follows the ROM's 11 points at fixed-point precision. On this forward path the simulation activates lifts in order and retires them after they pass the camera. The player, plants and renderer share the active list. It peaks at six of the 23 lifts. The renderer reuses resident meshes and animation poses for the lifts, shooting plant, pump and cork. The linked Mesa software Vulkan test matched a full native redraw across 51,902 ticks, skipping 4,122 unchanged images. The incremental renderer issued 14,603,720 terrain workgroups against 39,860,736 for a full redraw.

The tested route takes the main exit. Alternate paths, collectibles and all possible lift transfers still need testing. The pipe stretches as pressure rises, the airborne cork rotates in the screen plane and the camera stays wide during the victory zoom. The single gameplay view and simplified HUD still differ from the DS presentation.

### World 2 castle checkpoint

Press Enter after clearing 2-6 or start at `--course 2-9`. Jump past the falling blocks. In the first open gap, release Jump to catch the swinging rope, then press Jump again as the rope swings right. Brake before each low ceiling so you can jump over the small iron balls where the ceiling rises. At the final gap, make a short jump onto the middle step and a longer one over the last ball. Press Up in the doorway. The checkpoint is just inside the second room.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 2-9 --gpu low-power --window-height 1080 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route iron --headless
build/linux/course/g3_course --rom "$rom" --play --route iron-run --headless
build/linux/course/g3_course_tests --verify-iron "$rom" --scale 4
build/linux/course/g3_course_tests --verify-iron-run "$rom" --scale 1
build/linux/course/g3_course_core_tests --benchmark-iron "$rom"
```

| Replay | Start | Gameplay ticks | Coins | Star Coins | Bonus lives |
| --- | --- | ---: | ---: | ---: | ---: |
| `iron` | World 2 castle | 1,601 | 14 | 0 | 0 |
| `iron-run` | World 1-1 | 53,503 | 75 | 14 | 3 |

Both runs reach area 2 with 470 seconds remaining, one door and no deaths. The portable tests compare the linked castle segment against the USA replay using a rolling checksum of player position, power, coins, Star Coin count, velocity and clock, plus a separate camera checksum. On a fresh save the camera enters area 2 on zero-based castle tick 1,497, one tick before the player. The reference checksums are `aa06ac16` for the player and `37d144ad` for the camera. Restoring a DS save state during the sequence can change loading time by a tick. A second input sequence misses the rope and checks the damage tick. The Vulkan comparisons check every pixel against a full redraw of the native scene.

The CPU updates the collision probes and carries the rider using the previous segment lengths and the new angles. The two sizes of iron ball share the cartridge texture and palette. Vulkan rotates their meshes, maps the reflected texture and bends a resident strip into the three curved rope spans. Each visible span needs one instance and no vertex upload during play.

### World 2 castle cannons and sand

After the checkpoint, run right and jump over the first cannon. Drop under the next one and jump across the lower cannon to the stairs. Stomp the shot coming from the right, then run under the overhang. Jump onto the last cannon and drop onto the switch. Turn left and jump back over the cannon to enter the lowered sand.

```sh
build/linux/course/g3_course --rom "$rom" --play --route barrage --headless
build/linux/course/g3_course --rom "$rom" --play --route barrage-run --headless
build/linux/course/g3_course_tests --verify-barrage "$rom" --scale 4
build/linux/course/g3_course_tests --verify-barrage-run "$rom" --scale 1
build/linux/course/g3_course_core_tests --benchmark-barrage "$rom"
```

| Replay | Start | Gameplay ticks | Coins | Star Coins | Bonus lives |
| --- | --- | ---: | ---: | ---: | ---: |
| `barrage` | World 2 castle | 2,279 | 14 | 0 | 0 |
| `barrage-run` | World 1-1 | 54,181 | 75 | 14 | 3 |

Both stop at (954, 409) with one stomp, one door, no deaths and 455 seconds left. The first 1,601 castle ticks use the same input as `iron`. The player checksum for the full linked castle segment is `a95674e0`. The camera checksum is `95bc0520`. The tests also jump ten ticks early to check that a side hit kills the player.

Cannon placements, the firing zone and switch events come from the course. Vulkan draws an idle cannon as one indexed mesh and scales its barrel separately during recoil. The inactive sand uses two quads. During motion, the GPU deforms the stored surface mesh using one height value. The CPU uses the same profile for player and ball contact. The Vulkan tests compare incremental renders against full native redraws. They do not measure visual agreement with DS frames.

The `barrage` replay ends on the moving sand. Later shots use a local random sequence. Projectile rotation, smoke and optional Star Coins still need work.

### World 2 castle boss corridor

The `tomb` replay continues from `barrage`. Wait on the left slope until the ball rolls away, then run down and jump over it. Use a short jump to catch the second chain. Jump off to the right, pass the three balls on the stairs and press the far switch. Jump back to the left and hold Up at the bottom of the trough to enter the large door.

```sh
build/linux/course/g3_course --rom "$rom" --play --route tomb --headless
build/linux/course/g3_course --rom "$rom" --play --route tomb-run --headless
build/linux/course/g3_course_tests --verify-tomb "$rom" --scale 4
build/linux/course/g3_course_tests --verify-tomb-run "$rom" --scale 1
build/linux/course/g3_course_core_tests --benchmark-tomb "$rom"
```

| Replay | Start | Gameplay ticks | Coins | Star Coins | Bonus lives |
| --- | --- | ---: | ---: | ---: | ---: |
| `tomb` | World 2 castle | 3,638 | 17 | 0 | 0 |
| `tomb-run` | World 1-1 | 55,540 | 78 | 14 | 3 |

Both stop at (599, 464) in area 3, with two doors, one stomp, no deaths and 430 seconds left. The next step starts the boss introduction. Keep these routes for comparisons with earlier builds.

Each chain takes its length, swing period and signed acceleration from the cartridge settings. Simulation and Vulkan share the resulting segment positions. The short chain uses the same three curved spans as the long chain. The large door uses the resident two-leaf model and animation. The far switch keeps its lowered collision surface while the first one retracts.

The linked castle segment checks 3,638 updates against a clean USA ROM replay. Its state hash is `c73102bd` and its camera hash is `fd9a8242`. The state sample includes position, form, coins, Star Coin mask, velocity and remaining time. A shorter return jump also checks the lethal ball contact. See the [paired benchmark](../play/README.md#world-2-castle-boss-corridor) for the DS frame alignment. These checks cover one path and the standalone runtime still renders a single 4:3 view.

### World 2 castle boss and key

Start with `--play --course 2-9` and follow the [castle corridor route](#world-2-castle-boss-corridor). Run right as control returns. Jump onto Mummipokey’s head, turn back at the wall and ground pound the sand above the shorter rise. After the last hit, walk into the key. The clock pays out 21,200 points on the replay and the player walks through the right-hand exit.

```sh
build/linux/course/g3_course --rom "$rom" --play --route mummy
build/linux/course/g3_course --rom "$rom" --play --route mummy-run --headless
build/linux/course/g3_course_core_tests --benchmark-mummy "$rom"
build/linux/course/g3_course_tests --verify-mummy "$rom" --scale 1
build/linux/course/g3_course_tests --verify-mummy "$rom" --scale 4
build/linux/course/g3_course_tests --verify-mummy-run "$rom" --scale 1
```

| Replay | Start | Updates | Course clears | Regular coins | Star Coins | Extra lives |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| `mummy` | World 2 castle | 5,268 | 1 | 17 | 0 | 0 |
| `mummy-run` | World 1-1 | 57,170 | 15 | 78 | 14 | 3 |

Both finish at (1012, 464) in area 3 with two doors, two stomps and no deaths. The [CPU test](core_tests.cpp) also checks an early jump that collides with the boss’s body and a restart that clears the fight state. See [paired timing with melonDS](../play/README.md#world-2-castle-boss-and-key) for the original DS inputs.

The [native fight](sand_worm.cpp) follows the [DS actor](../../src/ov016/sand_worm.cpp) and [key movement](../../src/ov040/koopa_key.cpp). It reads the arena trigger and key marker from the level. The [model loader](models.cpp) computes contact points from the cartridge’s joint animation once, using fixed-point matrix products for both facing directions. The simulation works without a graphics device. At load time the port calculates the reflections on the spikes from each joint’s orientation. Vulkan reuses the resident model and shortens its indexed draw as each segment disappears, following the visibility animation.

The linked replay matches the clean USA reference for player position, velocity, form, coins, Star Coin count and timer through the exit (hash `2f2aa655` for the castle). The camera matches through the last tick before key pickup (hash `b5fa8eb6`). During the victory sequence the port retains the full view while the DS zooms. The fight uses a local random sequence initialized from the reference run. Other attack patterns, effects and alternate exits still need verification.

#### Door transition cost

The [change tracker](frame_changes.hpp) records the visible and fully opaque intervals of each of the 128 iris texture rows. It projects those intervals onto pixel centers using integer arithmetic. When a center falls on a texel boundary, the bounds allow either result from the shader’s floating-point calculation. A tile that stays black or fully open can keep its pixels unless an actor or the scenery changes.

The tracker scans inward from the edges of each row to find the visible span and outward from the center to find the fully opaque span. Adjacent rows with identical spans share a rectangle. A one-row feature keeps its exact position.

Opening and closing a door touch the same tiles between adjacent phases. The tracker caches up to 28 masks as needed. When calculating a new mask, it reuses the last projection if its radius matches the start of the step. A complete first close from phase 1 through phase 29 therefore needs 29 projections instead of 56. The reverse trip reuses the masks. Entering another room with identical iris pixels keeps the cache. Changing the texture or reloading a room in place discards the spans, projection and masks.

On Linux x86-64 the tracker grew by 328 bytes, including the saved projection and band boundaries. Comparing all 24 tile rows on every update of the 49-course replay against [0a03691](https://github.com/Parm-1/nsmbds-remaster/commit/0a036911508b62773551506af3c7146fce21d0ff) produced identical masks across 227,692 updates.

For pipe wipes the [shader](../shaders/terrain.comp) moves the edge eight pixels per phase. The CPU compares neighboring phases of the 16×32 texture once and stores six 32-bit tile rows for each direction. Top and bottom have different sample offsets. Moving the edge shifts the row masks. A jump between phases uses the whole swept band. Neither effect adds a texture upload or a rendering pass.

On the 227,692-update `rescue-run`, the following counts cover adjacent transition phases at fixed camera positions in the same room. They compare scenery masks against [f3a6495](https://github.com/Parm-1/nsmbds-remaster/commit/f3a64951c0aa59c2bc7e948ba66de4c840a24417). Actor coverage and explicit cell edits contribute separately to the final dispatch.

| Transition | Updates | Previous tiles | Current tiles | Reduction |
| --- | ---: | ---: | ---: | ---: |
| Pipe wipe | 2,133 | 356,448 | 185,250 | 48.0% |
| Door iris | 2,250 | 345,990 | 224,780 | 35.0% |

Both versions skipped 20,221 unchanged images. The counts describe work during transitions. They do not predict whole-game frame time or energy use. The [core tests](core_tests.cpp) check every pixel of synthetic wipes, including reverse motion, skipped phases and mask changes between rooms. Compare incremental and full Vulkan images with the following commands.

```sh
build/linux/course/g3_course_tests --verify-sewer "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-doorway "$rom" --scale 4 --compact
```

A Linux x86-64 Callgrind comparison of `stairwell-run` counted 313,143,722 instructions before caching and 303,601,956 after, a 3.0% reduction. The measured loop included simulation, camera updates, model selection and scenery tracking over 79,521 updates. It excluded loading and Vulkan submission. The tracker grew by 2,696 bytes on this build. Treat this as a CPU instruction count. Frame time and energy use depend on the device.

### World 3 Castle skewers

Press Enter after the normal Ghost House exit, or start directly with `--play --course 3-9`. The secret exit stays separate. The verified route enters the [boss door](#world-3-castle-boss-door) and defeats [Cheepskipper](#world-3-castle-cheepskipper).

Wait for the first ceiling skewer to retract, run across the first two pits, and brake on the narrow ledge between the third and fourth skewers. After the next stroke, jump the step, cross the Dry Bones platform and jump from the edge over the water. Turning back under the ceiling skewer after the checkpoint provides a quick respawn test.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 3-9 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route skewers --frames 960 --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-skewers "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-skewers "$rom" --scale 4 --compact
```

| Native replay | Updates | Start | At the checkpoint |
| --- | ---: | --- | --- |
| `skewers` | 960 | Castle entrance | Small, 6 coins |
| `skewers-run` | 82,007 | World 1-1 | Super, 33 coins, 18 Star Coins |

Both finish at (1412, 448) with 479 seconds left. The linked replay includes the preceding 81,047 updates of `haunt-run`. Use `--verify-skewers-run` for a full redraw comparison across the entire chain. These castle replays test the native implementation. Their inputs and collision timing still need comparison with the DS game.

### World 3 Castle Whomps

Keep running after the checkpoint. Use a short jump followed by two longer jumps to reach the high ledge. Slowing down gives the Whomps time to fall on you. You can stand on a fallen Whomp or ground pound its back to release four coins.

```sh
build/linux/course/g3_course --rom "$rom" --play --route whomps --frames 1129 --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-whomps "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-whomps "$rom" --scale 4 --compact
```

| Native replay | Updates | Start | On the ledge at (1919, 384) |
| --- | ---: | --- | --- |
| `whomps` | 1,129 | Castle entrance | Small, 6 coins |
| `whomps-run` | 82,176 | World 1-1 | Super, 33 coins, 18 Star Coins |

Both routes extend the checkpoint inputs by 169 updates. They reach the ledge with 475 seconds remaining. Use `--verify-whomps-run` to check redraws through the linked route. These are native regression tests. Comparison with original DS timing and rendering is still pending.

The [stationary Battan](../../src/ov034/battan.cpp) waits until the player is within 72 pixels horizontally, jumps, holds at the apex and tips forward. Contact begins at three quarters of the tilt. The [simulation](movement.cpp) uses fixed-point motion, handles landing, damage and recovery, and reuses the native coin probes for the [scattered coins](../../src/ov010/coin.cpp). The scatter uses a deterministic local random stream. [Model loading](models.cpp) prepares each distinct clip frame and orientation once for all three enemies. The renderer selects a resident mesh and updates its position each frame. The [tests](core_tests.cpp) exercise the full motion cycle, collision timing, both player forms, coin pickups and reset.

### World 3 Castle boss door

Run off the high ledge, jump from the narrow platforms above the water and catch the rope in midair. Hold Right through the swing and jump again to release above the charging Whomp. Brake on the stone floor before the next ceiling skewer. When it retracts, run through and use short jumps across the gaps. Jump up the last tall step, then run down to the door. Press Up to enter the boss room. The short `castle-gate` replay stops just before that input.

```sh
build/linux/course/g3_course --rom "$rom" --play --route castle-gate --frames 2085 --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-castle-gate "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-castle-gate "$rom" --scale 4 --compact
```

| Native replay | Updates | Start | At (3608, 480) |
| --- | ---: | --- | --- |
| `castle-gate` | 2,085 | Castle entrance | Small, 13 coins |
| `castle-gate-run` | 83,132 | World 1-1 | Super, 41 coins, 18 Star Coins |

Both replays stop with 454 seconds remaining and zero deaths. The player holds the rope for 32 updates. The taller form collects one more coin during the crossing. Use `--verify-castle-gate-run` for the linked redraw comparison. Timing and visuals still need comparison against the DS game.

The loader follows [PendulumChain](../../src/ov107/pendulum_chain.cpp) and ignores the initial amplitude and phase for a rider-driven rope. It uses the same three segments for grip, motion and Vulkan rendering. The [large Battan](../../src/ov034/battan.cpp) checks the ground ahead, turns at gaps, speeds up inside 128 pixels and attacks inside 64. [Models](models.cpp) shares the stationary attack poses, caches the walk cycle once and uses the existing vertex shader for turns. The [tests](core_tests.cpp) cover a reversal, chase, recovery, grip and release, skewer timing and progress carried into the castle.

### World 8 final castle opening

Start with `--play --course 8-12`. Cross the lava and press Up at the first door. Hit the middle brick from below, land on the switch and wait for the room to turn. Take the right door. The short `mirror` replay stops here at (1344, 240) after 1,450 updates.

The `burner` replay continues through both burner halls. It starts the lift in the first hall, turns the second mirror room, then carries enough speed to slide under the low flame in the second hall. Hold Down while running to duck under it. The replay turns the third mirror room and collects the first Star Coin. It ends at (40, 1744) in view 5 after 5,030 updates, five doors, six ordinary coins and no deaths.

The [burners](cloud.cpp) use the course's direction and type. Short flames stay on. Long flames retract after 90 updates and stay hidden for 120. The [renderer](models.cpp) reads the model and its texture animation once and shares the 60 sets of texture coordinates across both halls. The simulation tracks the scale and active animation frame for each visible or nearby burner.

The first mirror chamber has two camera stops. The three switches correspond to flags 36–38. Each freezes gameplay while the Vulkan terrain shader turns the foreground over 128 updates. Actors stay upright. The ROM stores the two layouts side by side, and the second chamber starts on the right-hand layout. Only changed cells are uploaded when the turn finishes. Returning through a door keeps the switch state until restart.

```sh
build/linux/course/g3_course --rom "$rom" --play --route burner --frames 5030 --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-burner "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-burner "$rom" --scale 4 --compact
```

The longer `maze` replay picks up where `burner` stops. Climb up the left side, cross over the central wall, then take the passage to the upper right. Return through the door and ride the lift to the higher door in the first burner hall. Run under the stairs for the second Star Coin and climb back to the exit.

In the next area, take the low path, then the high path, then the middle path. The [maze logic](cloud.cpp) reads the wrong lanes and corridor bounds from the ROM. Taking a wrong lane changes the tiles ahead. At the end of that corridor, the player and camera move back together, keeping the player's speed and position within the tile. At the last Star Coin, ground-pound both bricks on the right and slide left under the wall. Jump back out through the platform.

```sh
build/linux/course/g3_course --rom "$rom" --play --route maze --frames 8150 --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-maze "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-maze "$rom" --scale 4 --compact
```

The replay ends at (2624, 416) with the checkpoint, all three Star Coins, eight door transfers and no deaths. A retry from the checkpoint retains the first two Star Coins.

### World 3-A water striders

Use internal slot `3-4` to play World 3-A. Ride the rotating platforms or swim underneath. Hit the red switch from below to fill the dotted blocks. Hold Right against the side pipe at the end of the river. In the next room jump while holding Up under the overhead pipe to visit the optional fish room.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 3-4
build/linux/course/g3_course --rom "$rom" --play --route striders --frames 3656
build/linux/course/g3_course_tests --verify-striders "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-striders "$rom" --scale 4 --compact
```

The replay jumps the switch wall, takes the second Star Coin, visits the upper room and reaches the flag after four transfers, 15 coins, nine stomps and zero deaths. A separate contact test exercises the switch. The [Mini route](#world-3-a-mini-pipe) also visits the submerged room and earns all three Star Coins.

The [three-arm lifts](../../src/ov086/wheel_lift.cpp) share their angle and platform offsets between collision and drawing. The [water striders](../../src/ov035/bomb_menbo.cpp) skate, turn and release [bombs](../../src/ov035/bakudan.cpp) that keep falling when the parent is defeated. The native simulation approximates the moving hitboxes and keeps one bomb per strider. Flying item blocks and some animation and splash effects are still missing. The tests check replay state and Vulkan redraw consistency. Pixel accuracy against DS footage is unverified.

### World 3-A Mini pipe

The [`mini-striders` replay](mini_striders.hpp) starts at the usual World 3-A entrance (slot `3-4`) as Small Mario with a Mini Mushroom in reserve. It supplies the reserve automatically. For manual practice use `--mini-reserve` and press R to release it.

```sh
build/linux/course/g3_course --rom "$rom" --play --route mini-striders --window-height 1080 --scale 4
build/linux/course/g3_course --rom "$rom" --play --course 3-4 --mini-reserve
build/linux/course/g3_course_tests --verify-mini-striders "$rom" --scale 4 --compact
python3 renderer/course/benchmark.py --rom "$rom" --player build/linux/course/g3_course --route mini-striders --scale 1 --compare-redraw --runs 3
```

After the checkpoint, wait on the ledge while the striders drop bombs through the blocks below. Dive back to the left for the first Star Coin. Swim out, cross the floating barrel and turn before jumping for the second. Take the side pipe. Release the reserve on the landing and wait for the Mini Mushroom. Move left before the next bomb lands over the submerged pipe. Swim back over the opening and hold Down.

In the Mini room, paddle through the upper channel and hold Up at the right ceiling pipe. After returning, swim up and left into the upper room, jump out of the water for the last Star Coin and follow the pipes to the normal flag.

| Event | Zero-based update |
| --- | ---: |
| First and second Star Coins | 1,507 and 1,744 |
| Release the Mini Mushroom | 2,110 |
| Bomb clears the two blocks over the Mini pipe | 2,690 |
| Enter and leave area 3 | 2,916 and 3,395 |
| Third Star Coin | 3,993 |
| Clear with six pipe transfers, 20 regular coins, nine stomps and no deaths | 5,503 |

The [save test](selector_tests.cpp) checks all three pickups and the handoff to 3-2. The [bomb update](river.cpp) follows the endpoints in [gBakudanBoundsRecord](../../src/ov035/bakudan.cpp), the strike conditions in [ProbeTopTile](../../src/itcm/tile_contact_itcm.cpp) and the tile replacement in [WriteTileAndBreakBlock](../../src/ov000/reactive_object.cpp). A strike that breaks a block keeps the bomb falling even if the other endpoint touches a solid tile. Edits use the existing terrain change list for redraw and restart. The replay tests native behavior. It has no matching DS capture yet.

### World 3-B pipe maze

World 3-B uses internal slot `3-5`. The `pipe-maze` replay crosses the checkpoint and reaches the normal flag in 1,871 updates with three coins and no deaths. The [`pipe-stars` replay](pipe_stars.hpp) takes 3,475 updates. Small Mario starts without a reserve and carries all three Star Coins to the flag without dying. Both replays use the same controls for the first 792 updates. They leave the linked route unchanged.

1. Before the checkpoint, take the red pipe down. Cross the lower room to the left and jump while holding Up under the ceiling pipe. Jump in the enclosed shaft for the first Star Coin on update 1,467.
2. Go back down and take the right ceiling pipe to the surface. Jump between the tall pipes before the checkpoint. Kick off the right wall, then the left. Clear the rim and drop onto the second Star Coin on update 2,461. Keep moving right to fall past the hidden block.
3. Brake before the hanging pipe. Run beneath the last elbow, hop for the third Star Coin on update 2,934 and jump the gap to reach the normal flag.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 3-5
build/linux/course/g3_course --rom "$rom" --play --route pipe-maze --frames 1871
build/linux/course/g3_course_tests --verify-pipe-maze "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-pipe-maze "$rom" --scale 4 --compact
build/linux/course/g3_course --rom "$rom" --play --route pipe-stars --window-height 720
build/linux/course/g3_course_tests --verify-pipe-stars "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-pipe-stars "$rom" --scale 4 --compact
python3 renderer/course/benchmark.py --rom "$rom" --route pipe-stars --skip-unchanged --runs 3
build/linux/course/g3_course_core_tests --coverage "$rom"
```

The upper room has 29 pipe plants and the lower room has five. [Plant updates](cloud.cpp) and [drawing](models.cpp) share a list of nearby pipe mouths in placement order. The list changes when the camera crosses a 128-pixel boundary. Each plant still has its own activation and retirement checks. Pipe-only levels skip loading Lakitu, his cloud and Spiny models.

At course entry the simulation reserves storage for the largest group of switch blocks and roulette blocks in any one loaded view. The lower room needs one slot. The four transfers reuse that storage. The tests check pickup and checkpoint timing, room transitions, actor coverage and the final result. Projectile timing, camera movement and pixels still need comparison with the DS version.

### World 3-C jumping fish

Use internal course slot `3-6` for World 3-C. Jump into the overhead pipe near the end while holding Up to reach the high entrance to the flag area. For the underwater entrance, continue right and press Down on the pipe at ground level.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 3-6
build/linux/course/g3_course --rom "$rom" --play --route jumping-fish --frames 3103
build/linux/course/g3_course_tests --verify-jumping-fish "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-jumping-fish "$rom" --scale 4 --compact
build/linux/course/g3_course_core_tests --coverage "$rom"
```

The 3,103-update replay swims under the island for the second Star Coin, takes the overhead pipe and collects the last Star Coin below the landing. It reaches the flag with 16 regular coins, six stomps and zero deaths. A separate 2,666-update controller test clears the course via the lower pipe. The two paths count as one slot. Neither changes the linked `rescue-run` sequence.

[Movement and contacts](skipper.cpp) use the [free-swimming jump rules](../../src/ov050/surface_jumper.cpp) for seven placements. The two [creator zones](../../src/ov058/togepuku_creator.cpp) each have a reusable slot for a [spiny fish](../../src/ov058/togepuku.cpp). The spiny fish moves with the camera until it jumps. Stomping an airborne ordinary fish is safe. Touching a spiny fish from above hurts. [Model loading](models.cpp) shares the ordinary fish animation with other water courses and prepares the spiny fish animation only when a level uses it.

The blue switch and flying item blocks are still missing here. Spawn timing, contact reactions, swimming effects and visual parity need comparison with the DS version.

### Warp Cannons

Start a course by its internal slot. Jump onto the center of the cannon rim and press Down. After the launch and fade, press Enter to play the first course in the destination world. Home restarts the current course. The native player goes directly to the destination entrance. World map travel and unlocks are still pending.

| Origin | Interactive | Replay | Destination |
|---|---|---|---|
| World 1 | `--course 1-9` | `--route warp-1` | 5-1 |
| World 2 | `--course 2-10` | `--route warp-2` | 5-1 |
| World 3 | `--course 3-10` | `--route warp-3` | 6-1 |
| World 4 | `--course 4-11` | `--route warp-4` | 7-1 |
| World 5 | `--course 5-11` | `--route warp-5` | 8-1 |
| World 6 spare room | `--course 6-12` | `--route warp-6` | 8-1 |

```sh
build/linux/course/g3_course --rom "$rom" --play --course 1-9
build/linux/course/g3_course --rom "$rom" --play --route warp-1 --frames 726
build/linux/course/g3_course --rom "$rom" --play --course 6-12
build/linux/course/g3_course --rom "$rom" --play --route warp-6 --frames 786
build/linux/course/g3_course_tests --verify-warp-6 "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-warp "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-warp "$rom" --scale 4 --compact
build/linux/course/g3_course_core_tests --coverage "$rom"
```

The five mapped rooms share a 726-tick replay. In 6-12, drop onto the lower floor, run right, jump up the steps, then jump again and steer left to land near the center of the rim. The 786-tick replay enters on tick 227, launches on tick 538 and clears after the fade. The [coverage test](core_tests.cpp) checks all six launches and verifies that the next course retains the player’s form, coins and extra lives. The [World 7-1 replays](#world-7-1-cloud-rails) test that destination separately.

[World 6 node 16](../../src/ov008/world_map_scene.cpp) references the room data but has neither the course flag nor the cannon type. The [build script](port.py) checks all eight map tables to keep this room separate from the 85 mapped courses. The destination comes from the [cannon actor](../../src/ov089/w_cannon.cpp). The normal 49-course route stays unchanged.

Use the native benchmark to measure the spare room on your GPU.

```sh
python3 -B renderer/course/benchmark.py --rom "$rom" --player build/linux/course/g3_course \
  --route warp-6 --scale 1 --compare-redraw --runs 4
```

[WorldCannon](world_cannon.cpp) follows the [original actor](../../src/ov089/w_cannon.cpp) for centering, lowering, extension, spin, aim and launch. The simulation computes the barrel pivot in fixed point. It can run headlessly without a render callback or GPU readback. When a cannon room loads, [Models](models.cpp) prepares the barrel poses, recoil and one destination sign from the cartridge. Hold frames reuse the same pose. The Vulkan checks compare incremental and full redraws. Exact DS camera motion, contact timing, launch particles and audio still need work.

## World 8 final bridge and rescue

For the staircase shortcut, keep going right after collecting the first Star Coin and returning to the hall. Take the right door, climb three steps in area 1, view 7 and press Up to leave. This path skips the second Star Coin. The `castle-stairs` replay picks up the third in the maze and completes the rescue in 306 fewer input updates than `rescue`. That difference comes from the route.

```sh
build/linux/course/g3_course --rom "$rom" --play --route castle-stairs --window-height 720
build/linux/course/g3_course_tests --verify-castle-stairs "$rom" --scale 4 --compact
```

Press Up at the red door at the end of the maze. Run down the hall, jump onto the higher floor and approach the pot. When control returns, move left to make space. Run right, jump over Bowser Jr., then take a longer jump over Bowser and land on top of the switch. A side contact stops the player. After the bridge falls, the ledge above the switch breaks and Peach descends.

```sh
build/linux/course/g3_course --rom "$rom" --play --route rescue --frames 10827 --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-rescue "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-rescue "$rom" --scale 4 --compact
build/linux/course/g3_course_core_tests --benchmark-rescue "$rom"
```

| Replay | Start | Ticks | Clears | Coins | Star Coins | Final form |
|---|---|---:|---:|---:|---:|---|
| `rescue` | Final castle | 10,827 | 1 | 6 | 3 | Super |
| `castle-stairs` | Final castle | 10,521 | 1 | 6 | 2 | Super |
| `rescue-run` | World 1-1 | 227,692 | 49 | 39 | 52 | Fire |

The linked route carries Super form into the castle. It takes the same inputs as the standalone replay and picks up a Fire Flower in the rotating room. Both end at (864, 416) with nine doors, no deaths and a 32,700-point time bonus. Use `--verify-rescue-run` for the full linked graphics comparison. The shorter verification covers every frame from the castle entrance.

The [bridge update](bridge.cpp) reads the room's switch, pot, captive and arena bounds. The [scene timing](final_castle.hpp) follows [PotKoopaJr](../../src/ov043/pot_koopa_jr.cpp), [KoopaNew](../../src/ov013/koopa_new.cpp), [TileClearSwitch](../../src/ov013/tile_clear_switch.cpp) and [PeachAndSign](../../src/ov040/peach_and_sign.cpp). Seven throws use fixed-point coefficients. The simulation advances separately from drawing, including the 20 bridge tiles and four ledge tiles. The [model cache](models.cpp) shares the two bridge bosses' geometry and four bone models across courses.

These checks cover a no-damage route and agreement between incremental rendering and a full redraw. The attack sequence is deterministic and uses a subset of the DS attacks. The camera, animation sampling, effects, sound, and final transitions still need parity work. The replay ends at the course clear before credits or postgame. The 49-course path follows the ordinary exits, skipping Worlds 4 and 7 and other optional courses.

### World 8 second tower

Use `--play --course 8-10` for the tower after 8-8. Jump onto the green Snake Block to start it, then walk along it. The middle tiles stay in place while the ends move. Jump into the narrow gap above the spikes for the first Star Coin. Touch the checkpoint flag and follow the block through the firebars. Jump onto the platform below the iron ball for the second coin. On the last leftward stretch, jump across to the bricks on the left for the third coin and return to the moving block. Press Up at the door.

| Replay | Ticks | Coins at clear | Total Star Coins | Time bonus |
| --- | ---: | ---: | ---: | ---: |
| `snake` | 9,086 | 27 | 3 | 15,850 |
| `snake-run` | 216,865 | 33 | 49 | 15,850 |

Both starts beat the masked boss with three stomps. The [replay tests](core_tests.cpp) check both forms, the three iron ball releases, spike damage, the final shake and fall, and the checkpoint restart. A retry keeps the first Star Coin and starts the Snake Block at the second marker. The replay bypasses the red ring.

[PathTileChain](../../src/ov109/path_tile_chain.cpp) expands path segments into tile steps. The [native loader](course.cpp) builds one 492-position path for both starts. During the climb, each tile crossing changes two terrain cells. Vulkan draws the moving ends from the room's sprite palette and reuses the terrain between crossings. [IronBallStarter](../../src/ov121/iron_ball_starter.cpp) releases each ball when a solid tile reaches its trigger.

The tower uses the ordinary route without roaming map encounters. Exact DS collision timing, the last falling blocks and alternate boss strategies remain unverified. The final castle follows the tower in the decomp and is still outside the verified replay.

### World 8-8 eruptions

Start with `--play --course 8-8`. Jump onto the high platform for the first Star Coin. Watch for falling rocks that break blocks and light the Kab-ombs. Past the checkpoint, go over the brick enclosure and drop down to collect the third Star Coin. The second coin is in a separate room behind a Mini Mario pipe.

For **all three Star Coins**, start with `--play --course 8-8 --mini-reserve`. At the checkpoint, move back to the left and press **R** to release the reserve. Wait for a rock to break the cover over the small pipe. Hold Down to enter. Cross the upper passage to the left and drop through the narrow shaft. Follow the vertical line of coins down and turn right along the bottom. Jump up the small steps toward the center of the maze to reach the middle coin. Return to the upper left and jump while holding Up into the ceiling pipe.

The pipe brings you back before the checkpoint. Let the nearby Kab-omb move away, jump out of the shaft and head right. Mini Mario can bounce off the same Kab-omb more than once. A ground pound defeats it. Shelter under the brick enclosure until a rock opens its floor, then jump through the opening to collect the last Star Coin.

```sh
build/linux/course/g3_course --rom "$rom" --play --route mini-eruption --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-mini-eruption "$rom" --compact --scale 4
python3 renderer/course/benchmark.py --rom "$rom" --route mini-eruption --compare-redraw --runs 3
```

| Replay | Ticks | Coins | Total Star Coins | Time bonus |
| --- | ---: | ---: | ---: | ---: |
| `eruption` | 3,360 | 23 | 2 | 16,750 |
| `mini-eruption` | 5,405 | 21 | 3 | 14,900 |
| `eruption-run` | 207,779 | 3 | 46 | 16,750 |

The linked replay arrives as Super Mario with 79 coins and earns an extra life in 8-8. The regular standalone replay picks up a mushroom. The transformation changes when the rocks land relative to Mario. Both runs reach the flag with six stomps and no deaths. [Core tests](core_tests.cpp) cover both starting states, rock impacts, fuse and blast timing, and checkpoint recovery.

The native simulation reads [BG3 timing](../../src/ov000/tile_map_view_ov000.cpp), [rock patterns](../../src/ov054/w_yougan.cpp) and [Kab-omb velocities](../../src/ov026/hanabi.cpp) from the decomp at build time. The spray follows the scrolling background. Falling rocks use world coordinates for collision. The two phases reuse ten slots. [Models](models.cpp) caches joint poses from the supplied ROM and submits visible actors through the existing Vulkan path.

The [Mini replay tests](selector_tests.cpp) check both the upper shortcut and the lower maze. The full replay starts in Small form and releases the practice reserve at update 1,420. The exported movement masks omit that separate reserve action. The two scored stomps happen before the maze. The four later bounces follow [ResolveStompContact](../../src/ov000/reactive_object.cpp) and leave the Kab-ombs alive. The save test verifies three earned Star Coins and Mini form on the way to 8-10.

The eruption uses a local random sequence. Exact DS timing and random choices remain unverified. The fire effect, turns and rock rotation are approximations. Sparks, camera shake and background flashes are incomplete.

### World 8-7 brothers and lifts

Start with `--play --course 8-7`. Grab the mushroom above the first raised platform. Approach the first Star Coin from the right, below the Sledge Bro. Press Up to climb from a hanging ledge. Cross the checkpoint and ride the lifts to reach the second Star Coin. Keep Super Mario through the next jump. Press Down in the air to break the bricks above the third coin, then jump back out. Trigger the red ring and press Down on the pipe cannon. Jump for the last red coin after landing.

| Replay | Ticks | Coins | Total Star Coins | Time bonus |
| --- | ---: | ---: | ---: | ---: |
| `brigade` | 3,618 | 9 | 3 | 16,450 |
| `brigade-run` | 204,419 | 79 | 44 | 16,450 |

Both routes collect all eight red coins. In the standalone `brigade` replay, shells knock out Koopas on updates 380 and 730. The linked run enters with Super Mario and carries 41 Star Coins from the previous courses. [Core tests](core_tests.cpp) check enemy and projectile positions, the cannon launch, the clear and a checkpoint retry. The retry keeps the first Star Coin and resets the Sledge Bro stun.

The loader reuses the ledge, lift and block systems. [Sledge Bro](../../src/ov056/sledge_bros.cpp) timers and projectile velocities come from the decomp. The [pipe cannon](../../src/ov010/carrying_segment_chain.cpp) uses both parameter tables, including the [diagonal launch](../../src/ov010/slot_shakes.cpp). The two default variants apply the player's falling speed limit. The four earlier variants still use uncapped descent.

Fire and Sledge Bro attack cycles use fixed timings. The map's random encounters, exact throw poses and DS timing remain unverified.

### World 8-6 volcano

Start with `--play --course 8-6`. Walk left through the edge of the starting alcove to appear on the right. Press Down on a pipe cannon to enter it. The first shot lands above the first Star Coin. Keep the mushroom near the checkpoint to ground-pound through the three rows of bricks over the second coin. Spin up the shaft, enter the third coin pocket from below and use the vertical cannon to reach the flag room.

| Replay | Ticks | Coins | Total Star Coins | Time bonus |
| --- | ---: | ---: | ---: | ---: |
| `volcano` | 3,798 | 5 | 3 | 16,350 |
| `volcano-run` | 200,801 | 70 | 41 | 16,350 |

The [course wrap flag](../../src/ov052/course_scene_upper_file_setup.cpp) enables a 256-pixel horizontal mask in the shaft. The renderer repeats actors that cross an edge. The terrain, HUD and lava each draw once. [Rising lava](../../src/ov054/surface.cpp) moves one eighth of a pixel per tick and follows the camera when the player climbs faster. [The pipe below the checkpoint](../../src/ov022/goomba_or_bombhei_creator.cpp) emits walkers until the lava reaches it.

[Core tests](core_tests.cpp) cover the climb, the overhead transfer and death before and after the checkpoint. The replay exercises the left-facing cannon offset in wrapping rooms. Other cannon rooms retain their previous alignment. The route excludes optional map encounters and does not establish frame-by-frame timing against a DS.

### World 8-5 balancing platforms

Start with `--play --course 8-5` or use `--play --route balance` to replay the three Star Coins. Drop through the gap on the right of the high platform, stomp the red Koopa and kick its shell left to collect the second coin over lava. Hold Right at the horizontal pipe to reach the flag.

To throw the shell instead, keep Run held at the red Koopa. Release Run while jumping left from the tilting platform. The `balance-toss` replay picks up the shell on update 1,060, releases Run on 1,077, throws on 1,082 and collects the coin on 1,104. Only two Run inputs change between these two replays. Watch the player face left through update 1,106 while moving back to the right.

```sh
./g3_course --rom "$rom" --play --route balance-toss --frames 2370 --window-height 720 --scale 4
./g3_course_tests --verify-balance-toss "$rom" --scale 4 --compact
```

| Route | Ticks | Coins | Star Coins | Time bonus |
|---|---:|---:|---:|---:|
| `balance` | 2,370 | 18 | 3 | 13,100 |
| `balance-toss` | 2,370 | 18 | 3 | 13,100 |
| `balance-run` | 197,003 | 65 | 38 | 13,100 |

The five wide platforms share the [WRift springs](../../src/ov048/w_rift.cpp) with the tower arenas and use the wider angle limit from the course. The 17 [BalanceA platforms](../../src/ov048/balance_a.cpp) keep turning after the player leaves. When a platform reaches its limit, the angle locks and gravity takes over. [Movement](movement.cpp) advances a camera-sized range of sorted platforms, carries walkers using the same rotating surface as the player and applies torque only for the player. [Models](models.cpp) uploads the meshes once and supplies the current position and rotation to the existing Vulkan actor pass.

[Core tests](core_tests.cpp) check the [shell pickup](../../src/ov054/star_coin.cpp), tilt and fall timing, a missed jump into lava, the retry and the exit pipe. Both fresh and linked starts skip 108 unchanged frames during 8-5. The route starts without map-dependent visitors. Camera timing, other enemy interactions and visual agreement with DS hardware still need comparison.

### World 8 first castle

Press Enter after 8-4 or start with `--play --course 8-11`. Hit a toggle block to change tracks, ride the platforms over lava and jump from the swinging ropes. Press Up at the red door. In the second room, dodge the bone throws, run under Dry Bowser during the jump and land on the switch from above.

| Replay | Ticks | Coins at clear | Star Coins | Time bonus |
| --- | ---: | ---: | ---: | ---: |
| `dry-castle` | 4,361 | 13 | 0 | 22,100 |
| `dry-stars` | 5,468 | 12 | 3 | 20,850 |
| `dry-castle-run` | 194,633 | 47 | 35 | 22,100 |

[Course loading](course.cpp) reads the starting flags and resolves the boss, visitor and switch links. [Movement](movement.cpp) follows [tile attributes](../../src/ov010/tile_follower.cpp) for the fourteen platform starts. The two ropes share one simulation because their activation windows do not overlap. Triangle and rectangle lifts use the stop lines from [TriLift](../../src/ov100/tri_lift.cpp) and [RectLift](../../src/ov100/rect_lift.cpp). [Models](models.cpp) caches poses once, including the separate skeleton animation bank for this fight.

[The bridge sequence](bridge.cpp) follows the second [KoopaNew](../../src/ov013/koopa_new.cpp) entrance, three throws and defeat timers. The switch drops the bridge over a pit. [Core tests](core_tests.cpp) check the checkpoint after a missed jump, take a separate detour to the third Star Coin and back to the boss door, and compare movement, actor counts and bridge states from fresh and linked starts. Both runs skip 1,051 unchanged frames during the castle.

The direct replays skip the castle Star Coins. To get all three, [`dry-stars`](dry_stars.hpp) starts Small with an empty reserve. Stay on the upper track for the first coin. Ground pound the switch and ride the high platform as it drops onto the lower track. Wait for it to carry you left to the second coin and reverse. Jump off to the right. After the checkpoint, go above the boss door and cross the hidden lifts to the third coin. Return under the door and finish the bridge fight.

```sh
./g3_course --rom "$rom" --play --route dry-stars --window-height 720
./g3_course_tests --verify-dry-stars "$rom" --scale 4 --compact
```

The lift checks the outgoing tile at each vertical joint. During a fall it tests the crossed bottom edge for a flat track or the endpoint of a rising diagonal. A separate test stays aboard after the second coin to check the diagonal launch and landing. Other track shapes, alternative attacks, projectile contacts, camera timing and bridge effects still need comparison with DS gameplay.

### World 8-4 Scuttlebugs

**All three Star Coins** · Bring a Mini Mushroom in reserve or start a practice run with `--mini-reserve`. Collect the first two Star Coins as usual. On the long moving stone toward the end, press **R** and wait for the mushroom to fall. Step off the right side, turn back underneath the stone and hold Down on the small pipe. Inside the maze, drop left, cross the bottom and climb the right wall. Run left through the narrow top passage. After picking up the last coin, drop into the slot and hold Left against the side pipe.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 8-4 --mini-reserve
build/linux/course/g3_course --rom "$rom" --play --route mini-scuttle --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-mini-scuttle "$rom" --scale 4 --compact
```

The [4,146-update replay](mini_maze.hpp) starts in Small form with a stocked mushroom and releases it at update 1,810 (counting from zero). The regular controller mask stream omits reserve actions. The player applies the release separately. The route finishes in Mini form with 25 regular coins, all three Star Coins, four stomps, zero deaths and an 11,300-point time bonus. The save resumes at 8-11. Use a fresh progress file for practice. Omit the reserve option to load an existing save.

The [loader](course.cpp) identifies rooms that use Mini maze tiles when it builds their terrain. The [movement code](movement.cpp) checks each tile’s four 8×8 quadrants using the low bits of its existing collision flags, following [TileContact](../../src/ov000/tile_contact.cpp). The Vulkan terrain layout and tile uploads stay the same.

To try Star power, take the lower ledge after the second Star Coin. Brake before the raised blocks, jump into the Star block from below and jump back to catch the bouncing Star. Wait against the wall for the Scuttlebugs. The [ROM test](core_tests.cpp) branches from the normal replay after update 1,423. It collects the Star on update 1,570, hits Scuttlebugs on updates 1,588, 1,713 and 2,012, then checks the chain reset at 2,160 and expiry at 2,170. The ordinary clear replay continues over the blocks.

Press Enter after the 8-3 time bonus or start at slot `8-4`. Bounce off the Scuttlebugs to reach the Star Coin above the checkpoint. Wait for the narrow platform to rise before jumping for the second coin. On the last stretch, watch the longer platforms slide into place before leaving the smaller ones.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 8-4
build/linux/course/g3_course --rom "$rom" --play --headless --route scuttle --frames 2436 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --headless --route scuttle-run --frames 190272 --skip-unchanged
build/linux/course/g3_course_core_tests --benchmark-scuttle "$rom"
```

| Replay | Start | Ticks | Unchanged frames | Coins | Extra lives | Star Coins |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| `scuttle` | 8-4 | 2,436 | 77 | 26 | 0 | 2 |
| `scuttle-run` | 1-1 | 190,272 | 17,054 | 34 | 9 | 35 |

Both replays reach the flag with four stomps, the first two Star Coins and a 12,800-point time bonus. The checkpoint test deliberately misses a platform after the second coin. It checks that the first coin stays collected and that the second coin and the Scuttlebugs reset.

[The simulation](scuttlebug.cpp) uses the [Scuttlebug movement tables](../../src/ov080/gasagoso.cpp) and [pair spawning timers](../../src/ov080/gasagoso_creator.cpp). The main area has seven placed Scuttlebugs and three independent spawn zones. It reuses the moving platform collision and rendering code from the castle courses. The renderer caches the walking and hanging poses at load time and scales a shared strip for each thread.

The side room and third Star Coin are outside this route. The native player still needs the small entrance and small Goomba behavior. Thread retraction, turns, contact with moving platforms and some enemy reactions are approximate.

### World 8-3 moray

Press Enter after the first tower’s time bonus or start at slot `8-3`. Enter the pipe and swim up the shaft past the bubbles and side passages. Cross the checkpoint, then keep moving right as the giant moray breaks through the bricks. Take the pipe back to the surface and reach the flag.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 8-3
build/linux/course/g3_course --rom "$rom" --play --headless --route moray --frames 6854 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --headless --route moray-run --frames 187836 --skip-unchanged
build/linux/course/g3_course_core_tests --benchmark-moray "$rom"
```

| Replay | Start | Ticks | Unchanged frames | Coins | Extra lives | Star Coins |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| `moray` | 8-3 | 6,854 | 270 | 14 | 0 | 2 |
| `moray-stars` | 8-3 | 7,237 | 331 | 15 | 0 | 3 |
| `moray-run` | 1-1 | 187,836 | 16,977 | 8 | 9 | 33 |

The `moray` and `moray-run` routes collect the first and third Star Coins. For all three, start Small with a Mushroom in reserve. Swim under the second coin and press **R** to drop the Mushroom. Wait for the moray to break the bricks, swim up into the pocket, then head right after the hit. Swim down for the third coin and return to the surface through the upper pipe.

```sh
build/linux/course/g3_course --rom "$rom" --play --route moray-stars --window-height 720
build/linux/course/g3_course_tests --verify-moray-stars "$rom" --scale 4 --compact
```

Counting input updates from zero, `moray-stars` releases the Mushroom at 4,110, grows at 4,304, collects the second coin at 4,349 and takes the hit at 4,377. The third coin follows at 5,949. The player saves all three at the flag. The reserve action is separate from the DS button masks printed by `--print-inputs`.

The checkpoint test uses the same approach without releasing a Mushroom. The hit costs a life and the restart restores the bricks and resets the chase. Another test checks the direction and duration of the bubble’s initial push.

[The simulation](moray.cpp) uses joint positions computed at load time from the cartridge animation. Collision and brick breaking continue even if a frame is skipped or no GPU is present. [The renderer](models.cpp) shares one texture bank between the two moray sizes. The bubble cycle starts at deterministic offsets. Optional switch and red coin events and exact camera and enemy timing still need work.

### World 8 first tower

Press Enter after the 8-2 time bonus or start at course slot `8-9`. Climb through the gaps between moving stone blocks, cross the checkpoint and hold Up at the door on the upper left. In the arena, masked Bowser Jr. ducks when you jump close to him. Dodge the thrown shell and aim to land on his head during a leap. After two hits, watch for a higher jump across the room.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 8-9
build/linux/course/g3_course --rom "$rom" --play --headless --route crusher-tower --frames 6178 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --headless --route crusher-tower-run --frames 180982 --skip-unchanged
build/linux/course/g3_course_core_tests --benchmark-crusher-tower "$rom"
```

| Replay | Start | Ticks | Unchanged frames | Coins | Extra lives | Star Coins |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| `crusher-tower` | 8-9 | 6,178 | 797 | 22 | 0 | 0 |
| `crusher-stars` | 8-9 | 6,722 | 773 | 25 | 0 | 3 |
| `crusher-tower-run` | 1-1 | 180,982 | 16,707 | 94 | 8 | 31 |

`crusher-tower` and `crusher-tower-run` skip the tower’s Star Coins and earn a 19,150-point time bonus. The linked run keeps all 31 earlier Star Coins.

The [three-coin replay](crusher_stars.hpp) starts Small with an empty reserve. Jump from the left end of the moving slab to the first coin. Below the checkpoint, jump into the narrow pocket from the right for the second. Near the boss door, hit the hidden block above the left side of the doorway. Run left, jump and kick off the wall to land on that block. Jump right to the last coin, then return to the door. The route finishes without a death and earns an 18,500-point time bonus.

```sh
build/linux/course/g3_course --rom "$rom" --play --route crusher-stars --window-height 720
build/linux/course/g3_course_tests --verify-crusher-stars "$rom" --scale 4 --compact
```

A separate test takes a hit and checks that the checkpoint reloads the hall without the boss or shell. A second test jumps on the incoming shell, kicks it back and checks both outcomes. The boss takes damage from a stomp while stunned or recovers after 256 ticks if the player waits. Other attack sequences and optional encounters still need comparison with the original.

### World 8-2 cistern

Press Enter after clearing 8-1 or start directly in 8-2. Enter the pipe in the right wall. Tap Jump repeatedly to swim. Hit the switch on the underside of the ledge to the right, follow the rising water through the platform and enter the pipe on the left. If the water drains, hit the switch again after it resets.

In the next room, swim left and land on the floor switch. Cross the five barrels to the right and jump off the last one before it sinks. Weave through the brick openings to reach the checkpoint and the right pipe. Use the two remaining ceiling switches to climb, swim around the growing blocks and hold Up under the pipe overhead. Jump across the small platforms to the flag.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 8-2 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --headless --route cistern --frames 5492 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --headless --route cistern-run --frames 174804 --skip-unchanged
build/linux/course/g3_course_core_tests --benchmark-cistern "$rom"
```

| Replay | Start | Ticks | Unchanged frames | Coins | Extra lives | Star Coins |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| `cistern` | 8-2 | 5,492 | 661 | 12 | 0 | 0 |
| `cistern-run` | 1-1 | 174,804 | 15,910 | 72 | 8 | 31 |

The linked replay appends the same inputs to `graveyard-run`. Both paths pass through six pipes and seven views, activate the checkpoint and finish as Small Mario with 200 flag points and a 10,850-point time bonus. A separate [gameplay test](core_tests.cpp) collects the first Star Coin. Hold Left against the wall as you fall out of the last narrow shaft in the brick passage. Wall jump toward the right just below the opening and keep holding Right and Jump. Land on the ledge, then turn back toward the checkpoint. This path reaches the same flag in 5,498 ticks and keeps the coin after a checkpoint death. Other tests let a switch expire and stay on a sinking barrel until it ejects the player.

The [loader](course.cpp) reads the [switch](../../src/ov054/block.cpp) orientation and reset delay once per view. The [water simulation](sewer.cpp) uses the [surface](../../src/ov054/surface.cpp) event and speed to raise and drain the water. Five [barrels](../../src/ov096/barrel.cpp) stay active in their room, including offscreen. [Pipe currents](../../src/ov087/water_current.cpp) and [growing blocks](../../src/ov111/growing_block.cpp) share the existing native movement and drawing paths.

Two additional [8-2 replays](mini_detours.hpp) start as Small Mario with a Mini Mushroom in reserve. Both finish as Mini without a death. They take different paths to the checkpoint.

| Replay | Updates | Pipes | Regular coins | Star Coins | Time bonus |
|---|---:|---:|---:|---|---:|
| `mini-cistern` | 6,450 | 7 | 13 | Second and third | 9,950 |
| `cistern-stars` | 6,747 | 6 | 12 | All three | 9,400 |

For the hidden room, release the reserve on update 1,557 at the floor switch. Swim up, then run right along the raised water into the narrow side pipe. Area 3 starts on update 2,191. Jump across the shelves to the right exit. The return to area 2 starts on update 2,509. This route visits all eight views and skips the brick shaft.

For all three Star Coins, stay Small through the shaft. Take the first coin on update 2,979 and release the reserve after the checkpoint on update 3,308. Swim up under the second coin. In the next chamber, rise on the right side of the dividing wall to collect the third. Sink below the wall, hit the switch again and swim up the left side to the ceiling pipe. The second and third pickups occur on updates 3,974 and 4,932.

```sh
build/linux/course/g3_course --rom "$rom" --play --route mini-cistern
build/linux/course/g3_course --rom "$rom" --play --route cistern-stars
build/linux/course/g3_course --rom "$rom" --play --course 8-2 --mini-reserve
build/linux/course/g3_course_tests --verify-mini-cistern "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-cistern-stars "$rom" --scale 4 --compact
python3 renderer/course/benchmark.py --player build/linux/course/g3_course --rom "$rom" --route cistern-stars --scale 1 --compare-redraw --runs 3
```

Use R in manual play. The replays release the item automatically. The [selector tests](selector_tests.cpp) check the pickups, pipe transfers and saved progress. Barrel recovery and spin are approximations. Flying random blocks, effects, sounds and exact timing still need comparison with DS gameplay.

### World 8-1 graveyard

Press Enter after the World 6 Castle clear or start in 8-1. Watch the crows overhead and jump across the pumpkin Goombas.

For the first Star Coin, hit the question block above the pit between two slopes. Hold X or left Shift as you touch the springboard from the side. Carry it right, slow down on the two raised blocks and release Run while grounded. Releasing in the air or at speed throws the board. Land on the springboard and press Jump during compression, or release Jump if you landed holding it. Aim for the right overhead opening. Steer right as the automatic rise ends to take the coin. Fall through either side of the room to return to the graveyard.

After the checkpoint, use the staircase of launchers to reach the second Star Coin. Drop into the gap just left of the giant launcher to collect the third, then wall jump out toward the flag.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 8-1 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --headless --route graveyard --frames 1982 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --headless --route graveyard-run --frames 169312 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --headless --route graveyard-stars --frames 2566 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --headless --route graveyard-stars-run --frames 169896 --skip-unchanged
build/linux/course/g3_course_core_tests --benchmark-graveyard "$rom"
```

| Replay | Starts in | Ticks | Coins at clear | Extra lives | Total Star Coins |
| --- | --- | ---: | ---: | ---: | ---: |
| `graveyard` | 8-1 | 1,982 | 7 | 0 | 2 |
| `graveyard-run` | 1-1 | 169,312 | 60 | 8 | 31 |
| `graveyard-stars` | 8-1 | 2,566 | 8 | 0 | 3 |
| `graveyard-stars-run` | 1-1 | 169,896 | 61 | 8 | 32 |

Each linked replay appends its 8-1 inputs to `tank-castle-run`. Both paths clear 8-1 with nine stomps and no deaths. The original path earns a 2,000-point flag bonus and skips 57 unchanged frames. The three-coin path throws the springboard left, bounces off a crow into the right opening, earns 800 flag points and skips 101 unchanged frames.

The [course loader](course.cpp) reads the four [entrance rectangles](../../src/ov054/entrance_collider.cpp) and prepares both areas before play. The [question block](../../src/ov010/content_block.cpp) releases a [springboard](../../src/ov054/jump_step.cpp) when the block settles. [Playback tests](core_tests.cpp) also cover the 17-tick spring launch, the left entrance, both return points and checkpoint recovery. A death after the checkpoint keeps the first Star Coin and resets the two collected outside.

The [table generator](port.py) reads the [crow turn and speed tables](../../src/ov038/crow.cpp) from the decomp. The simulation shares launcher and projectile handling between regular Bullet Bills and [Banzai Bills](../../src/ov042/killer_cannon.cpp), with separate collision sizes. The [model cache](models.cpp) prepares crow poses and launcher meshes from the cartridge before play.

The [same carry controls](#carrying-a-springboard) work with the springboards in slots 2-8, 5-2, 5-10, 6-9 and 8-9. The board uses the same hand positions and throw timing as a shell. It can rebound three times, losing half its speed on each bounce. Tilt and impact effects remain incomplete. Crow turns, projectile rotation, particle effects and offscreen timing still need comparison with the original game.

### World 6 Castle, Monty Tank

Press Enter after the 6-6 time bonus or start in 6-11. Cross the moving blocks over lava. Press Up at the first door, climb the shaft, then press Up again at the boss door. Wait for the pilot to emerge before jumping on him. Each of the first two hits triggers a sweep across the road and adds a turret. Bounce off a Bullet Bill to reach the highest tier. After the third hit, collect the key.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 6-11 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --headless --route tank-castle --frames 5615 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --headless --route tank-castle-run --frames 167330 --skip-unchanged
build/linux/course/g3_course_core_tests --benchmark-tank-castle "$rom"
```

| Replay | Starts in | Ticks | Coins at clear | Extra lives | Total Star Coins |
| --- | --- | ---: | ---: | ---: | ---: |
| `tank-castle` | 6-11 | 5,615 | 26 | 0 | 1 |
| `tank-castle-run` | 1-1 | 167,330 | 53 | 8 | 29 |

The linked replay appends the same 5,615 inputs to `spin-cliffs-run`. Both clear the castle without a death, collect the second Star Coin and skip 710 unchanged frames in the castle. A separate test deliberately loses a life in the arena, checks the return to the checkpoint with that Star Coin and verifies that the boss and projectiles reset.

The loader reads 19 moving blocks in the first hall and five in the shaft. The [horizontal](../../src/ov010/horizontal_mover.cpp) and [vertical](../../src/ov010/vertical_mover.cpp) movers use the original speed limits and share collision and mesh data with the spiked blocks. The [tank simulation](tank.cpp) uses the [decomp's](../../src/ov019/chorotank.cpp) deck offsets, pilot jump velocities, camera offsets and bomb timers. The [model cache](models.cpp) shares one texture bank across the turrets and tires and stores all three wheels together in each of 32 poses.

The route leaves the first and third Star Coins unverified. Bomb carrying and some explosion effects are missing. The intro, camera, sweep timing, firing angles, contacts and victory sequence still need comparison with the original game.

### World 6-6 spin platforms and pipe cannons

Press Enter after 6-5 or start in 6-6. Jump from a rotating platform to spin and glide. Release Left and Right and press Down to dive. To reach the first Star Coin, ground-pound the switch block from above and press the blue P Switch that drops from it. Cross the wall while its bricks are coins. After the checkpoint, hit the ceiling switch from below to reach the high pipe. In the last area, press Down on each cannon rim and steer onto the next pipe after the launch.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 6-6 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --headless --route spin-cliffs --frames 6157 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --headless --route spin-cliffs-run --frames 161715 --skip-unchanged
build/linux/course/g3_course_core_tests --benchmark-spin-cliffs "$rom"
```

| Replay | Starts in | Ticks | Coins at flag | Extra lives | Total Star Coins |
| --- | --- | ---: | ---: | ---: | ---: |
| `spin-cliffs` | 6-6 | 6,157 | 48 | 0 | 3 |
| `spin-cliffs-run` | 1-1 | 161,715 | 27 | 8 | 28 |

The linked replay appends the same 6,157 inputs to `whirlpool-run`. It starts 6-6 with 79 coins and earns an extra life at 100. Both replays clear the three areas with two pipe transfers, six cannon shots, one stomp and no deaths. The checkpoint test deliberately loses a life after the second switch and checks that the first two Star Coins survive the retry.

[Chain Chomps](../../src/ov057/wanwan.cpp) track the player, hop twice and lunge until the chain goes taut. Three ground pounds sink a [post](../../src/ov057/wanwan_anchor.cpp) and release its Chomp. The CPU simulates the links in fixed point. The renderer shares a single link mesh and two jaw animations across all three enemies. [Blue switches](../../src/ov054/block.cpp) update the affected tile list only at activation and expiry. The [background sampler](../shaders/terrain.comp) repeats the upper sky page during the tallest climbs without copying the map.

The run checks the upper pipe route. The lower entrance, map-dependent Hammer Bros. and flying item blocks, exact enemy contact timing, and a frame comparison with DS hardware remain unverified.

### World 6 second tower and 6-5

Press Enter after the 6-4 time bonus to enter the second tower. The cartridge identifies it as 6-10. Climb past the wall beetles, use the narrow ledges and enter the door above the checkpoint. Land three stomps on Bowser Jr. while the platform tilts above the lava. After the victory sequence, press Enter for 6-5.

In 6-5, look for an upper pipe and a whirlpool above a gap in the floor. The active funnel pulls the player down into a lower room. The exit pipe returns to the tunnel. Two falling platforms lead to the flag.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 6-10 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --course 6-5 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --headless --route whirlpool-run --frames 155558 --skip-unchanged
```

| Replay | Starts in | Course ticks | Total ticks | Coins at exit | Total Star Coins |
| --- | --- | ---: | ---: | ---: | ---: |
| `lava-tower` | 6-10 | 6,744 | 6,744 | 8 | 0 |
| `lava-tower-run` | 1-1 | 7,101 | 147,201 | 61 | 22 |
| `whirlpool` | 6-5 | 8,357 | 8,357 | 18 | 3 |
| `whirlpool-run` | 1-1 | 8,357 | 155,558 | 79 | 25 |

The tower reuses the wall beetle, cannon, skeleton and tilting arena systems. The upside-down [Buzzy Beetle](../../src/ov068/met.cpp) uses the existing shell collision path. The linked player arrives as Super, loses that power and joins the solo climb at the first landing. Both 6-5 routes use identical controls through five pipe transfers and one [underwater exit](../../src/ov054/entrance_collider.cpp).

The [whirlpool](../../src/ov087/waterland_uzu.cpp) pulls for 210 ticks after entering view. It shrinks, rests for 240 ticks and grows again. The CPU tracks contact and motion in fixed point. The renderer uploads the 30 animation frames once and selects a mesh for each visible funnel. Vulkan blends it with the scene using the water pipeline. The [fish spawner](../../src/ov025/pukupuku_creator.cpp) tracks travel and time between groups. [Small](../../src/ov025/pukupuku.cpp) and [large](../../src/ov067/big_pukupuku.cpp) fish use separate pursuit limits.

The [tests](core_tests.cpp) check the checkpoint retries, boss damage, room sequence and pickups. The tower Star Coins, alternate routes and exact frame timing against a DS remain unverified.

### World 6-4 firebars

Press Enter after the 6-3 time bonus or start in 6-4. On a narrow ledge, press Down to hang below a firebar or Up to climb back onto the ledge. Step on the red switch and double back to the two temporary blocks. Wall jump to the checkpoint, then hold Right against the pipe. Across the lifts, the high pipe leads to the third Star Coin. Below it, jump while holding Up to enter the ceiling pipe to the flag.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 6-4 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --headless --route firebars --frames 5572 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --headless --route firebars-run --frames 140100 --skip-unchanged
build/linux/course/g3_course_tests --verify-firebars "$rom" --scale 4 --compact
build/linux/course/g3_course_core_tests --benchmark-firebars "$rom"
```

| Replay | Form entering 6-4 | Course ticks | Total ticks | Pipe transfers | Coins at exit | Total Star Coins |
|---|---|---:|---:|---:|---:|---:|
| `firebars` | Small | 5,572 | 5,572 | 4 | 15 | 1 |
| `firebars-run` | Super | 4,706 | 140,100 | 2 | 52 | 22 |

The two replays exercise all four views between them. The [simulation](cloud.cpp) follows [Firebar1](../../src/ov024/firebar_1.cpp) for pivot size, segment spacing, rotation and opposite arms. The [renderer](models.cpp) resolves four texture and palette pairs at load time. It skips offscreen bars, clips individual flames and sends the visible instances to the existing Vulkan actor pass. The vertex shader spins each flame independently of the arm angle.

[TileContact](../../src/itcm/tile_contact_itcm.cpp) tests one-way support separately from the ledge surface type. The native collision check also accepts narrow ledge ends. Aligned coins use the tile path. Half-tile offsets apply to both the pickup probes and the visible coin.

The [tests](core_tests.cpp) check the switch timer, a missed crossing and retry, pipe order, pickups and the full input sequence through the time bonus. The first two Star Coins and exact visual and timing comparisons against the DS remain unverified.

### World 6-3 rolling logs

Press Enter after the first World 6 Tower or start with `--play --course 6-3`. Stand on the pipe before the first wall and hold Down. Keep moving on the logs and jump between them. At the far end of each underground crossing, jump into the ceiling pipe while holding Up. On the surface, the rightmost entrance before the second wall leads onward. The pipe above the second Star Coin also takes you back to the surface.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 6-3 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --headless --route forest --frames 4141 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --headless --route forest-run --frames 135394 --skip-unchanged
build/linux/course/g3_course_tests --verify-forest "$rom" --scale 4 --compact
build/linux/course/g3_course_core_tests --benchmark-forest "$rom"
```

| Replay | Entry form | 6-3 ticks | Total ticks | Pipe transfers | Coins at exit | Time bonus |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| `forest` | Small | 4,141 | 4,141 | 6 | 23 | 17,450 |
| `forest-run` | Super | 3,647 | 135,394 | 4 | 34 | 17,550 |

Both routes reach the checkpoint and flag without a death. The standalone replay takes the detour for Star Coin 2. The linked run skips it and finishes with 22 Star Coins. The retry test lets the first log roll far enough to drop the player into poison, then checks the restart.

[WMaruta](../../src/ov087/w_maruta.cpp) tracks two angles. The total spin rotates the log mesh. Only the rotation since landing lowers its contact line. Jumping restores the line while the log coasts. The [native simulation](movement.cpp) uses fixed-point arithmetic for this contact and shares the projectile pool between ground plants and [VPakkun](../../src/ov032/v_pakkun.cpp). The [renderer](models.cpp) uploads the log mesh and eight poison texture frames at load time. Vulkan rotates each visible log and evaluates the two waves using the [surface parameters](../../src/ov054/surface_waves.cpp).

These checks cover two paths. Remaining differences include rotating and curved blocks, the Moneybag enemy, map-dependent encounters, pipe plant aiming and background effects. A full collectible route and frame comparisons with the DS remain unverified.

### World 6 first tower

Press Enter after 6-2 or start with `--play --course 6-9`. The cartridge stores this tower in slot 9. Wait for the horizontal spikes to retract, then jump to the next ledge. Use the springboard near the top of the shaft. Stand still and press Up at each door. The second climb leads to a room with a red door. In the arena, your position tilts the deck. Stay clear of the floor spikes and land three stomps on Bowser Jr.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 6-9 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --headless --route tower6 --frames 4097 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --headless --route tower6-run --frames 131747 --skip-unchanged
build/linux/course/g3_course_tests --verify-tower6 "$rom" --scale 4 --compact
build/linux/course/g3_course_core_tests --benchmark-tower6 "$rom"
```

| Replay | Entry form | Tower ticks | Total ticks | Coins at exit | Extra lives | Time bonus |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| `tower6` | Small | 4,097 | 4,097 | 12 | 0 | 21,850 |
| `tower6-run` | Super | 4,535 | 131,747 | 5 | 7 | 21,350 |

Both replays pass the checkpoint and three doors without taking damage. The linked run brings 90 coins and 22 Star Coins from 6-2. It earns a life when the coin counter rolls over. The two routes share the fight inputs after the red door.

[ITestKui](../../src/ov120/i_test_kui.cpp) supplies the motion curves for two independently timed groups of spikes. The [simulation](movement.cpp) tracks a window of nearby pillars and tests their shafts and sloping tips in fixed point. [WRift](../../src/ov048/w_rift.cpp) supplies the deck's tilt and suspension behavior. The [renderer](models.cpp) reuses resident meshes for all four pillar directions and applies the deck's collision angle to its draw.

The tests also cover a fall from the deck, checkpoint respawn and the return pipe in the Star Coin room. The normal clears skip that room. Collecting all three Star Coins, map-dependent encounters, shake effects and frame-by-frame comparison with the DS remain unverified.

### World 6-2 tides and pipe launchers

Press Enter after the 6-1 time bonus or load 6-2 directly. Hold Right while standing beside each horizontal pipe. In the middle view, tap Jump to swim, surface by the green launchers and press Down on the second rim. The shot carries you through the opening above the wall. Swim under the low passages to reach the exit pipe.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 6-2 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --headless --route tide --frames 4641 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --headless --route tide-clouds --frames 8112 --skip-unchanged
build/linux/course/g3_course_tests --verify-tide-clouds "$rom" --scale 4 --compact
build/linux/course/g3_course --rom "$rom" --play --headless --route tide-run --frames 127212 --skip-unchanged
build/linux/course/g3_course_tests --verify-tide "$rom" --scale 4 --compact
build/linux/course/g3_course_core_tests --benchmark-tide "$rom"
```

| Replay | Form entering 6-2 | Course ticks | Total ticks | Coins at exit | Time bonus |
|---|---|---:|---:|---:|---:|
| `tide` | Small | 4,641 | 4,641 | 28 | 20,800 |
| `tide-clouds` | Small | 8,112 | 8,112 | 30 | 17,350 |
| `tide-run` | Super | 4,667 | 127,212 | 90 | 20,750 |

All three routes pass the checkpoint, use both side pipes and clear the normal flag without a death. The linked run retains six extra lives and 22 Star Coins. The replays skip the three Star Coins in 6-2.

For the [cloud detour](tide_clouds.hpp), hold Down on the **first vertical launcher**. The [entrance collider](../../src/ov054/entrance_collider.cpp) waits longer during a pipe launch. Land on the moving lift, jump under a winged block and turn back to catch the falling 1-Up. Near the end, step left off the lift onto the green pipe and press Down. Falling through the cloud gap instead sends you back to the water before the checkpoint. The controller tests exercise both returns.

The cartridge places 120 coin blocks and eight 1-Up blocks along the scrolling path. The loader orders the row once by horizontal position. The one-way camera lets the [simulation](snow.cpp) activate blocks as they approach and retire them behind the player. The renderer reuses the [flying block](../../src/ov054/flying_block.cpp) poses from the other courses.

The [water simulation](sewer.cpp) follows [Surface::AdvanceWave](../../src/ov054/surface.cpp). Each view starts its own cycle. The middle view moves the surface by eight tiles. Swimming and rendering share the fixed-point height, with a two-pixel offset for the visible crest. The [loader](port.py) reads the launch parameters from [CarryingSegmentChain](../../src/ov010/carrying_segment_chain.cpp). The [renderer](models.cpp) prepares the bend angles once and reflects the same meshes for leftward shots.

Map-dependent encounters, the remaining launcher trajectories, Star Coin routes and frame-by-frame DS comparisons still need work.

### World 6-A sand tornadoes

Use `--play --course 6-7` to start World 6-A. Jump across the quicksand and enter the first tornado. It pulls the player toward its center, lifts them and launches a spin jump. Steer right after release to collect the first Star Coin. A second tornado follows the checkpoint. Enter the pipe at the right edge of the desert to reach the normal flag.

```sh
build/linux/course/g3_course --rom "$rom" --play --route sand-spin --frames 2971
build/linux/course/g3_course_tests --verify-sand-spin "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-sand-spin "$rom" --scale 4 --compact
```

The `sand-spin` replay takes 2,971 updates, uses both tornadoes and reaches the flag with 20 regular coins, one Star Coin, one stomp and no deaths. Each of the eight [Lakitu zones](../../src/ov066/jugem_creator.cpp) has its own rider, timers and Spiny slots. Their bounds overlap. The [tornado contact](../../src/ov086/sand_tornado.cpp) and [spin release](../../src/ov010/slot_player.cpp) run in fixed point. The [model loader](models.cpp) prepares 40 poses with the two shells’ texture transforms for playback at half speed. The [tests](core_tests.cpp) restart during the first lift and check the player and riders reset.

For the second Star Coin, slow down after the first coin and sink into the narrow sand pit between the ledges. The [entrance collider](../../src/ov054/entrance_collider.cpp) leads to the top of a shaft. Slide down the left wall and wall jump right under the overhang. Drop back down the left side, avoid the Spinies and climb the opposite side to the pipe. After the second tornado, press Down on the pipe to the right of the two hills. Jump left over the giant Piranha Plant for the third Star Coin and leave through the left pipe.

The `sand-stars` replay starts as Small Mario, collects all three Star Coins and clears with 22 regular coins, one stomp and no deaths. The two bonus rooms use separate views of area 2. The loader keeps their enemies separate. The [model cache](models.cpp) counts one draw per Spiny or Pokey segment and skips the Pokey meshes when a level has only Spinies.

```sh
build/linux/course/g3_course --rom "$rom" --play --route sand-stars --frames 5313
build/linux/course/g3_course_tests --verify-sand-stars "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-sand-stars "$rom" --scale 4 --compact
```

Hammer Bros., flying blocks and some coin placements remain incomplete. Rider movement, tornado contact timing and appearance still need DS comparisons. The rendering checks compare incremental and full Vulkan output.

### World 7-4 spinning platforms

Use `--play --course 7-4` to start the climb. Land on a spinning platform, release Jump, then press it again to launch. Steer in the air and bounce on the spring mushrooms to keep spinning. For a faster descent, let go of Left and Right and hold Down.

The replay takes the right side for the first Star Coin, crosses to the middle for the second and passes the checkpoint. Spin from the platform above the checkpoint, catch the high spring on the left and drift right through the third Star Coin. Bounce on the spring under the ceiling pipe and hold Up to enter. Two more launches lead to the normal flag.

```sh
build/linux/course/g3_course --rom "$rom" --play --route sky-spin --frames 4595
build/linux/course/g3_course_tests --verify-sky-spin "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-sky-spin "$rom" --scale 4 --compact
```

The normal replay finishes with all three Star Coins and 17 regular coins. The tests also check that springs stay visible while their centers pass beyond the camera edge.

For the secret exit, enter as Mini Mario. After collecting Star Coin 3, drift left for a second bounce on the same spring. Land on the winged question block to the left. Jump into the recess as the block rises, run right to the edge and jump back left over the wall. Drop down the shaft and hold Up while jumping into the small ceiling pipe. The red flag leads to World 7 Castle (slot `7-11`).

The `mini-sky` replay starts with Mini form and fresh counters. It clears with three Star Coins, six regular coins and no deaths in 4,188 updates. To play manually, use a save from a previous clear in Mini form. Selecting `--course 7-4` overrides the starting slot while retaining the saved form.

```sh
build/linux/course/g3_course --rom "$rom" --play --route mini-sky
build/linux/course/g3_course --rom "$rom" --play --course 7-4 --progress my.g3progress
build/linux/course/g3_course_tests --verify-mini-sky "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-mini-sky "$rom" --scale 4 --compact
```

The [block simulation](snow.cpp) shares the vertical wave and contact code with the moving snowfield block. The stationary type keeps its horizontal position and has no reversal timer. The [renderer](models.cpp) loads wing poses once for levels that use the block. The optional pipe room, flying random block, cloud decoration and exact DS timing still need verification.

#### World 7-4 bonus shaft

The [`sky-bonus` replay](sky_bonus.hpp) starts as Super Mario with empty counters and no reserve. To play the route yourself, bring Super form from an earlier clear with `--progress`. Take the normal route past the three Star Coins and through the first ceiling pipe.

1. Launch from both spinning platforms. Land on the ledge and break through the column of three bricks on the left with ground pounds.
2. Drop to the floor and hit the brick against the right wall from below. Climb the vine through the gap and jump right into the ceiling pipe.
3. In the bonus shaft, alternate left and right between the seven spinning platforms. The last launch hits an upside-down P Switch.
4. Drift right to clear the launchers. Release both directions and press Down to dive. Steer along the trail of 207 coins, then enter the pipe on the bottom right and run to the flag.

The switch lasts 540 updates. The loader records the 221 affected tiles in the shaft. On room entry the simulation reserves space for the changes and their undo history. Picking up the 14 ordinary coins during the climb leaves only the 207 hidden tiles to update when the switch fires. Collected coins stay gone after the timer expires. With the 19 earlier coins the replay earns two extra lives and finishes with 40 coins.

```sh
build/linux/course/g3_course --rom "$rom" --play --route sky-bonus --frames 7967 --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-sky-bonus "$rom" --scale 4 --compact
python3 renderer/course/benchmark.py --player build/linux/course/g3_course --rom "$rom" --route sky-bonus --scale 1 --compare-redraw --runs 3
```

### World 7-5 Bob-ombs and cannons

Start with `--play --course 7-5`. Stomp a Bob-omb and hold Run to carry it. Release Run at the wall by the first Star Coin, then jump clear of the blast. Beyond the checkpoint, the two low cannons fire away from each other even when the player changes sides. The rotating columns guard the third Star Coin.

For the Mini detour, start with `--play --course 7-5 --mini-reserve`. Stomp the Bob-omb by the covered pipe before the checkpoint. Leave it there and press **R** on the ledge to the right. Collect the Mini Mushroom, wait for the blast and hold Down on the exposed pipe. Jump across the bricks and over the divider. Hold Right at the far pipe to return beyond the checkpoint.

To collect **all three Star Coins**, drop into the gap just beyond the tall pipe divider. Hit the question block from below. Wait for the Mega Mushroom to emerge, then follow it right as it hops down. Run left through the divider as Mega Mario, jump over the short wall and drop into the alcove. Return to the right wall and wait for the power to expire. As Super Mario, jump onto the low ledge and walk right into the exit pipe. The `mega-battery` replay follows this route.

Mega Mario currently works in this bonus room only. The port uses the decomp’s movement record, collision bounds and power timers. The mushroom’s hop, growth in tight spaces and the way pipe tiles break are approximate. The destruction meter, bonus lives from destruction, debris, sounds and giant enemy interactions are still missing.

For the normal exit, jump across the pile of bricks and pass the giant cannon. For the secret exit, use three more Bob-ombs to clear a path down to the pipe. The first blast knocks the nearby Bob-omb away. Jump back to catch its replacement, then use the last two blasts to remove the lower layers. Press Down to enter, cross the coin room and jump into the right ceiling pipe while holding Up.

```sh
build/linux/course/g3_course --rom "$rom" --play --route bomb-battery --frames 2511
build/linux/course/g3_course --rom "$rom" --play --route bomb-battery-secret --frames 4145
build/linux/course/g3_course --rom "$rom" --play --route mini-battery --frames 3688
build/linux/course/g3_course --rom "$rom" --play --route mega-battery --frames 4930
for route in bomb-battery bomb-battery-secret mini-battery mega-battery; do
    build/linux/course/g3_course_tests "--verify-$route" "$rom" --scale 1 --compact
    build/linux/course/g3_course_tests "--verify-$route" "$rom" --scale 4 --compact
done
```

All four replays collect the first and third Star Coins. Only `mega-battery` collects the middle coin. The normal route finishes with 23 regular coins, the secret route with 38, the Mini detour with 18 and the Mega detour with 21. Both detours release a practice reserve at update 1,000 and clear the normal exit without touching the checkpoint. For live play, press **R** to release the reserve. The exported button masks only cover movement and jumps. Exact DS spawn and fuse timing remain unverified.

### World 7-6 vine and clouds

Start with `--play --course 7-6`. Just past the checkpoint, collect the mushroom and break the central brick above the vine block. Hit the block below the opening, press Up to climb the vine and ride the moving mushroom to the first Star Coin. The two replays split just after this jump.

- **Normal exit** — Drop through the gap below the clouds. Approach the enclosure from below, jump through its floor for the second Star Coin and leave through the ceiling. Press Down on the tall pipe, cross the room with the flying Koopas and jump into the right ceiling pipe while holding Up. Jump again for the last Star Coin.
- **Secret exit** — Stay above the clouds and jump into the ceiling pipe while holding Up. This leads to a separate flag in the starting area.

```sh
build/linux/course/g3_course --rom "$rom" --play --route sky-vine --frames 4683
build/linux/course/g3_course --rom "$rom" --play --route sky-vine-secret --frames 3358
for route in sky-vine sky-vine-secret; do
    for scale in 1 4; do
        build/linux/course/g3_course_tests --verify-"$route" "$rom" --scale "$scale" --compact
    done
done
```

Both replays finish without a death. The CPU checks cover brick and vine changes, the moving mushroom, room transfers, both flags and restart state. The Vulkan checks compare every frame with a full native redraw. These checks leave map progression, map-dependent enemies, flying blocks, cloud decoration and exact DS timing unverified.

### World 7 Ghost House

Start with `--play --course 7-9`. Hit the switch brick under the middle door and step on the cap. Take the lower right door. Follow the pointing hands and jump under the invisible moving block to release another switch. Step on it, ride the platforms on the right and enter the upper door.

The two direct replays press the P Switch on update 1,493. For the normal exit, run right across the temporary bricks and go past the door for the third Star Coin. Double back on the lower floor to leave. For the secret exit, turn left, hit the vine brick and climb to the high door.

```sh
build/linux/course/g3_course --rom "$rom" --play --route finger-house --frames 3339 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route finger-house-secret --frames 2896 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route finger-dip --frames 4931 --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-finger-dip "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-finger-house "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-finger-house-secret "$rom" --scale 4 --compact
```

The loader resolves the five entrances from their actor records. The first switch stays pressed on return to the hall. The P Switch changes only the affected cells when it turns on or off. All four routes clear without a death. Animation blending and exact DS timing still need work.

#### Upper door and dipping floor

Take the upper middle door after pressing the switch in the hall. The yellow floor holds the player above the second Star Coin. Jump and press Down three times in succession near the left edge. Ride the floor back up and cross to the buried switch on the right. Four more ground pounds expose it. Return through the door on the left before the timer expires. The `finger-dip` replay then joins the normal route and takes the second and third Star Coins through five doors to the flag.

The [dipping floor](../../src/ov118/dipping_surface.cpp) has fourteen 16-pixel sections in this room. A ground pound depresses two adjacent sections by up to 32 pixels. Their slow rebound lasts 96 updates before accelerating. Collision uses fixed-point heights and keeps the player above solid tiles. The port approximates horizontal contact with the player's foot position.

The [Vulkan vertex shader](../shaders/actor.vert) reconstructs the [curved strip](../../src/ov118/w_turntable.cpp) from pairs of heights. The mesh stores the quadratic weights, bottom edge and two vertex colors. Contiguous untouched portions use a single quad. This keeps the vertices resident and updates only the instances for moving sections.

#### All five doors and the wave floor

The `finger-stars` replay starts Small with no reserve. Take the upper middle door for the second Star Coin as above. On returning to the hall, take the upper left door. Jump past the pumpkins on the moving floor to reach the first Star Coin. The upper right room has eight hands that point to a hidden flying block. Hit it from below for a Mushroom when Small or Mini, or a Fire Flower when Super, Fire or Shell. The replay skips this optional reward. In the lower left room, collect the eight coins and press the switch to open the return door. Take the lower right door and follow the normal route to the third Star Coin and flag.

```sh
build/linux/course/g3_course --rom "$rom" --play --route finger-stars --frames 7333 --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-finger-stars "$rom" --scale 4 --compact
python3 renderer/course/benchmark.py --player build/linux/course/g3_course --rom "$rom" --route finger-stars --scale 1 --compare-redraw --runs 3
```

The [wave floor](../../src/ov091/wave_surface.cpp) repeats every 128 updates. The CPU interpolates between the nearest two of 33 fixed-point heights for the player and pumpkins. This approximates the footprint with a single contact point. Vulkan reconstructs the same profile from four sine samples and the edge weights in one resident strip of 64 triangles. Moving the surface requires no vertex or texture uploads.

### World 7-A pipe maze

Use `--play --course 7-8`. Walk right into side pipes, jump while holding Up under a ceiling pipe, or press Down on a floor opening. For the first Star Coin, hit the hidden blocks from below to make a floor in front of the side pipe. Press Down on the cannon to launch past the checkpoint. The pipe below the checkpoint leads to the second Star Coin. Near the top of the maze, hit the growing block three times from below to reach the exit on the right.

```sh
build/linux/course/g3_course --rom "$rom" --play --route sky-pipes --frames 4985 --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-sky-pipes "$rom" --scale 1 --compact
python3 renderer/course/benchmark.py --rom "$rom" --player build/linux/course/g3_course --route sky-pipes --scale 1 --compare-redraw --runs 4
```

The replay collects 21 coins and the first two Star Coins without dying. Eight of its ten pipe trips stay inside the same room. The loader shares one point list between both directions of each path. During travel the camera follows the hidden player while the room clock pauses. A separate test checks that a death after collecting the second Star Coin restores the first one at the checkpoint.

The native runtime handles 17 standard paths in this room. A separate test checks the Mini pipe in both directions. Other special paths, the third Star Coin and exact DS camera timing remain outside this check.

### World 7-3 giant Wiggler

Start with `--play --course 7-3`. Jump over the Wigglers and enter the pipe on the right. Drop from the **left** edge of the landing onto the giant Wiggler. It carries you to the right. Watch the ceiling pipes for falling Goombas. Near the end, jump onto the last platform and hold Up as you jump into the ceiling pipe.

```sh
build/linux/course/g3_course --rom "$rom" --play --route wave-ride --frames 6614 --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-wave-ride "$rom" --scale 1 --compact
python3 renderer/course/benchmark.py --rom "$rom" --player build/linux/course/g3_course --route wave-ride --scale 1 --compare-redraw --runs 4
```

The replay collects the first two Star Coins and reaches the flag with ten ordinary coins, 12 stomps and no deaths. The third Star Coin and the red coin challenge remain unverified. The [core tests](core_tests.cpp) also let a Goomba catch the rider and check the restart at the beginning of the course.

The [decomp](../../src/ov119/path_wiggler.cpp) delays the wave by eight ticks per segment. The [native player](movement.cpp) keeps one circular history for all 29 segments and checks nearby circular surfaces to find the highest point under each rider’s feet. The small vertical oscillations use repeatable starting phases, so their timing can differ from the DS. The [renderer](models.cpp) shares one body texture bank across four reusable meshes and skips segments outside the view.

### World 7-2 steerable lift

Start with `--play --course 7-2`. Jump into the ceiling pipe while holding Up. Land on the platform to start the climb. Walk away from its center to steer and return to the middle to stop drifting. The two sides of the shaft connect. If you hit a ceiling, the lift descends briefly. Once the lift stops at the top, jump into the pipe on the right.

```sh
build/linux/course/g3_course --rom "$rom" --play --route steer --frames 10170 --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-steer "$rom" --scale 1 --compact
python3 renderer/course/benchmark.py --rom "$rom" --player build/linux/course/g3_course --route steer --scale 1 --compare-redraw --runs 4
```

The replay takes both pipes, crosses the checkpoint and reaches the flag with nine coins, five stomps and no deaths. It collects the third Star Coin and leaves the first two behind bricks. The [core tests](core_tests.cpp) also walk off the platform after the checkpoint and board the replacement lift on the retry.

The [`steer-stars` replay](steer_stars.hpp) takes all three Star Coins. For manual practice start with `--play --course 7-2 --shell-reserve` and press R on the first climb. Catch the Blue Shell, jump through the bottom of the first brick enclosure and break out through the roof. After the checkpoint, ground-pound the pair of bricks on the left. Hold Down while moving left to roll through the screen edge. Break the bricks on the right, collect the second Star Coin and return to the lift using the narrow ledge. Jump left for the third coin.

```sh
build/linux/course/g3_course --rom "$rom" --play --route steer-stars --window-height 720
build/linux/course/g3_course_tests --verify-steer-stars "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-steer-stars "$rom" --scale 4 --compact
```

The replay releases the reserve before update 1,901. A raw `--print-inputs` export contains only the button masks. The three pickups occur on updates 2,778, 7,861 and 8,802. Mario reaches the flag in Shell form with 15 regular coins, seven stomps and no deaths. The course player reserves space for the largest Koopa group across loaded rooms before the first pipe transfer.

The [lift simulation](movement.cpp) uses fixed-point motion from the [decomp](../../src/ov088/shifting_lift.cpp). The [renderer](models.cpp) builds seven deck poses once per level and reuses their geometry. A second copy appears only when the deck crosses a screen edge.

### World 7-1 cloud rails

Start with `--play --course 7-1`. Ride the second lift past the high turn. Stay aboard when it drops to the lower rail, then jump for the first Star Coin. Near the end of the room, ride the fast lift across the wide gap. Jump onto the upper cloud or pass under it to reach the lower cloud. Jump and hold Up to enter either ceiling pipe.

| Replay | Path | Star Coins | Coins | Ticks |
|---|---|---|---:|---:|
| `cloud-rails` | Upper pipe, checkpoint and upper rail | 1 and 3 | 8 | 6,037 |
| `cloud-rails-bonus` | Lower pipe, swinging rods and a return beyond the checkpoint | 1 and 2 | 10 | 5,676 |

Both replays reach the same flag with one stomp and no deaths. The [progress test](selector_tests.cpp) saves the upper run, reloads it and takes the lower route. The save keeps all three coins across two clears. Picking up the first coin again leaves the total unchanged. The [core tests](core_tests.cpp) also miss a jump after collecting the third Star Coin. The retry starts at the checkpoint pipe with the first Star Coin.

```sh
build/linux/course/g3_course --rom "$rom" --play --route cloud-rails --frames 6037 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route cloud-rails-bonus --frames 5676 --window-height 720 --scale 4
for route in cloud-rails cloud-rails-bonus; do
  for scale in 1 4; do
    build/linux/course/g3_course_tests "--verify-$route" "$rom" --scale "$scale" --compact
  done
done
```

The four views contain 15 [rail lifts](../../src/ov012/tile_follower_platform.cpp). The [loader](course.cpp) reads speed, direction and rider activation. The [movement code](movement.cpp) samples the straight sections, curves, slopes and two [airborne transfers](../../src/ov010/tile_follower.cpp) at load time. [Collision](desert.cpp) and [drawing](models.cpp) read the same positions. The replays test these routes in the native player. Exact DS timing, off-route rail behavior and optional items still need comparison with the original.

### World 7-7 rail climb

Start with `--play --course 7-7`. Stand on the right side of the first wheel to roll it toward the low Star Coin. Cross the moving decks and land on the wide rail lift to start it. Stay on the lift as the camera turns left. Drop for the second Star Coin and jump back to the platforms. Climb past the checkpoint and jump left for the third. Ride the second wheel up the steep rail and jump right to the flag.

```sh
build/linux/course/g3_course --rom "$rom" --play --route sky-rails --frames 8499 --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-sky-rails "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-sky-rails "$rom" --scale 4 --compact
```

The replay clears the course with 28 coins, three Star Coins, three stomps and no deaths. A separate [checkpoint test](core_tests.cpp) stops moving after the second Star Coin. The camera leaves the player below the view. On retry the player keeps those two Star Coins and starts at the fifth of ten camera points.

The [path marker](../../src/ov010/path_scroll_marker.cpp) selects the initial or remembered camera position. The [camera code](movement.cpp) projects speed and acceleration once per bend using the fixed-point angle tables. As in [TileMapView](../../src/ov000/tile_map_view_ov000.cpp), an axis braking to zero keeps its last signed acceleration. The camera can reverse direction here, so the runtime retains the six lifts when the view passes them. Forward-only courses still retire lifts behind the camera.

The loader converts the connected straight and curved tiles into half-pixel samples once per room. The [four-arm wheels](../../src/ov096/kuruma_4.cpp) can reverse under a rider. The [wide platform](../../src/ov012/tile_follower_platform.cpp) advances two samples per tick after first contact. [Collision](desert.cpp) and [Vulkan drawing](models.cpp) use the same positions. Track endpoints stop at the last supported tile. Rail transitions, camera timing, enemy behavior and visual effects still need comparison with DS gameplay.

### World 7 Castle

Start with `--play --course 7-11`. Stay on the moving blocks above the spike floor. Watch the swinging spike balls and time your jumps between the burners. Use a wall jump to return from the last Star Coin, then press Up at the door. Jump as the boss dives and land on the cloud from above. After three hits, collect the key on the right.

```sh
build/linux/course/g3_course --rom "$rom" --play --route thunder-castle --frames 9514 --skip-unchanged
build/linux/course/g3_course_tests --verify-thunder-castle "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-thunder-castle "$rom" --scale 4 --compact
```

The replay takes the checkpoint, collects 11 regular coins and all three Star Coins, and clears without dying. Each [Snake Block](../../src/ov109/path_tile_chain.cpp) follows its own path. Only the ends move continuously. The interior updates two terrain cells per tile step. The [boss](../../src/ov017/thunder_jugem.cpp) uses fixed-point movement and nine animation clips sampled at load time. The boss throws two eggs after the first stomp. Move before release to change their horizontal speed. A [Spiny](../../src/ov042/togezo.cpp) can bounce off a wall, fall through a gap or land, bounce and start walking. Keep moving after the second stomp. The boss can be recovering while the Spiny is still dangerous.

The player and the renderer use the same 56 hand positions sampled from joint 5 at load time. Both releases occur on animation frame 55. The course test also checks a second input sequence where the first Spiny walks while the second egg is still in flight. The port limits this encounter to four live Spinies. Exact DS timing, enemy interactions, alternate attacks, camera movement and effects still need verification.

### World 7 tower

Use `--play --course 7-10` for the tower. Climb the right side of the entrance room and jump into the ceiling pipe on the left while holding Up. The first Star Coin is in a pocket on the right of the lower shaft. Drop between the sliding blocks to collect it, then ride them back up.

Press Up at the door above the moving stairs. Cross the checkpoint room and enter the second door. Pass the alternating spike gates from right to left, then double back above them for the second Star Coin. The third is on the left near the boss door. Wait for the walls to separate before jumping across to the door.

The boss and player share a sliding floor. The replay lands three stomps just as the boss starts to guard. The attack sequence differs from the two World 8 towers. At the last damage level the World 7 boss uses a short leap in place of the high jump.

```sh
build/linux/course/g3_course --rom "$rom" --play --route stone-tower --frames 6410
build/linux/course/g3_course_tests --verify-stone-tower "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-stone-tower "$rom" --scale 4 --compact
```

The replay collects five regular coins and all three Star Coins without a death. A separate test takes a shell hit in the arena and checks that the first Star Coin survives the checkpoint restart. Exact DS attack timing, camera movement and effects remain unverified.

### World 6-B swinging rods

Start with `--play --course 6-8`. Press Down on the vertical pipe to launch up the cliff. Jump into a rod to grab it, steer with the swing and press Jump again to release. You can ride a rail around its loop before jumping. The mushroom caps tilt under your weight. A second vertical pipe leads up to the checkpoint.

```sh
build/linux/course/g3_course --rom "$rom" --play --route swing-path --frames 3771
build/linux/course/g3_course_tests --verify-swing-path "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-swing-path "$rom" --scale 4 --compact
build/linux/course/g3_course --rom "$rom" --play --route swing-stars --frames 4631
build/linux/course/g3_course_tests --verify-swing-stars "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-swing-stars "$rom" --scale 4 --compact
```

Two hopping Paratroopas after the checkpoint initially face right even when approached from the left. The `swing-path` replay reaches the normal flag with 59 coins, four stomps and no deaths. It uses five [rods](../../src/ov097/pendulum_platform.cpp) and five [tilting mushrooms](../../src/ov090/seesaw_mushroom.cpp). The [movement code](movement.cpp) converts the tile rails into half-pixel steps at load time and uses fixed-point [line contact](../../src/main/line_rider.cpp) during play. Rods with the same length share geometry. The caps and stalks use the existing [Vulkan vertex shader](../shaders/actor.vert).

The [`swing-stars` replay](swing_stars.hpp) slides down a rod and swings left for the first Star Coin. Bounce off a Paratroopa for the second and take the launch pipe again. Build momentum on the last rod and jump into the high opening for the third. Back out to the left to reach the path below. The replay clears as Small Mario with 59 coins, five stomps and no deaths.

[Course tests](core_tests.cpp) check the rail joins, grip and release, checkpoint, restart and all three pickup times. Event-gated collectibles, flying blocks, enemy variants and the sloping edges of the caps still need work. Rail timing, climbing, contact and appearance need comparison with DS gameplay. The rendering checks compare incremental and full redraws within the native build.

### World 6-1 cliff ledges

Press Enter after collecting the World 5 Castle key or start with `--play --course 6-1`. Walk onto a narrow ledge to sidestep. Landing from a normal jump makes the player hang. Press Up to climb, Down to lower yourself or jump while standing for a short hop. Wall jump up the shaft by the checkpoint. At the stacked cannons, drop into the gap on the left and go underneath.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 6-1 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route cliff --frames 2302
build/linux/course/g3_course_tests --verify-cliff "$rom" --scale 4 --compact
build/linux/course/g3_course --rom "$rom" --play --headless --route cliff-run --frames 122545 --skip-unchanged
build/linux/course/g3_course_core_tests --benchmark-cliff "$rom"
```

| Replay | Form entering 6-1 | Course ticks | Total ticks | Coins at exit | Total Star Coins |
|---|---|---:|---:|---:|---:|
| `cliff` | Small | 2,302 | 2,302 | 10 | 0 |
| `cliff-run` | Super | 2,286 | 122,545 | 74 | 22 |

Both routes cross the checkpoint, stomp three enemies and finish with a 12,950 time bonus. The linked route preserves the six extra lives and 22 Star Coins earned through World 5. The routes use different inputs for the two player sizes.

The [movement code](movement.cpp) follows [SlotPlayer](../../src/ov010/slot_player.cpp) for ledge transitions and [ObjRotCannon](../../src/ov042/obj_rot_cannon.cpp) for the seven rotating towers. The loader resolves which barrel each support follows and samples the hanging collision offsets from joint 5. The [renderer](models.cpp) shares one texture bank between the two segment meshes and supplies yaw to the vertex shader. Collision uses fixed-point coordinates regardless of rendering scale.

Two [detours](cliff_routes.hpp) start from the regular entrance. Both cross the checkpoint and reach the normal flag without a death. Updates are numbered from zero.

| Replay | Action | Regular coins | Star Coins | Time bonus |
|---|---|---:|---:|---:|
| `cliff-hang` | Turn back in the air, hang under the last ledge and climb up | 10 | Third | 12,850 |
| `mini-cliff` | Take the upper ridge and cross the hidden room | 12 | None | 12,300 |

For the third Star Coin, the player's feet stay at the ledge while the body swings below it. The native pickup check follows [RefreshCollidersByAnimation](../../src/ov010/slot_player.cpp) and uses the sampled position of joint 5. It checks the coin even if the joint crosses a 128-pixel boundary ahead of the player's origin. The replay collects the coin on update 1,739.

The Mini replay supplies a Mini Mushroom in reserve and releases it on update 1,300. Bounce on a Bullet Bill to reach the ridge. Stop in the narrow recess and hold Right. Area 2 starts on update 1,978. Jump across the upper channel and hold Up during the jump into the ceiling pipe. The return to area 1 starts on update 2,427. For manual play use `--course 6-1 --mini-reserve` and press R to release the reserve.

```sh
build/linux/course/g3_course --rom "$rom" --play --route cliff-hang
build/linux/course/g3_course --rom "$rom" --play --route mini-cliff
build/linux/course/g3_course_tests --verify-cliff-hang "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-mini-cliff "$rom" --scale 4 --compact
```

The first two Star Coins, map-dependent encounters, Giant Mario interactions and frame-by-frame agreement with the DS still need verification.

### World 5 Castle Petey Piranha

Press Enter after 5-4 or start with `--play --course 5-10`. Take the [lower conveyor](#world-5-castle-conveyors), cross the ice and press Up at the double door. In area 2, wait for Petey to commit to the dive and run clear. Stomp him when he falls on his back. If he hits you on the way down he can recover without flipping over. After the second stomp, run under his hops. Pick up the key after it lands.

```sh
build/linux/course/g3_course --rom "$rom" --play --route petey --frames 5890
build/linux/course/g3_course_tests --verify-petey "$rom" --scale 4 --compact
build/linux/course/g3_course --rom "$rom" --play --headless --route petey-run --frames 120259 --skip-unchanged
build/linux/course/g3_course_core_tests --benchmark-petey "$rom"
```

| Replay | Start | Castle ticks | Total ticks | Coins | Star Coins |
|---|---|---:|---:|---:|---:|
| `petey` | Small at the castle | 5,890 | 5,890 | 21 | 1 |
| `petey-run` | World 1-1, Super on arrival | 5,908 | 120,259 | 59 | 22 |

Super Mario ducks to clear the low passage and reaches the door 18 ticks later. Both replays then use identical inputs. Each finishes with three boss stomps, a 20,150 point time bonus and no deaths. The linked replay retains six extra lives.

The [native encounter](petey.cpp) uses the [BossPackun](../../src/ov015/boss_packun.cpp) flight and dive tables, 90 damage threshold and three recovery windows. A stomp deals 30 damage, a ground pound 60 and a fireball 10. [KoopaJrDemo](../../src/ov040/koopa_jr_demo.cpp) supplies the trigger and wall sequence. The loader pairs the demo and boss events with the arena zone and key marker. [Models](models.cpp) reads the body and head tracks once from the ROM. Collision stays in fixed point even when the renderer skips a frame. Vulkan rotates the shared mesh for the current heading.

The tested path uses normal stomps. The room-local random stream, sloping contact surfaces, clip transitions, damage flashes and cutscenes can differ from DS play. The native camera keeps the ice visible in the original 4:3 view. Petey can extend above the top during flight. A separate [Mini Mushroom test](#mini-mario-castle-exits) opens World 7. Further power-up paths and a frame-by-frame DS comparison remain open.

### World 5 Castle conveyors

Start the castle separately with `--play --course 5-10`. Jump between the moving Piranha Plants. Under the springboard, follow the plant on the lower conveyor and jump as the passage opens. The checkpoint is just ahead on the ice. A normal stomp on a large Dry Bones briefly stops it and makes its head shake. Ground-pound it to make it collapse.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 5-10 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route ice-gate --frames 1750
build/linux/course/g3_course_tests --verify-ice-gate "$rom" --scale 4 --compact
python3 renderer/course/benchmark.py --player build/linux/course/g3_course --rom "$rom" \
    --route ice-gate --scale 1 --actor-vertices compact --terrain-threads 32 --near-mask on --skip-unchanged --runs 3
```

The standalone replay reaches the checkpoint at tick 1,112 and the door at tick 1,750 with 21 coins, the first Star Coin, ten stomps and no damage. All 1,750 ticks change the image. The `ice-gate` replay stops here. Use `petey` to continue through the door. The roulette block, remaining Star Coins and exact DS timing need further work.

The build extracts both belt speeds in each direction from [TileContact](../../src/ov000/tile_contact.cpp) and the landing speed adjustment from [SlotPlayer](../../src/ov010/slot_player.cpp). Movement is relative to the belt while grounded. Takeoff carries its velocity into the jump. The player, Dry Bones and plants share the same terrain lookup. [Karon](../../src/ov024/karon.cpp) supplies the two collider sizes and the head motion. The renderer reuses the walking and collapse poses for both sizes, scales each instance in the vertex shader and prepares the reachable rotations of joint 3 when loading the room.

### World 5-A pulsing mushrooms

Use `--play --course 5-5` for World 5-A. Watch the blue caps wobble before they change width. After the checkpoint, take the lower path to the first Star Coin. Turn back left and jump up to the snow-covered ledge. The low path near the flag leads to the third Star Coin.

For the second Star Coin, hit the lone brick over the next set of mushrooms from below. Jump onto the vine and hold Up to climb into the clouds. Hold Run to climb faster. Jump right to the spinning pad and launch. Glide down onto the P Switch, then jump left back to the pad. Launch again while the coins are bricks. Land on a high brick and jump for the Star Coin. Fall through the bottom of the room to return to the main course.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 5-5
build/linux/course/g3_course --rom "$rom" --play --route pulse-caps-stars --frames 3445
build/linux/course/g3_course_tests --verify-pulse-caps-stars "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-pulse-caps-stars "$rom" --scale 4 --compact
build/linux/course/g3_course --rom "$rom" --play --route pulse-caps --frames 1901
build/linux/course/g3_course_tests --verify-pulse-caps "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-pulse-caps "$rom" --scale 4 --compact
```

The cloud at the vine entrance uses the same moving surface as the five clouds in World 1-1. The [pulse-caps-stars replay](movement.cpp) takes 3,445 updates and reaches the normal flag with all three Star Coins, 22 ordinary coins, one stomp and no deaths. The shorter `pulse-caps` replay skips the bonus room and finishes in 1,901 updates with ten ordinary coins and Star Coins 1 and 3. Together they count as one verified course.

The [vine](../../src/ov010/content_object.cpp) grows one pixel per update. Each completed row changes one terrain tile. The [bonus entrance](../../src/ov010/slot_player.cpp) waits 60 updates, then carries the player up 95 pixels before restoring control. The port samples the grab and climb animations and uses a single waiting pose. The growing tip and its effects are incomplete. DS timing and pixel accuracy still need reference checks.

All 22 mushrooms use the [decomp's 348-tick cycle](../../src/ov090/pulsing_mushroom.cpp). The warning wobble changes only the visible width and thickness. During expansion and contraction the cap carries riders along the flat centre and angled edges. Both sizes and both starting phases share a fixed-point table. The [renderer](models.cpp) uploads each distinct mesh once and selects a pose for each visible cap.

### World 5-B ice fields

Use `--play --course 5-6` for World 5-B. Drop below the first Star Coin and jump back toward it. After the checkpoint, climb to the P Switch and run left while the bricks are coins. Collect the second Star Coin before the switch expires. The third is below the upper path. Backtrack to climb out, then wall kick up the narrow shaft and head right for the normal flag.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 5-6
build/linux/course/g3_course --rom "$rom" --play --route ice-fields --frames 3678
build/linux/course/g3_course_tests --verify-ice-fields "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-ice-fields "$rom" --scale 4 --compact
```

The [ice-fields replay](snail.cpp) clears in 3,678 updates with three Star Coins, 13 ordinary coins, seven stomps and no deaths. A shell hits another Koopa on update 1,540. The route also exercises three Snailicorns and a single-use P Switch. The switch changes 38 tiles for 540 updates. Collected coins stay gone when the switch expires.

The [pickup filter](course.hpp) records one bit per eight columns on each tile row. The simulation skips the detailed contact test when the player's feet are outside every possible pickup row. The filter costs 2 KiB per loaded room. Tile edits can add candidates immediately, and a removed coin can leave a harmless extra check.

For the red flag, wall jump up the shaft after the third Star Coin. Turn left over the roof and brake on the ice. Press R on the step above the tunnel and catch the Blue Shell. Run left, then hold Down while moving to slide through the bricks. Hold Left to enter the pipe. In the last room jump out of the recess and clear the dip before the flag. This exit opens World 5 Castle in slot `5-10`.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 5-6 --shell-reserve
build/linux/course/g3_course --rom "$rom" --play --route ice-shell
build/linux/course/g3_course_tests --verify-ice-shell "$rom" --scale 4 --compact
python3 renderer/course/benchmark.py --rom "$rom" --route ice-shell --runs 3
```

The [secret replay](shell_passage.hpp) follows the first 2,938 updates of `ice-fields`. Like [the Tower replay](#world-1-tower-hidden-passage), it starts with a practice reserve. Release it before update 3,192 (counting from zero) when using the exported button inputs. The clear takes 4,661 updates and retains all three Star Coins, with a 15,550-point time bonus. The Vulkan checks compare incremental and full redraws within the port. DS timing and pixel accuracy still need reference checks.

### World 5-C brick bridge

Use `--play --course 5-7` for World 5-C. Press Down on the first pipe. In the cave, watch for beetles dropping from the ceiling and Broozers punching through blocks. Beyond the checkpoint, step on the switch at the bottom of the slope. Wait for the brick bridge to finish, then cross it. Jump and hold Up under the pipe on the far side. The normal flag is back on the surface.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 5-7
build/linux/course/g3_course --rom "$rom" --play --route brick-run --frames 5120
build/linux/course/g3_course_tests --verify-brick-run "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-brick-run "$rom" --scale 4 --compact
```

The `brick-run` replay reaches the normal flag in 5,120 updates with five coins, one stomp, no Star Coins and no deaths. The [course loader](course.cpp) sorts 50 one-shot tile rectangles by flag. The [simulation](movement.cpp) writes the first rectangle on activation, then one every 30 updates. The 86 changed cells use the same collision, restart and Vulkan terrain updates as regular blocks. A second test leaves the switch early and verifies that the checkpoint restores the gap after a fall.

This route covers the main crossing. The upper vine route, Star Coin puzzles, Hammer Bros., flying block variants and some effects still need work. The beetle turns and room reveals need DS timing checks. Rendering checks compare the native full and incremental paths.

### World 5-4 moving mushrooms

The camera accelerates to 7/16 of a pixel per tick. Step onto a yellow cap and it starts sinking. Jump before it drops too far. Leave a cap and it returns to its original height. The checkpoint restarts the camera at the second path point.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 5-4 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route caps --frames 8848
build/linux/course/g3_course --rom "$rom" --play --headless --route caps-run --frames 114351 --skip-unchanged
build/linux/course/g3_course_tests --verify-caps "$rom" --scale 4 --compact
build/linux/course/g3_course_core_tests --benchmark-caps "$rom"
```

| Replay | Start | Ticks in 5-4 | Total ticks | Coins at finish | Total Star Coins |
|---|---|---:|---:|---:|---:|
| `caps` | Small at 5-4 | 8,848 | 8,848 | 12 | 1 |
| `caps-run` | World 1-1, Super on arrival | 8,847 | 114,351 | 36 | 21 |

Both runs trigger nine Bullet Bill launches, stomp six enemies in 5-4, collect the third Star Coin and finish without taking damage. The linked run uses the same controls after `manor-run` and finishes its time bonus one tick earlier. Both skip 389 unchanged frames in 5-4 when frame reuse is enabled. A resting shell shakes just before the Koopa wakes up.

Each of the three [Bullet Bill generators](../../src/ov042/killer_creator.cpp) counts down independently while the player is inside its rectangle. The first shot fires after 31 ticks inside. Later shots take 240 to 303 ticks. A missile aims at the centre of the current player form once, then travels straight left. Jumping over the second shot matters. Without the jump, Small Mario dies at tick 1,109 and Super Mario takes damage at tick 1,107. The native replay uses a room-local random stream, so later shot times can differ from a DS playthrough.

The build evaluates the [original tilt routine](../../src/ov042/killer.cpp) once for every visible age of the missile. The Vulkan vertex shader uses the resulting rotation to roll the shared mesh. The room reserves projectile storage on entry and loads no cannon models in a standalone 5-4 run.

The [loader](course.cpp) sorts 33 reversible mushroom platforms by position. The [simulation](movement.cpp) checks only those near the scrolling view. The build imports `AdvanceHeightToward` from [RideHeightMushroom](../../src/ov090/ride_height_mushroom.cpp). The player and Koopas use the same three collision surfaces. Only the player triggers motion. [Models](models.cpp) caches each distinct mesh and uses the existing Vulkan vertex shader to translate the cap and stretch its stem together.

The replay verifies the normal exit. The other two Star Coins, optional map encounters and every enemy behavior still need comparison with the original game. Flag-controlled and one-way mushrooms are outside this implementation.

### World 5 Ghost House

Start at the original entrance in cartridge slot 5-8. Run right and jump over the first Broozer. Double back up the stairs. Wait below the brick wall until the Broozer punches an opening, then jump through and climb toward the lift. Stand near the centre and face the Boo while the lift drops. At the top, jump around the right edge of the overhang to land on it. Turn away from the door to lure the Boo upward, then run left, stop at the door and press Up. Outside, jump up the steps to the normal flag.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 5-8 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route manor --frames 4945
build/linux/course/g3_course --rom "$rom" --play --route manor-secret --frames 5727
build/linux/course/g3_course_tests --verify-manor-secret "$rom" --scale 4 --compact
build/linux/course/g3_course --rom "$rom" --play --route manor-stars --frames 7801
build/linux/course/g3_course_tests --verify-manor-stars "$rom" --scale 4 --compact
build/linux/course/g3_course --rom "$rom" --play --headless --route manor-run --frames 105504 --skip-unchanged
build/linux/course/g3_course_tests --verify-manor "$rom" --scale 4 --compact
python3 renderer/course/benchmark.py --player build/linux/course/g3_course --rom "$rom" \
    --route manor --scale 1 --actor-vertices compact --terrain-threads 32 --near-mask on --skip-unchanged --runs 3
```

| Replay | Starting point | Ghost House updates | Total updates | Coins at finish | Stomps in 5-8 |
| --- | --- | ---: | ---: | ---: | ---: |
| `manor` | Small at 5-8 | 4,945 | 4,945 | 40 | 0 |
| `manor-run` | World 1-1, Super on arrival | 4,944 | 105,504 | 22 | 1 |
| `manor-secret` | Small at 5-8 | 5,727 | 5,727 | 22 | 2 |
| `manor-stars` | Small at 5-8 | 7,801 | 7,801 | 21 | 5 |

The two normal routes break 18 bricks, use one door and finish without a death. Each awards 100 flag points and a 15,350 time bonus. The linked player arrives with 84 coins and earns an extra life during the climb. The first 100,560 inputs match `glide-run`.

The [loader](course.cpp) reads eight Broozer spawns in the hall and six in the side room. The [simulation](movement.cpp) uses fixed-point steps and imports velocity and collider data from [Crasher](../../src/ov108/crasher.cpp). The attacking side samples three heights, edits each affected row once and pauses after a successful hit. The same tile edits drive collision, Vulkan terrain updates and restart recovery. The [renderer](models.cpp) prepares four clips from the cartridge when the level is loaded. Visible instances share the cached poses and supply their own position and facing.

**Secret exit from the main entrance**

The [secret route](manor_secret.hpp) follows `manor` for 1,111 ticks. Jump left from the stairs to the three blocks beside the wall. Reveal the hidden foothold, jump around its left edge and hit the higher hidden block. Climb the vine above the Broozer. Wait for it to clear two rows of bricks, then descend to the opening and walk right. Press Up at the door.

The alternate lift takes you past a passage on the right. Step off on the fast ascent, cross the pumpkin room and collect Star Coin 3. On the way back, hit the brick under the narrow shaft. Climb the second vine, jump up the ledges to the left and take the door to the secret flag. This clear awards 400 flag points and a 14,650 time bonus. The next destination is the World 5 cannon in slot 5-11.

The [course test](core_tests.cpp) also stays aboard the lift and clears without the detour in 4,903 ticks. It restarts at the front entrance before testing both vines. These checks cover native gameplay. Timing against the DS remains unverified.

**All three Star Coins**

The `manor-stars` replay starts at the same front entrance. Wait above the charging Broozer until it breaks both columns below. Drop behind it, follow it down the steps and stomp it three times. Wall jump up the narrow shaft on the right to collect Star Coin 1 at tick 1,313. Drop back down and jump up the steps to the left.

Take the door on the left above the sloping staircase. Jump toward the right stack of bricks, then wall jump left and back to the right for Star Coin 2 at tick 2,421. Fall down the centre before the six Broozers close in. Return through the same door.

After 3,262 updates the inputs rejoin `manor-secret` on the three blocks under the hidden foothold. Star Coin 3 is collected at tick 6,079. The replay finishes with four door crossings, 400 flag points, a 13,000 time bonus and zero deaths. The [cartridge test](core_tests.cpp) checks each pickup, the active room and the destination at the clear.

### World 5 Ghost House lifts

The alternate route starts at the standing entrance in the second area of cartridge slot 5-8. Stay near the centre while the lift tilts and drops. Let it catch you, jump left onto the upper landing, stop at the door and press Up. Outside, run right to the secret flag.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 5-8-2 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route shaft --frames 2786
build/linux/course/g3_course_tests --verify-shaft "$rom" --scale 1 --compact
python3 renderer/course/benchmark.py --player build/linux/course/g3_course --rom "$rom" \
    --route shaft --scale 1 --actor-vertices compact --terrain-threads 32 --near-mask on --skip-unchanged --runs 3
```

The `shaft` replay finishes with 15 coins, one door transfer, 400 flag points and a 17,750 time bonus. It starts inside the alternate shaft and does not add a second clear to the coverage count.

The [build script](port.py) extracts the sequence and movement handlers from [SavageLift](../../src/ov118/savage_lift.cpp). After boarding, the motion depends only on elapsed updates. The [compile-time adapter](lift_script.hpp) evaluates it once and stores a four-byte movement record per update. Both shafts use the same table. Their starting heights come from the area objects.

The collision line sits eight pixels above the model pivot. [Player movement](movement.cpp) follows the displacement of the line's left endpoint during the tilt. The fast drop releases vertical carry so the player falls independently. The [renderer](models.cpp) uses one resident mesh for all three lift sections and the same fixed-point rotation as the collision line. The [CPU tests](core_tests.cpp) check the entire 1,965-update trip in an empty shaft, then use the cartridge to check the Star Coin room round trip, both outdoor views and the secret flag replay.

### World 5 Tower

The cartridge course number is **5-9**. Start there or press Enter after 5-2. Defeat Bowser Jr. to continue to 5-3.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 5-9
build/linux/course/g3_course --rom "$rom" --play --route tower5 --frames 6627 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --headless --route tower5-run --frames 98231 --skip-unchanged
build/linux/course/g3_course_tests --verify-tower5 "$rom" --scale 4 --compact
```

Ride the central lift, using the side ledges to clear the iron balls. Cross to the right before the long divider reaches the lift. At the top, jump back to the door and press Up. The replay stomps Bowser Jr. on his first approach and ground pounds the next.

| Replay | Input ticks | Start | After the fight |
|---|---:|---|---|
| `tower5` | 6,627 | World 5 Tower | Small, 12 coins, 1 Star Coin |
| `tower5-run` | 98,231 | World 1-1 | Super, 71 coins, 19 Star Coins |

The [lift](../../src/ov088/rider_started_quad.cpp) starts when a rider lands and climbs half a pixel per update. Its collision line stops at y = 288. The [camera](../../src/ov010/path_scroll_marker.cpp) follows nine course points at changing rates. The simulation keeps both positions in fixed point and uses the same line for player, Dry Bones and iron ball contacts. The course reader includes eight iron balls in the launch channels beyond the view edges. It sorts them by height once, then activates them as the camera ascends. The Vulkan actor pass reuses the existing models.

Both benchmark replays collect the middle Star Coin. The [coverage tests](core_tests.cpp) also clear the Tower with all three Star Coins as Small and Super Mario. For the first, run right and coast through it before returning to the left. For the third, tap jump as you leave the short central platform. Pass over the iron balls and land below the right ledge. The tests check the pickup tick for each form and keep all three coins through the boss door. A retry test checks the camera, lift and hazard reset after the first iron ball hits the player. Exact collision timing and boss presentation still need comparison with the original game.

### World 5-3 ice hills

Start in 5-3 or press Enter after beating Bowser Jr. in the Tower. Hold Down on the first slope to slide through enemies. Release Down before the climb. Keep enough speed to crouch and coast through the low tunnel past the checkpoint. Stomping a Snailicorn sends it skidding. A side hit costs a power-up or a life.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 5-3
build/linux/course/g3_course --rom "$rom" --play --route glide --frames 2312 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --headless --route glide-run --frames 100560 --skip-unchanged
build/linux/course/g3_course_tests --verify-glide "$rom" --scale 4 --compact
```

| Replay | Input ticks | Start | Finish |
|---|---:|---|---|
| `glide` | 2,312 | World 5-3 | Small, 7 coins, 1 Star Coin |
| `glide-run` | 100,560 | World 1-1 | Super, 84 coins, 20 Star Coins |

The linked route retains Super Mario from the Tower. His taller collision box changes the timing of the last four jumps, so the two replays use different inputs after the tunnel. Both follow the lower passage to the normal flag.

[Snailicorn movement](snail.cpp) uses the [Donketu](../../src/ov036/donketu.cpp) facing, acceleration and contact tables. The CPU advances nearby enemies in fixed point. The renderer builds the three animation clips once from the cartridge and supplies the current pose and yaw to the existing Vulkan actor pass.

The [mini-glide replay](mini_detours.hpp) starts at the course entrance with a Mini Mushroom in reserve. Brake in midair at the first Star Coin, fall down the left shaft and release the reserve. Jump onto the small pipe and press Down. Cross the lower channel to the right, jump back to the upper shelf and hold Up to take the ceiling pipe. This bypasses the checkpoint. After the low tunnel, wall jump left above the ice to reach the third Star Coin.

| Event | Zero-based update |
|---|---:|
| Take the first Star Coin | 730 |
| Release the reserve | 920 |
| Enter area 2 | 1,318 |
| Return to area 1 | 1,932 |
| Take the third Star Coin | 2,819 |
| Finish as Mini with nine regular coins, five stomps and no deaths | 3,810 |

```sh
build/linux/course/g3_course --rom "$rom" --play --route mini-glide
build/linux/course/g3_course --rom "$rom" --play --course 5-3 --mini-reserve
build/linux/course/g3_course_tests --verify-mini-glide "$rom" --scale 4 --compact
```

Press R to release the reserve in manual play. The second Star Coin, snow effects and exact DS timing still need verification. The Vulkan checks compare partial updates with full native redraws. They cannot establish DS pixel accuracy.

### World 5-2 ice cave

Press Enter after clearing 5-1 or start in 5-2. Walk right into the entrance pipe. Ice changes how quickly Mario starts, turns and stops. After the checkpoint, build up speed before holding Down to coast under the low bricks. Keep crouching until the overhead beetle passes. At the far right, jump into the ceiling pipe while holding Up.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 5-2
build/linux/course/g3_course --rom "$rom" --play --route frost --frames 3095 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --headless --route frost-run --frames 91604 --skip-unchanged
build/linux/course/g3_course_tests --verify-frost "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-frost "$rom" --scale 4 --compact
```

The [native simulation](movement.cpp) advances [Spiky Beetles](../../src/ov068/toge_met_body.cpp) by a quarter pixel per tick. On this cave's rectangular tile edges, their 14-pixel path spans at most one corner. Two straight segments give the midpoint and tangent for the collision box. The [Vulkan actor shader](../shaders/actor.vert) applies the same turn to a resident mesh. The [table extractor](port.py) reads crouching probes from [SlotPlayer](../../src/ov010/slot_player.cpp).

Both replays cross the checkpoint and take the normal flag with two stomps, zero deaths and a 17,550-point time bonus. The controller tests also miss a jump on purpose and check the restart in the cave.

| Replay | Ticks | Start | At the flag |
| --- | ---: | --- | --- |
| `frost` | 3,095 | World 5-2 | Small, 2 coins |
| `frost-run` | 91,604 | World 1-1 | Super, 56 coins, 18 Star Coins |

These two replays cover the normal flag, which leads to the Tower.

### World 5-2 secret exit

Start in Small form. Hold Up as you jump into the ceiling pipe before the checkpoint. In the bonus room, run right, jump the gaps and wall jump from the far wall for Star Coin 2. Take the floor pipe back to the cave. Run left across the checkpoint. Land on the springboard and press Jump as it compresses to reach Star Coin 3.

Run right, coast under the low bricks and wait against the next step until the beetle moves away. Jump onto the step, turn left and jump back to the upper ledge. Hold Up on the next jump to enter the ceiling pipe. The red flag opens 5-3. Press Enter after the clear to continue there.

```sh
build/linux/course/g3_course --rom "$rom" --play --route frost-secret --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-frost-secret "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-frost-secret "$rom" --scale 4 --compact
python3 renderer/course/benchmark.py --rom "$rom" --player build/linux/course/g3_course --route frost-secret --runs 3
```

The [3,926-update replay](frost_secret.hpp) starts at the ordinary entrance. It finishes with four pipe transfers, two ordinary coins, Star Coins 2 and 3, 800 flag points and a 17,150-point time bonus. The [checkpoint test](core_tests.cpp) misses the jump after the springboard and checks that only Star Coin 2 survives the retry.

The Vulkan comparisons use full native redraws as the reference. The [springboard](#carrying-a-springboard) can also be picked up from either side. Star Coin 1, hidden blocks and exact DS timing in 5-2 still need verification.

### World 4-1 Dorrie

Use `--play --course 4-1` to enter the swamp. Jump onto Dorrie just after the checkpoint to start the crossing. A ground pound on Dorrie gives a five-second speed boost. Avoid the poison even when powered up. The normal flag replay collects all three Star Coins in 3,794 updates.

```sh
build/linux/course/g3_course --rom "$rom" --play --route swamp-ride --frames 3794
build/linux/course/g3_course_tests --verify-swamp-ride "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-swamp-ride "$rom" --scale 4 --compact
```

The [course loader](course.cpp) reads the 85 path points and the three hanging thread lengths. [Movement](movement.cpp) follows [Dossy's speed and animation states](../../src/ov047/dossy.cpp) in fixed point. The [model loader](models.cpp) samples the head joint at load time so contact and rider movement work without GPU readback. Yaw and position change independently of the cached poses.

The [replay checks](core_tests.cpp) cover boost expiry, the path stop and a separate fall into the poison followed by a checkpoint retry. Animation blending, head and neck contact, poison effects and timing still need comparison with DS gameplay.

### World 4-1 secret exit

Ride Dorrie past the second Star Coin. Run along her neck and jump onto the row of five blocks. Jump straight up between the two coins above the bricks to reveal a vine. Step left and jump back toward the vine. Hold Up as you descend to grab it. Climb high enough to move right onto the ledge. Jump under the ceiling pipe with Up held, then cross the two steps to the red flag.

```sh
build/linux/course/g3_course --rom "$rom" --play --route swamp-secret --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-swamp-secret "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-swamp-secret "$rom" --scale 4 --compact
python3 renderer/course/benchmark.py --rom "$rom" --player build/linux/course/g3_course --route swamp-secret --runs 3
```

The [3,193-update replay](swamp_secret.hpp) starts as Small Mario at the ordinary entrance. It collects the first two Star Coins, six ordinary coins and 800 flag points. The time bonus adds 12,200 points. The red flag opens the World 4 Tower (slot `4-9`). Press Enter after the clear to continue there.

The [loader](course.cpp) checks the tile IDs already recorded while expanding the terrain. The [model cache](models.cpp) prepares the climbing poses before play. In 4-1, striking the hidden block activates the [vine movement](movement.cpp). The [restart test](core_tests.cpp) checks that the vine disappears and the hidden block returns. The Vulkan checks compare with full native redraws. A DS timing and image comparison for this route is still pending.

### World 4-2 seesaw mushrooms

Use `--play --course 4-2` to play from the start. The mushrooms tilt toward the side you stand on. Beyond the red ring, hit the vine brick from below and hold Up to climb into the clouds. Hit the second vine brick in the upper room to reach the last Star Coin. Return through the pipe on the right.

```sh
build/linux/course/g3_course --rom "$rom" --play --route cloud-climb --frames 3450
build/linux/course/g3_course_tests --verify-cloud-climb "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-cloud-climb "$rom" --scale 4 --compact
```

The replay crosses all four [seesaw mushroom](../../src/ov090/seesaw_mushroom.cpp) sizes, takes both vines and reaches the flag with all three Star Coins and 29 regular coins in 3,450 updates. The [core tests](core_tests.cpp) also check recovery at the checkpoint and reset of both rooms.

[CloudPlatform](../../src/ov060/cloud_platform.cpp) uses different heights for collision and drawing. The native simulation updates only the points underfoot and those still recovering. [Vulkan](../shaders/actor.vert) uses the same quadratic strip as snow, scaled to sixteen pixels per span. The [model cache](models.cpp) combines adjacent flat spans and skips the rod and hub assets used by World 6-B.

The clear covers one path. Flying random blocks and scrolling cloud decorations are still missing. Mushroom contacts, timing and appearance need a direct comparison with DS gameplay.

### World 4-3 morays

Use `--play --course 4-3` for manual play. Press Down on the first pipe and tap Jump to swim. After the checkpoint, hit the blue ceiling switch from below to stop six currents. Enter the pipe below the row of coins before the switch resets. The bonus room has a separate current. Swim around the left side of the blocks to reach the third Star Coin, then press Up under the entrance pipe to return.

```sh
build/linux/course/g3_course --rom "$rom" --play --route eel-crossing --frames 9034
build/linux/course/g3_course_tests --verify-eel-crossing "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-eel-crossing "$rom" --scale 4 --compact
```

The replay reaches the flag with all three Star Coins, 26 regular coins and no deaths. The [core tests](core_tests.cpp) check the five giant [morays](../../src/ov079/moray.cpp), four pipe transfers and a separate checkpoint retry. The camera resumes from the saved path point on retry and from the exit pipe after the bonus room.

The [native collision code](moray.cpp) mirrors the player position into the same sampled skeleton used for World 8-3. The giants in this course swim left at constant speed. Their meshes reuse the existing Vulkan animation frames. At load time the player checks placements across every linked room. This course needs the giant, idle and two lunge animations. Leaving out the unused 80-frame swimming clip reduces the standalone course from 153,589 to 135,989 actor vertices before Vulkan packing. World 8-3 still uses all five clips. The replay verifies one route. Enemy activation, camera timing and appearance still need comparison with DS gameplay.

### World 4-4 Wigglers

For the optional pipe room, use `--play --course 4-4 --mini-reserve`. Press **R** just before collecting the third Star Coin. Bounce on the Wiggler and stop above the tiny pipe. After shrinking, hold Down. Descend the maze on the left, run along the bottom and jump between the pipes. At the far right, jump while holding Up under the ceiling pipe. The controller test returns with 32 regular coins and all three Star Coins.

Use `--play --course 4-4` for manual play. Drop into the passage below the first Star Coin and bounce off the Wiggler to collect it. At the checkpoint, hit the vine brick from below. Climb into the upper passage and hit the hidden block just left of the brick to grow the second vine. Wall jump out of the pit at the third Star Coin, then hold Right at the horizontal pipe.

```sh
build/linux/course/g3_course --rom "$rom" --play --route wiggler-trail --frames 2944
build/linux/course/g3_course_tests --verify-wiggler-trail "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-wiggler-trail "$rom" --scale 4 --compact
```

The replay reaches the flag with all three Star Coins, 21 regular coins, 15 stomps and no deaths. The [core tests](core_tests.cpp) also miss a wall jump on purpose and check that the retry restores the two vine blocks and keeps the first Star Coin.

The [native Wiggler](wiggler.cpp) follows the segment spacing, collider and speed tables in [overlay 33](../../src/ov033/wiggler.cpp). Collision and drawing read the same position history. The four body models share a texture bank and select cached poses with a three-update delay between segments.

The clear covers one route. Separate tests check the Mini pipe contacts. The full bonus room route, roulette block and some attack reactions need more work. Movement, timing and appearance still need comparison with DS gameplay.

### World 4-5 Bob-ombs and drawbridges

For all three Star Coins, start at the regular entrance with `--play --route bomb-stars`. This controller replay starts in Small form with an empty reserve. It clears in 6,128 updates with five stomps, four pipe transfers, one regular coin and no deaths.

1. Drop a lit Bob-omb to the left of the first Star Coin. Jump above the blast, run through the opening and retrace your steps.
2. Carry the next Bob-omb across the bridge. Jump and throw it backward just before the fuse expires. The blast opens the ceiling and knocks the Bob-omb above it away. Ride the rising bridge and jump through the opening.
3. Cross the bridges past the ceiling Spinies. The replay rejoins `bomb-passage` under the last ceiling pipe.

```sh
build/linux/course/g3_course --rom "$rom" --play --route bomb-stars --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-bomb-stars "$rom" --scale 4 --compact
python3 renderer/course/benchmark.py --rom "$rom" --route bomb-stars --compare-redraw --runs 3
```

[Blast contacts](bob_omb.cpp) use the 18-pixel half extent from [ResolveExplosionContact](../../src/ov042/bombhei.cpp) and the 8-pixel Bob-omb collider. The contact check runs after movement when a blast is active and another Bob-omb is present. [ReactToEnemyContact](../../src/ov000/reactive_object.cpp) supplies the launch velocity. Vulkan rotates a cached side pose around the six-pixel pivot while the body faces the camera. The falling pose uses fixed limbs. Reactions of other enemy types and chain scoring remain incomplete.

For the third Star Coin, use `--play --route bomb-passage`. Stop on the bridge below the last ceiling pipe. Catch a falling Bob-omb and set it on the bricks above the floor pipe. Jump away from the blast. When the bridge opens, drop through and hold Down. In the side room, drop a second Bob-omb beside the left wall of the brick enclosure. Jump clear and use the opening to reach the Star Coin. Leave through the ceiling pipe on the right.

This replay starts in Small form and clears with four pipe transfers, four stomps, one regular coin and no deaths in 5,071 updates. It skips the first two Star Coins.

```sh
build/linux/course/g3_course --rom "$rom" --play --route bomb-passage --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-bomb-passage "$rom" --scale 4 --compact
```

Use `--play --course 4-5` to start outside the cave. Hold Right to enter the pipe. Stomp the Bob-omb coming out of the first ceiling pipe, hold Run to pick it up and stop next to the breakable wall. Release Run while standing still, then get clear before the fuse runs out. Past the checkpoint, cross the six drawbridges and take the right-facing passage back to the flag.

```sh
build/linux/course/g3_course --rom "$rom" --play --route bomb-bridges --frames 3095
build/linux/course/g3_course_tests --verify-bomb-bridges "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-bomb-bridges "$rom" --scale 4 --compact
```

The replay clears the normal exit in 3,095 updates with two stomps, one coin and no deaths. The [course test](core_tests.cpp) also checks the blast damage sequence, a fuse expiring in the player's hands, and a missed jump that restarts at the checkpoint.

[Bob-ombs and ceiling Spinies](bob_omb.cpp) use movement tables from [Bombhei](../../src/ov042/bombhei.cpp), [Togezo](../../src/ov042/togezo.cpp) and the [pipe creator](../../src/ov022/goomba_or_bombhei_creator.cpp). The renderer caches the walking, carrying and lit poses when the level loads. Each [drawbridge](drawbridge.cpp) uses the same precomputed angle cycle for collision and drawing. Vulkan rotates and mirrors the two leaves from a single textured mesh.

The shorter `bomb-bridges` replay skips the bonus room and Star Coins. The blast uses an animated flame while the particle effects and fuse warning remain unfinished. Enemy interactions, throwing, bridge collisions and timing still need comparison with DS gameplay.

### World 4-6 deep swamp

Use `--play --course 4-6` to start at the swamp. Jump onto Dorrie to start moving. Ground-pound her back to double the target speed for five seconds. Jump onto the ledge for the first Star Coin. Kick the shell left into the other Koopa, then jump over the shell as it comes back. Wait for Dorrie to catch up. Leave her back before the deep dive and cross the low passage on foot. After the checkpoint, use the P Switch near the second Star Coin. Jump onto the ledge above the two crossing Paratroopas, then drop back onto Dorrie. Hit the red ceiling switch and jump onto the two temporary blocks at the mouth of the bonus pipe. Hold Right to enter. Collect the third Star Coin and press Down on the return pipe.

```sh
build/linux/course/g3_course --rom "$rom" --play --route deep-swamp --frames 7014
build/linux/course/g3_course_tests --verify-deep-swamp "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-deep-swamp "$rom" --scale 4 --compact
```

The replay collects three Star Coins and 27 regular coins, stomps four enemies and reaches the normal flag without a death. The shell knocks out the other Koopa on update 1,580. The [course tests](core_tests.cpp) also check a death during the dive and a checkpoint retry. [Dossy](../../src/ov047/dossy.cpp) uses a larger model here than in World 4-1. The native player reads its scale from the same table for drawing and collision. It shares the 46-point path between the initial ride and the checkpoint start at index 31. [Waypoint flags](../../src/ov010/path_progress_tracker.cpp) control head height independently of the speed boost.

The CPU tests also ride past the bonus pipe, jump as the lower Paratroopa approaches and cross to the far bank. That route collects two Star Coins and uses just the exit pipe. Map-dependent flying blocks, particle effects, exact animation blending and timing against a DS remain unverified.

### World 4-A vines and wheels

Use `--play --course 4-7` to play World 4-A. Jump into a vine to grab it. Press Left and Right in time with the swing to gain height, then press Jump again to release. The four decks on each wheel stay level as your weight turns the hub. Jump off before the deck rolls into the poison.

For all three Star Coins, collect the first beyond the checkpoint. Swing high to enter the right-facing passage above the wheels. Jump on the P Switch to turn the bricks into coins and drop into the enclosure for the second Star Coin. After returning to the swamp, press Down on the lowest pipe in the last staircase of pipes. Wall jump for the third Star Coin and hold Up while jumping into the return pipe. Both bonus rooms are optional.

```sh
build/linux/course/g3_course --rom "$rom" --play --route vine-wheels --frames 4159
build/linux/course/g3_course_tests --verify-vine-wheels "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-vine-wheels "$rom" --scale 4 --compact
```

The replay clears the normal flag with 34 coins, three Star Coins, five stomps and no deaths. The [CPU tests](core_tests.cpp) cover the shorter outdoor route, wheel obstruction and a checkpoint retry. [WTuta](../../src/ov096/w_tuta.cpp) uses the same [pendulum physics](../../src/ov107/pendulum_chain.cpp) as the swinging rope. Each vine tracks its own angles. The renderer splits the visible curve at the two end textures and bends cached strips on the GPU. [Kuruma4](../../src/ov096/kuruma_4.cpp) shares the horizontal deck mesh with the river wheels. The port covers the ungated, freely rolling wheels in this course. Map-dependent enemies and flying blocks, splash effects, original DS timing and visual parity remain unverified.

### World 4 Ghost House

Start with `--play --course 4-8`. Land on the red and yellow platforms to turn through the walls. Turn away from the Balloon Boos to draw them out of the way. Use the P Switch to open the side pipe, climb on the right and press the red switch on the left to cross to the high door.

In the next room, press the red switch at the bottom left. Wall-jump between the red blocks for the second Star Coin. Drop down the far left side, press the switch again and enter the pipe from the right. Climb past the blocks on the left to reach the normal exit.

```sh
build/linux/course/g3_course --rom "$rom" --play --route turntable-house --frames 5488 --skip-unchanged
build/linux/course/g3_course_tests --verify-turntable-house "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-turntable-house "$rom" --scale 4 --compact
```

The replay finishes with 15 coins, the second Star Coin and no deaths. The [turntables](../../src/ov118/w_turntable.cpp) share five arm poses. Vulkan rotates each platform using the current heading. The CPU samples the [Balloon Boo](../../src/ov071/balloon_teresa.cpp) joint heights at load time so headless replays can check collisions without rendering. The [three-coin route](#world-4-ghost-house-three-star-coins) visits the optional room and collects Star Coin 1. Exact DS timing remains unverified.

#### Lower door round trip

Stay on the ground as you pass under the first group of platforms. Press Up at the door at the bottom. In the side room, walk right, turn around, and press Up at the same door. Back in the hall, jump twice to get up to the first turntable. The `ghost-return` replay follows the regular route from there. It passes through four doors and two pipes, gets the second Star Coin and clears the normal exit in 6,244 input updates.

The [`ghost-switch` replay](door_detours.hpp) takes the same door. Run right, jump onto the switch on the pedestal, then drop down the left side. Hit the second of four [hanging blocks](../../src/ov098/hanging_strip_block.cpp) from below. The Super Star bounces off the right wall and returns after the blocks retract. Catch it and go back through the door. Invincibility carries into the hall. The other three blocks offer a Super Mushroom or Fire Flower depending on your form.

The single-use switch drives event 11 for 540 updates. The native player computes [strip length](../../src/ov010/hanging_strip.cpp) in fixed point and stretches one two-pixel-wide quad per visible strip. The block and its collider share the same endpoint. The tests cover a second run to collect a Mushroom after restarting. Sideways strip motion, exact DS timing and the original 3D block appearance still need comparison. Neither detour collects the first Star Coin.

```sh
build/linux/course/g3_course --rom "$rom" --play --route ghost-return --window-height 720
build/linux/course/g3_course_tests --verify-ghost-return "$rom" --scale 4 --compact
build/linux/course/g3_course --rom "$rom" --play --route ghost-switch --window-height 720
build/linux/course/g3_course_tests --verify-ghost-switch "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-ghost-switch "$rom" --scale 4 --compact
```

### World 4 Ghost House secret exit

Start in Mini form. Ride the three turntables and turn away from the Balloon Boos to draw them out of the way. Hit the P Switch and enter the pipe from the right. Wall jump up the right wall and cross left to the red switch. Use the high door on the right.

In the second room, press the red switch at the bottom left. Wall jump up the red blocks and jump for Star Coin 2. Drop down the left edge and press the switch again. Run right and jump from the row of red blocks. Kick off the right wall, then the left wall, to land on the upper ledge. Jump up the narrow shaft on the right and wall jump left through the gap. Climb the next shaft, collect Star Coin 3 and enter the door below it. The red flag opens the World 4 cannon (slot `4-11`).

```sh
build/linux/course/g3_course --rom "$rom" --play --route mini-haunt --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-mini-haunt "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-mini-haunt "$rom" --scale 4 --compact
build/linux/course/g3_course_selector_tests "$rom"
python3 renderer/course/benchmark.py --rom "$rom" --player build/linux/course/g3_course --route mini-haunt --runs 3
```

The [practice replay](mini_haunt.hpp) starts at the entrance with Mini Mario and fresh counters. It clears in 5,475 updates with seven ordinary coins, two Star Coins, no deaths and a 1-Up at the flag. The time bonus adds 15,150 points.

For manual play, use `--play --course 4-8 --progress path/to/save.g3progress` with a save that carries Mini form. The [progress test](selector_tests.cpp) earns Mini form in 1-4, selects 4-8 directly and reloads the cannon with all four Star Coins from the two courses. This skips the map travel between 1-4 and 4-8. The Vulkan checks compare incremental frames with full native redraws.

### World 4 Ghost House three Star Coins

The [`ghost-stars` replay](mini_haunt.hpp) starts as Small Mario with a Mini Mushroom in reserve. For manual practice, start with `--play --course 4-8 --mini-reserve` and a fresh progress file.

1. Enter the lower door and press the switch. Jump under the leftmost hanging block and catch its Super Mushroom. Return through the same door.
2. Ride the first turntable and climb the platforms. Break a brick above the left platform, then jump through the opening. Cross the gap to the right and jump from the high ledge for the first Star Coin.
3. Double back and press R to release the Mini Mushroom as you approach the gap. Wait for it on the platform below. Drop down the right side and jump left onto the next turntable.
4. Follow the [Mini route](#world-4-ghost-house-secret-exit) to the remaining two Star Coins and the red flag.

The replay uses the reserve before update 2,291. `--print-inputs` contains the button masks alone. The built-in replay supplies the reserve and its release automatically. The [progress test](selector_tests.cpp) checks all three pickups, the 1-Up, the secret exit and the reload into cannon slot 4-11. The clear takes 7,560 updates with 15 regular coins, zero deaths and 13,500 time-bonus points.

```sh
build/linux/course/g3_course --rom "$rom" --play --route ghost-stars --window-height 720
build/linux/course/g3_course_tests --verify-ghost-stars "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-ghost-stars "$rom" --scale 4 --compact
python3 renderer/course/benchmark.py --rom "$rom" --player build/linux/course/g3_course --route ghost-stars --runs 3
```

### World 4 Tower

Start with `--play --course 4-9`. Wall-jump up the gap between the moving stones and take the door on the right. Hold Up while descending to catch the net. Climb inside a small square frame, release Run and press it again to turn to the far side. The first Star Coin is on the left, beyond the moving stone. Turn back on the left frame above the sparks and climb past the spiked blocks. At the top, enter the right door and stomp Bowser Jr. three times.

```sh
build/linux/course/g3_course --rom "$rom" --play --route frame-tower --frames 3867 --skip-unchanged
build/linux/course/g3_course_tests --verify-frame-tower "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-frame-tower "$rom" --scale 4 --compact
```

The replay clears with nine coins, the first Star Coin and no deaths. [KaitenWaku](../../src/ov100/kaiten_waku.cpp) turns a small frame in 22 updates. Vulkan reuses the frame mesh and its stationary backing. The shaft has 67 placed coins. Each keeps its original pickup index when sorted by row so the player probes and renderer can skip distant floors. The other two Star Coins, red ring challenge and exact DS timing remain unverified.

### World 4 Castle

Start with `--play --course 4-10`. Run under the Thwomps after they rise. Cross the swinging platforms over lava and press Up at the far door. Step on the switch in the middle of the boss room to activate the two mushroom lifts. Jump above Mega Goomba and press Down to ground pound. Ordinary jumps bounce off. After three ground pounds, take the key on the right.

```sh
build/linux/course/g3_course --rom "$rom" --play --route swing-castle --frames 5189 --skip-unchanged
build/linux/course/g3_course_tests --verify-swing-castle "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-swing-castle "$rom" --scale 4 --compact
```

The replay reaches the checkpoint, collects nine coins and clears without dying. The [swinging platforms](../../src/ov088/swing.cpp) use the same angle for collision and rendering. The port samples [Kuribo](../../src/ov014/kuribo.cpp) joint 6 once per walk and carry pose at load time so the headless simulation can run independently of drawing. The three Star Coins, alternate attacks, camera, effects and exact DS timing remain unverified.

### World 5-1 snow

Press Enter after the World 3 Castle key and time bonus or start at 5-1. The normal path follows [ComputeNextWorldIndex](../../src/ov008/world_map_scene.cpp). For World 4, finish [World 2 Castle in Mini form](#mini-mario-castle-exits).

```sh
build/linux/course/g3_course --rom "$rom" --play --course 5-1
build/linux/course/g3_course --rom "$rom" --play --route snow --frames 2073 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --headless --route snow-run --frames 88509 --skip-unchanged
build/linux/course/g3_course_tests --verify-snow "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-snow "$rom" --scale 4 --compact
```

| Replay | Ticks | Start | At the flag after scoring |
| --- | ---: | --- | --- |
| `snow` | 2,073 | World 5-1 | Small, 10 coins |
| `snow-run` | 88,509 | World 1-1 | Super, 53 coins, 18 Star Coins |

Both replays cross the checkpoint, stomp eight enemies and reach the flag with zero deaths and an 18,200-point time bonus. In manual play, watch the branches sway before the snow falls. If buried, tap jump or alternate directions to escape faster. Super Mario sinks deeper into soft snow.

[Snow physics](snow.cpp) tracks separate collision and visible heights from [SinkingSurface](../../src/ov116/sinking_surface.cpp). One bit per displaced column keeps the update loop local while the trail recovers. The [model cache](models.cpp) combines flat sections into strips. The [Vulkan vertex shader](../shaders/actor.vert) evaluates four subdivisions per bent span from three fixed-point heights. Collision stays independent of rendering. Snow Spikes use joint tracks sampled at load time to position their snowballs.

Hit the [winged question block](../../src/ov054/flying_block.cpp) from below to release a coin. Hit the bottom of the [growing block](../../src/ov111/growing_block.cpp) to extend it by one tile. It can grow three times and shrinks after a 256-update hold. The replays cross three drifts and jump from the growing block to the next ledge. Separate controller tests exercise both blocks from underneath.

The native route starts from the [initial World 5 map](../../src/ov008/world_map_scene.cpp). The Hammer Bro. and random flying block start at nodes 10 and 5, away from 5-1 at node 1. The two Hammer Bro. rows in the [course table](../../src/main/course_table.cpp) are alternatives for the entrance and checkpoint. A test places the visitor at this node and checks both starts. Moving map visitors between levels, random block rewards, some projectile interactions and exact DS timing remain open. The renderer tests compare incremental and full native redraws. They cannot establish pixel identity with DS hardware.

### World 3 Castle Cheepskipper

Jump across the water from the end of the first platform. Jump again to clear the steps and approach the bridge. Watch for the smaller fish between attacks. Land three stomps on Cheepskipper and follow the key to the right. The route ends after the time bonus and exit walk.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 3-9
build/linux/course/g3_course --rom "$rom" --play --route skipper --frames 5389 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --headless --route skipper-run --frames 86436 --skip-unchanged
build/linux/course/g3_course_tests --verify-skipper "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-skipper "$rom" --scale 4 --compact
```

| Replay | Ticks | Starts at | Finish |
| --- | ---: | --- | --- |
| `skipper` | 5,389 | World 3 Castle | Small, 13 coins |
| `skipper-run` | 86,436 | World 1-1 | Super, 41 coins, 18 Star Coins |

Both runs reach area 2 through the door, deal 90 damage and collect the key with zero deaths and a 20,500-point time bonus. Use `castle-gate` for comparisons against earlier builds that stop outside the door.

[The encounter](skipper.cpp) uses movement, attack order and timing tables from [Bosspuku](../../src/ov018/bosspuku.cpp) and [SurfaceJumper](../../src/ov050/surface_jumper.cpp). The controller schedules four swimmers in a fixed array. Each eligible swimmer advances the shared countdown. A defeated child yields its slot. The [loader](course.cpp) resolves the flag, zone and underwater spawn before filtering visible objects.

[Models](models.cpp) samples the boss contact from joint 1 at load time. Gameplay can advance without rendering or reading back GPU data. Vulkan draws cached animation poses and reuses the smaller fish, castle door, visitor and key resources when earlier courses already loaded them. The simulation uses a local random stream. Exact DS attack sequences, cutscene timing, facial texture changes, splash and defeat effects still need comparison with original gameplay. The route does not verify alternate ways to defeat the boss or access to the next world.

### Castle skewer implementation

The [course loader](course.cpp) reads 11 downward and five upward skewers and orders them by X at load time. The [simulation](movement.cpp) advances the active group once per update. It uses the [original medium curve and return step](../../src/ov120/i_test_kui.cpp), separate shaft and tapered tip contacts, and a shared clock that resets when the last member leaves. [Model loading](models.cpp) applies the original node scale and texture wrapping once. Both directions reuse the same 64 × 448 mesh and texture on Vulkan. The [core tests](core_tests.cpp) check the first seven hazards through the checkpoint, carried progress and the retry path.

### World 3 Ghost House

The normal exit from World 3-3 leads to the Ghost House, course `3-7` in the cartridge tables. Run along the lower passage and jump on the orange switch. Double back to the ledge and jump right up the steps. When the switch expires, the far staircase turns into a steep slide. Jump the pit at the bottom to reach the first interior door.

Stand in front of the door and press Up without holding Left or Right. In the side room, run left and jump under the question block. It swings outward and throws a Super Mushroom against the wall. Follow the mushroom up the slope to catch it, then press Up at the door to return to the hall. Run right to continue downstairs.

To try a different encounter, hit the right question block. A Boo appears above it. Face the Boo to stop it, then turn away and watch it pause before it follows you. The `parlor` benchmark takes the left block. The core tests cover both choices.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 3-7 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route parlor --frames 2080 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route pumpkin --frames 3300 --window-height 720 --scale 4
build/linux/course/g3_course_core_tests --benchmark-pumpkin "$rom"
build/linux/course/g3_course --rom "$rom" --play --route gallery --frames 4300 --window-height 720 --scale 4
build/linux/course/g3_course_core_tests --benchmark-gallery "$rom"
build/linux/course/g3_course_tests --verify-pumpkin "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-pumpkin-run "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-gallery "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-gallery-run "$rom" --scale 1 --compact
build/linux/course/g3_course --rom "$rom" --play --route stairwell --frames 5900 --window-height 720 --scale 4
build/linux/course/g3_course_core_tests --benchmark-stairwell "$rom"
build/linux/course/g3_course_tests --verify-stairwell "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-stairwell-run "$rom" --scale 1 --compact
```

| Native replay | Updates | Stop | Coins | Total Star Coins | Extra lives |
| --- | ---: | --- | ---: | ---: | ---: |
| `foyer` | 408 | Lower ledge | 0 | 0 | 0 |
| `foyer-run` | 74,029 | Lower ledge | 9 | 16 | 4 |
| `stairs` | 1,047 | First interior door | 10 | 0 | 0 |
| `stairs-run` | 74,668 | First interior door | 19 | 16 | 4 |
| `parlor` | 2,080 | Lower hall after returning as Super Mario | 10 | 0 | 0 |
| `parlor-run` | 75,701 | Lower hall after returning as Super Mario | 19 | 16 | 4 |
| `pumpkin` | 3,300 | Lower hall with the first Ghost House Star Coin | 18 | 1 | 0 |
| `pumpkin-run` | 76,921 | Same position after 19 clears | 27 | 17 | 4 |
| `gallery` | 4,300 | Upper landing with two Ghost House Star Coins | 18 | 2 | 0 |
| `gallery-run` | 77,921 | Same landing after 19 clears | 27 | 18 | 4 |
| `stairwell` | 5,900 | Inside the upper timed door in area 2 | 18 | 2 | 0 |
| `stairwell-run` | 79,521 | Same stairwell after 19 clears | 27 | 18 | 4 |
| `haunt` | 7,426 | Normal flagpole, area 3, view 0 | 18 | 2 | 1 |
| `haunt-run` | 81,047 | 20th clear at the normal flagpole | 27 | 18 | 5 |
| `shortcut` | 6,512 | Secret flagpole, area 3, view 1 | 18 | 2 | 0 |
| `shortcut-run` | 80,133 | 20th clear at the secret flagpole | 27 | 18 | 4 |

Each linked replay continues from `lagoon-run` and adds the World 3-3 Star Coin to the total. The [paired benchmark](../play/README.md#world-3-ghost-house) uses the same inputs over the same gameplay intervals. The `foyer`, `stairs`, `parlor`, `pumpkin`, `gallery` and `stairwell` pairs end with 391, 377, 368, 354, 331 and 301 seconds remaining, respectively.

The [loader](course.cpp) reads the camera stop, both switch placements, the event relay and the six panels controlled by flag 14. The [simulation](movement.cpp) checks idle switches only when the player can reach them. A pressed switch continues counting down offscreen. The outer half of each step uses an eight-pixel collision boundary. A foot can catch a corner and settle over two updates. The [model loader](models.cpp) shares the slide pose with the World 2 sewer and the switch poses with moving sand.

| Input, counting from zero | What changes |
| ---: | --- |
| 227 | The player lands on the switch. |
| 231 | The 540-update timer starts and slopes become solid steps. |
| 247, 251, 255 | The stair graphics fade in. |
| 445–714 | The player lands on the first step and makes eight short jumps to the top. |
| 771 | The far staircase becomes a slope again. |
| 787, 791, 795 | The graphics fade out while the player slides. |
| 875–1046 | Two jumps collect the last two coins and the player runs up to the door. |
| 1047–1350 | The door opens, the level clock pauses and the camera moves to area 2, view 1. |
| 1429–1486 | The left block swings, launches the mushroom and sends it bouncing off the wall onto the slope. |
| 1529–1571 | The player grows into Super Mario. The level clock keeps running. |
| 1613–1922 | The return door opens and the camera moves back to area 1, view 0. |
| 1923–2079 | The player runs down to the lower hall with 368 seconds remaining. |
| 2086–2305 | Jump onto the second switch, then approach the next door from the left. |
| 2444–2608 | The camera changes under the closed iris. The player arrives in the second side room and waits for the door to open. |
| 2663, 2688, 2722 | The first stomp launches the player through the Star Coin. The second cracks the far pumpkin. |
| 2857, 2921 | Two more stomps break the cracked pumpkins on the way back. |
| 2951–3299 | The fourth door transfer returns the player to the hall with the Star Coin. |
| 3300–3550 | Turn left to face the Boo and wait for the lift. |
| 3551–3793 | Jump onto the switch from the right and use the brick to reach the lift. |
| 3794–3828 | Ride the lift up. |
| 3829–4251 | Jump right onto the stairs, climb and turn left across the upper flight. |
| 4252–4299 | Take the second Star Coin and stop at the upper wall. |
| 4300–5005 | Head right, drop to the lower floor and reveal the hidden switch. |
| 5006–5536 | Press the switch, climb the stairs and turn right toward the upper door. |
| 5537–5684 | Hold Up to enter. The camera moves to the stairwell under the closed iris. |
| 5685–5899 | Arrive in area 2, view 0. The clock resumes on update 5761. |

The [core tests](core_tests.cpp) compare fixed-point movement, clock, inventory and camera hashes with an instrumented melonDS replay. They also check all four images, two alternate jump cadences, a restart with the switch active, a jump attempt during the forced slide and a 1,430-update sequence with two launches from the returning switch.

The three mushroom tests hold Right for 72, 73 and 74 updates after the block strike. The first misses the mushroom. The other two catch it on different updates and return as Super Mario. The tests check 6,228 player and camera samples in all, plus the mushroom’s position and velocity for 93 updates from launch through the chase.

The `parlor` benchmark stops at (1814, 1264). Hold Right to reach the second orange switch. Its raised side stops the player at x = 1816. Jump onto the cap to raise the stairs again. The core test continues for another 250 updates through this press and the run past the second door.

Press Up at the next door to enter area 2, view 2. On the final black frame the camera moves to (1792, 512). The player transfers one update later. Three tests check this timing when approaching from the left, near the center and from the right. The `pumpkin` replay continues through this room.

#### Pumpkin rebounds

Run right and jump shortly after the door closes. Keep Jump held as you land on the near pumpkin. Releasing it early gives a short rebound below the Star Coin. Hold it long enough to cross the coin and bounce off the far pumpkin. Turn at the right wall and jump back across the room. Press Up at the left door to return to the hall.

The [Kabochan source](../../src/ov071/kabochan.cpp) supplies the collision box and facing tables through [port.py](port.py). The native simulation moves each pumpkin before resolving contacts. A first stomp cracks the shell, doubles the walking and animation speeds and starts a 32-update pulse. A second stomp breaks it. At a wall or another pumpkin, the horizontal motion pauses while the model turns. After contact, that pumpkin ignores the player for five updates. This [contact timer](../../src/ov000/reactive_object.cpp) keeps a late jump into the shell from turning into an extra stomp as the player shrinks.

[Models](models.cpp) reads the three-joint animation and two material states from the cartridge. The renderer keeps the indexed poses resident. Each visible pumpkin uses one instance with its position, rotation, scale and palette. The CPU uses fixed-point positions for contacts and camera movement.

The [core tests](core_tests.cpp) check 1,246 live pumpkin samples in the room against a USA cartridge replay in melonDS. They include position, velocity, remaining hits, facing angle, animation frame and pulse. Another input sequence stands still through the first hit, the power change and the next hit. The successful route returns as Super Mario to (1920, 1264) after four door transfers with 354 seconds remaining.

The player faces right on returning to the hall, even after entering the door from the right. The Boo behind the player starts chasing as the door closes. Stand still and it catches up 59 updates past the benchmark. The tests follow the Boo for 140 updates, including the last 40 of the replay. They also check the late jump and the timing of both power changes against the cartridge.

#### Second Star Coin

The `gallery` replay starts with all 3,300 inputs from `pumpkin`. Back in the hall, face left to hold the Boo still. Wait about four seconds before running left. Jump onto the switch, keep going left and jump onto the single brick. Turn right as you land and jump again to catch the rising platform. Leap right onto the steps, make five short jumps, then jump back to the left to reach the upper landing.

The [loader](course.cpp) reads the vertical lift and the left camera stop from the course. The [lift simulation](desert.cpp) uses the same platform motion as World 2. Landing tests use the previous height, then carry the player to the new height. The lift keeps moving while the player is on the floor. The [movement code](movement.cpp) checks which eight-pixel half of each step is solid and releases the collision as the switch expires.

The [core tests](core_tests.cpp) check all 1,000 additional lift positions and player and camera updates against a USA replay in melonDS. A second 716-update test leaves immediately, misses the climb and slides back to the floor. The successful replay ends at (1608, 960) with the camera at (1567, 832).

The [Vulkan tests](tests.cpp) compare the incremental image with a full native redraw using the same inputs. With compact vertices, the 1× run renders 3,418 frames and skips 882 unchanged ones.

#### Timed door

From the second Star Coin, turn right and drop back to the floor. Hit the brick from below and land on the switch. Run right for room to turn around, then jump left onto the stairs. Turn right at the top and **hold Up as you run into the upper door**. To reach the secret exit, turn back sooner and run into the lower door with Up held. You need ground contact. At permanent doors, release Left and Right before pressing Up.

The [course loader](course.cpp) resolves the hidden switch and the two destinations once. The [native movement code](movement.cpp) uses the collision box from [FlagEntrance](../../src/ov118/flag_entrance.cpp) after the player's ground step. That lets the player reach the doorway and enter on the same update. The first step out of the stairwell entrance can happen on the last frame of the reveal, before the clock resumes.

The switch enables each entrance for 540 active updates. The stairs follow one update later and the visible doors follow the stairs by one more update. At expiry, the doors can still be visible for two updates after they stop accepting Up. Vulkan reuses six tiles per door from the room's atlas. Only a change in visibility marks the twelve cells for redraw. The doors require no extra actor draws or texture uploads.

The `stairwell` replay releases Right and enters with ten updates left on the stair timer. The [core tests](core_tests.cpp) compare all 1,600 updates after `gallery` against melonDS, including velocity, inventory, clock and camera. A second test stays on the switch for 614 updates and checks the return of the cap, the launch into the ceiling and the next press.

Six more tests compare 1,800 updates across alternate approaches with the original USA game. They cover running into both doors, entering on the last possible update, arriving one update late with and without Right held, and jumping past the entrance. The [Vulkan comparison](tests.cpp) checks the incremental image against a full native redraw. At 1× the `stairwell` replay renders 4,655 of 5,900 frames and reuses 1,245 unchanged frames.

The upper door leads to (216, 960) with the camera at (88, 832). The lower door skips the stairwell.

#### Ghost House exits

**Normal exit** — Take the upper door. Run right, jump the gap and land on the switch. Jump up the rising stairs to the right and press Up at the sixth door. Outside, jump from the blocks to the top of the flagpole. The `haunt` route earns a 1-Up and a 14,200-point time bonus.

**Secret exit** — Turn left sooner after pressing the hidden switch in the hall. Jump back up, take the lower door before it disappears and run right outside. The `shortcut` route reaches the red flagpole after five doors and earns 200 points plus a 14,950-point time bonus.

```sh
build/linux/course/g3_course --rom "$rom" --play --route haunt --frames 7426 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route shortcut --frames 6512 --window-height 720 --scale 4
build/linux/course/g3_course_core_tests --benchmark-haunt "$rom"
build/linux/course/g3_course_core_tests --benchmark-shortcut "$rom"
build/linux/course/g3_course_tests --verify-haunt "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-shortcut "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-haunt-run "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-shortcut-run "$rom" --scale 1 --compact
```

The [loader](course.cpp) reads the final staircase switch directly from the cartridge. It drives the existing stair animation, collision and Vulkan terrain updates. Both outdoor doors lead to area 3. Each destination selects its own view and flagpole. The [core tests](core_tests.cpp) check both finishes from the same course entrance, including a restart after the normal clear.

Both routes matched the USA DS player and clock samples through the clear. The camera matched for 7,242 normal and 6,328 secret exit updates. Each replay keeps the full 4:3 view during the 184 updates when the DS zooms in on the victory pose. The third Star Coin, the particle burst when doors appear or vanish, and other ghost variants still need verification.

The [Vulkan tests](tests.cpp) compare each incremental frame against a full native redraw. At 1×, both exits kept the same number of actor draws as [961f902](https://github.com/Parm-1/nsmbds-remaster/commit/961f902e08f19f7085937b2be29ccf56b92df686). The change in door timing added one command recording per replay. It reduced the cleared actor area by 10,368 pixels on `haunt` and 3,328 pixels on `shortcut`. These are work counts on Mesa llvmpipe. DS visual parity and physical GPU performance remain unverified.

#### Boo encounters

The [course loader](course.cpp) reads six ordinary Boo placements from the hall. The [native simulation](movement.cpp) follows the image variant of [BalloonTeresa](../../src/ov071/balloon_teresa.cpp). Each Boo has a target height, a 16-update pause and a turn animation. The vertical wave moves the sprite and its contact circle together. Re-entering the hall resets the order in which target heights are assigned.

The [renderer](models.cpp) reads six images from your cartridge. Each 32×32 image fits inside a 24×21 rectangle after transparent borders are removed. The loader checks the discarded pixels and preserves each pivot. One 64×64 indexed texture holds all six images in 4 KiB. The seventh pose mirrors an existing image. Turning requires no texture upload.

The [tests](core_tests.cpp) compare position, vertical velocity, bobbing, animation and timers against 1,542 active Boo samples on `parlor` and another 250 after the replay ends. Two right-block inputs check 78 samples through contact and 207 during an evasive jump.

#### Room changes

The [loader](course.cpp) follows paired entrances by area and view. The [door action](movement.cpp) aligns the player with the opening and holds the course clock through the transfer. The return trip preserves inventory and brings the camera back without an initial look-ahead. While the iris is completely closed, [frame preparation](frame_changes.hpp) updates camera and terrain history with an empty actor list.

The [Vulkan uploader](../src/vulkan.cpp) compares each changed 4 KiB terrain page with its CPU copy in four 1 KiB rows. Each row spans 512 foreground cells or an equivalent range of graphics, palette, panel, flag or scroll data. The CPU skips identical rows, checks equal prefixes and suffixes in 64-byte blocks, then trims to aligned 32-bit words. Adjacent ranges share a Vulkan copy region. A second write to a pending page uses the enclosing range so the first change survives. The first load, full atlas reference and DS display path retain ordinary page copies.

| Replay | Map trimming only (bytes) | All terrain banks (bytes) | Reduction |
| --- | ---: | ---: | ---: |
| `parlor` | 90,056 | 36,920 | 59.0% |
| `lagoon` | 271,628 | 232,020 | 14.6% |
| `stairs` | 2,696 | 2,696 | 0% |

These are post-warmup `vram_upload_bytes` from Linux x86-64 with Mesa llvmpipe, using the same gameplay code with both uploaders. The `stairs` control stays in a single room. The counters measure copy volume. Hardware frame time and energy use need separate measurements.

```sh
build/linux/course/g3_course --rom "$rom" --play --headless --route parlor --frames 2080 \
  --scale 1 --skip-unchanged --near-mask on --actor-vertices compact --terrain-threads 32 --timestamps
```

#### Scattered terrain updates

The loader places each fade image in six 8×8 characters shared by mirrored panels and both collision states. Vulkan bakes those panels with the room. Changing the step updates 16-bit cell references without uploading new textures or rebuilding the atlas.

[Vulkan::Impl::uploadVram](../src/vulkan.cpp) tracks up to 128 cell edits. For batches with only cell changes it combines repeated and neighboring 32-bit words, including both halves of a word when just one cell changed. It checks both camera positions for visible damage. Larger batches and mixed writes retain the general page upload path.

For this comparison, the same Linux player and staircase simulation were linked against the previous Vulkan backend (`03ae43c`) and the current one. Both used Mesa software Vulkan at 1× with compact vertices, 32-thread groups, near masking and unchanged-frame skipping. The counters below exclude the initial room upload.

| Replay | Previous VRAM bytes | New VRAM bytes | Reduction | Previous terrain workgroups | New terrain workgroups |
| --- | ---: | ---: | ---: | ---: | ---: |
| `foyer` | 85,616 | 1,328 | 98.4% | 173,580 | 170,710 |
| `stairs` | 171,272 | 2,696 | 98.4% | 547,105 | 544,001 |

Tracking the full batch of 98 cells accounts for the lower workgroup count. Combining edits into word ranges accounts for the smaller transfers. Both versions rendered 1,009 frames of `stairs` with zero atlas rebuilds during play. These counters measure terrain work and VRAM copies. They do not measure total memory bandwidth, frame time or battery use.

#### Visibility mask uploads

Each Vulkan frame slot holds two 96-byte visibility masks. One marks tiles with no foreground and the other marks transparent near scenery. Each `uvec4` in [terrain.comp](../shaders/terrain.comp) covers four rows of 32 tiles. [The upload code](../src/vulkan.cpp) compares each half of the vector with its CPU copy and writes eight bytes when a pair of rows changes. The first terrain submission after geometry initializes the entire active mask because geometry can overwrite that memory.

[The CPU tile list](../include/g3/terrain.hpp) packs runs of four adjacent tiles separately from individual tiles. While combining the four parts of a row, the same addition now accumulates the tile counts and the run bits. The order and size of the GPU inputs stay the same.

The following headless Linux x86-64 runs compare [the previous build](https://github.com/Parm-1/nsmbds-remaster/commit/d7e4beb60224685605195a64fb866b628c81fffe) with four-row updates and the vertical scrolling change. Both used Mesa lavapipe at 1× with compact vertices, 32-thread groups, near masking and unchanged-frame skipping. The previous build updated visibility in 12-row blocks.

| Route | Rendered frames | Projection bytes before → after | Fewer bytes | Terrain workgroups before → after |
| --- | ---: | ---: | ---: | ---: |
| `lagoon` | 4,486 | 406,424 → 309,800 | 23.8% | 1,883,384 → 1,867,252 |
| `gallery-run` | 70,678 | 5,864,424 → 4,578,872 | 21.9% | 22,229,056 → 22,212,492 |

Skipping a tile can break a four-tile run into separate IDs. The list can grow even when fewer tiles need work. The combined total adds `terrain_id_bytes` and `terrain_dispatch_bytes` to `projection_bytes`.

| Route | Tile list bytes | Indirect dispatch bytes | Combined bytes | Reduction |
| --- | ---: | ---: | ---: | ---: |
| `lagoon` | 640,703 → 642,524 | 16,864 → 16,868 | 1,063,991 → 969,192 | 8.9% |
| `gallery-run` | 7,366,665 → 7,368,457 | 263,204 → 263,208 | 13,494,293 → 12,210,537 | 9.5% |

The vertical scrolling change reduces `terrain_groups`. Smaller visibility updates reduce `projection_bytes`, which counts CPU writes of masks, origins and row offsets. Neither counter measures power, frame time or physical memory traffic. To reproduce the comparison, run the following in both builds with the same USA cartridge.

```sh
build/linux/course/g3_course --rom "$rom" --play --headless --route lagoon --frames 4767 \
  --scale 1 --actor-vertices compact --terrain-threads 32 --near-mask on --skip-unchanged --timestamps
build/linux/course/g3_course --rom "$rom" --play --headless --route gallery-run --frames 77921 \
  --scale 1 --actor-vertices compact --terrain-threads 32 --near-mask on --skip-unchanged --timestamps
```

#### Camera and actor coverage uploads

The Vulkan shader reads a 16-byte camera record and six 16-byte vectors of actor coverage. [The host](../src/vulkan.cpp) can update the camera position, the frame and HUD options, or any pair of actor rows independently. Each update takes eight bytes. Geometry shares this memory, so the first terrain submission after geometry restores the full 112 bytes.

When three upload slots use one color image, the most recent drawing can come from a different slot. Reusing the pose still requires the right mask for this slot. With a separate image for each slot, an unchanged pose can skip the mask comparison altogether. The [pixel tests](tests.cpp) cover both cases.

The [previous player](https://github.com/Parm-1/nsmbds-remaster/commit/f586b9273cf6fa51c19be04c5713a7532af8ba09) wrote 112 bytes per submission in shared-image mode. The table below shows the earlier switch to 16-byte updates on Linux x86-64 with Mesa llvmpipe, using the same inputs after warmup. The combined columns add the tile list, projection and indirect dispatch writes. These are host writes to mapped Vulkan buffers. Timing, energy and physical memory traffic need separate measurements.

| Replay | Submissions | View bytes before → after | Fewer view bytes | Combined bytes before → after | Fewer combined bytes |
| --- | ---: | ---: | ---: | ---: | ---: |
| `stairwell` | 4,655 | 521,360 → 198,016 | 62.0% | 1,206,951 → 883,607 | 26.8% |
| `stairwell-run` | 71,915 | 8,054,480 → 3,843,264 | 52.3% | 20,450,236 → 16,239,020 | 20.6% |

To check the linked run on any version with these counters, verify that `terrain_view_bytes + reused_view_bytes` equals `112 × rendered_frames`. Use `--route stairwell --frames 5900` for the short run.

```sh
build/linux/course/g3_course --rom "$rom" --play --headless --route stairwell-run --frames 79521 \
  --scale 1 --actor-images 1 --actor-vertices compact --terrain-threads 32 --near-mask on --skip-unchanged --timestamps
```

#### Eight-byte camera and terrain updates

An eight-byte update covers two mask rows or four horizontal offsets. Each map origin still takes four bytes. If all rows share a known offset, the shader can bypass the entire 48-byte table. When rows use different offsets, the CPU updates only the blocks that changed. This keeps the [Vulkan and Metal buffer layouts](#cpu-and-gpu-work) unchanged.

The `haunt-run` comparison for [d5dc85c](https://github.com/Parm-1/nsmbds-remaster/commit/d5dc85c6186d2bf7f865699c0b60f97a4b6f2b17) uses [b2e26cb](https://github.com/Parm-1/nsmbds-remaster/commit/b2e26cbea26ebbabe19f97579554a88e2338cdc6) as the baseline. Both Linux x86-64 players submitted 73,267 frames and dispatched 23,207,030 terrain workgroups over 81,047 inputs on Mesa llvmpipe. Both cleared the Ghost House with six door transfers, four stomps, two Star Coins and no deaths.

| Mapped Vulkan writes | Before | After | Reduction |
| --- | ---: | ---: | ---: |
| Camera and actor coverage | 3,895,952 | 3,063,512 | 21.4% |
| Terrain projection | 4,827,236 | 3,984,740 | 17.5% |
| Both sets of uniforms | 8,723,188 | 7,048,252 | 19.2% |
| Including tile IDs and indirect commands | 16,567,355 | 14,892,419 | 10.1% |

The first two rows measure `terrain_view_bytes` and `projection_bytes`. The last row also includes `terrain_id_bytes` and `terrain_dispatch_bytes`. These are CPU writes to mapped memory. GPU cache traffic, elapsed time and battery use need separate measurements on hardware.

```sh
build/linux/course/g3_course --rom "$rom" --play --headless --route haunt-run --frames 81047 \
  --scale 1 --actor-images 1 --actor-vertices compact --terrain-threads 32 --near-mask on --skip-unchanged --timestamps
```

### World 3-3 underwater entrance

For a three-coin clear, use `--play --route lagoon-stars`. The replay follows `lagoon` through the switch. Hold Down at the pipe just past the lower passage to reach the Blooper room. Stay low, swim over the two ridges and drop to the second Star Coin in the bottom right. Swim left of the overhang and turn back toward the ceiling pipe. In the main reef, dive between the opposing jets for the last coin and return to the beach.

The side room has seven single Bloopers. Three copy the player’s facing when starting a rise. The others aim toward the player and choose a random direction on every third rise. This follows [Gesso::AdvanceRise](../../src/ov025/gesso.cpp). The player’s head height is approximate. Segmented and event-triggered Bloopers remain unsupported. The replay clears with 50 coins, three Star Coins and no deaths in 6,875 updates.

```sh
build/linux/course/g3_course --rom "$rom" --play --route lagoon-stars --window-height 720 --scale 4
build/linux/course/g3_course_tests --verify-lagoon-stars "$rom" --scale 4 --compact
python3 renderer/course/benchmark.py --rom "$rom" --route lagoon-stars --compare-redraw --runs 3
```

Start at the beach with `--play --course 3-3`. Jump across the pool, stand on the green pipe and hold Down. Tap Jump to swim beneath the first Blooper. The `reef` replay stops at the first sign. The `coral` replay follows the same opening inputs, swims above the Cheep Cheeps and dives into the shaft. Turn left as you sink and swim back under the wall for the first Star Coin. To follow `surge`, walk right along the floor until the Blooper rises. Tap Jump to climb the shaft and swim right above the checkpoint. For `lagoon`, turn back, drop to the blue switch and press it from above. Swim right along the lower passage. Hold Up under the ceiling pipe, then run and jump to the flag. Each `-run` variant starts in World 1-1 and carries your counters through the tower.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 3-3 --window-height 720 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route reef --headless --frames 600 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --route reef-run --headless --frames 69454 --skip-unchanged
build/linux/course/g3_course_core_tests --benchmark-reef "$rom"
build/linux/course/g3_course_tests --verify-reef "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-reef-run "$rom" --scale 1 --compact
build/linux/course/g3_course --rom "$rom" --play --route coral --headless --frames 1760 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --route coral-run --headless --frames 70614 --skip-unchanged
build/linux/course/g3_course_core_tests --benchmark-coral "$rom"
build/linux/course/g3_course_tests --verify-coral "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-coral-run "$rom" --scale 1 --compact
build/linux/course/g3_course --rom "$rom" --play --route surge --headless --frames 2304 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --route surge-run --headless --frames 71158 --skip-unchanged
build/linux/course/g3_course_core_tests --benchmark-surge "$rom"
build/linux/course/g3_course_tests --verify-surge "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-surge-run "$rom" --scale 1 --compact
build/linux/course/g3_course --rom "$rom" --play --route lagoon --headless --frames 4767 --skip-unchanged
build/linux/course/g3_course --rom "$rom" --play --route lagoon-run --headless --frames 73621 --skip-unchanged
build/linux/course/g3_course_core_tests --benchmark-lagoon "$rom"
build/linux/course/g3_course_tests --verify-lagoon "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-lagoon-run "$rom" --scale 1 --compact
```

| Route | Gameplay updates | Coins | Star Coins | Extra lives | Deaths |
| --- | ---: | ---: | ---: | ---: | ---: |
| `reef` | 600 | 1 | 0 | 0 | 0 |
| `reef-run` | 69,454 | 94 | 15 | 3 | 0 |
| `coral` | 1,760 | 4 | 1 | 0 | 0 |
| `coral-run` | 70,614 | 97 | 16 | 3 | 0 |
| `surge` | 2,304 | 7 | 1 | 0 | 0 |
| `surge-run` | 71,158 | 0 | 16 | 4 | 0 |
| `lagoon` | 4,767 | 16 | 1 | 0 | 0 |
| `lagoon-run` | 73,621 | 9 | 16 | 4 | 0 |

The two `reef` replays finish in area 2 near (298, 170). The [native tests](core_tests.cpp) check the simultaneous player and camera transfer at update 268 and the coin at 479, counting from zero. They compare player state and camera position across all 600 updates with [the melonDS reference](../play/README.md#world-3-3-underwater-entrance). A separate check covers the first Blooper's movement and animation over 227 updates. Staying near the floor changes the direction of its second ascent and leads to two different pickups.

The `coral` dive ends at (1224, 496) in the same room with 466 seconds on the clock. Counting from zero, the player collects the Star Coin at update 1,700. The tests check the next 1,160 updates after the first sign against the same reference. They cover fixed-point player movement, coin counts, the course clock, the camera and the actors inside the draw bounds. The actor checks include 1,610 fish samples and 444 Blooper samples.

The `surge` route adds 544 updates. It crosses the checkpoint at update 2,132 and ends at (1712, 34) with 454 seconds left. The player keeps holding Right while the current pushes them left. On the linked replay, pickups at 1,903, 2,224 and 2,232 bring the coin counter from 97 to 100, award an extra life and reset the counter to zero. The direct replay starts the level with zero coins and ends with seven. Neither replay clears the course.

The `lagoon` route continues from `surge`. The first switch contact is at update 2,689, counting from zero in World 3-3. The cap lowers and starts its 540-tick timer at 2,692. The [current logic](../../src/ov087/water_current.cpp) lets existing bubbles expire while the affected jets stop pushing the player and stop consuming random numbers. The native implementation tracks the age of the last emission and needs at most three bubbles per jet. Flow resumes at 3,232.

At update 4,076 the camera returns to area 1, view 1. The player exits onto the beach and clears the course at update 4,766 with 200 flag points and a time bonus of 20,700. The direct replay collects 16 coins. The linked replay enters with 93, earns an extra life at 100 and finishes with nine. The [CPU regression](core_tests.cpp) checks switch timing, all 3,452 underwater random states from update 600 through 4,051, the pipe transition and the final score.

The [course loader](course.cpp) reads 21 enabled jets in this room. A jet starts when the previous camera view reaches its activation bounds. Sideways jets can start well before their pipe comes into view. Contact uses the player's position before movement. The impulse uses the distance after movement and affects the next step. The upper passage also needs the camera to rise past an unpaired scroll marker.

The [renderer](models.cpp) tests each bubble plume against the view before projecting individual sprites. The simulation still consumes the random choices for every enabled jet. Skipping those choices changes the Blooper's third turn. The [regression test](core_tests.cpp) checks that the bounds retain every visible bubble and that the projected positions match the reference. The counts below use zero-based updates and the same sway and clipping rules for both traces.

| Swim segment | Updates | Projections without culling | With culling | Visible positions |
| --- | --- | ---: | ---: | ---: |
| First Star Coin | 600–1,759 | 1,648 | 525 | 287 |
| Checkpoint | 1,760–2,303 | 7,251 | 5,137 | 4,140 |
| Switch to exit pipe | 2,304–3,966 | 15,325 | 5,558 | 4,388 |
| Total | 600–3,966 | 24,224 | 11,220 | 8,815 |

A Linux x86-64 Callgrind comparison used GCC 14.2 Release builds of the same `lagoon` route with and without the plume test. Across updates 600–3,966, the renderer avoided 13,004 bubble projections (53.7%). The instruction count in `WaterCurrent::particle` fell from 1,326,086 to 614,904. Including the bounds checks, simulation, scene preparation and dirty tile counting fell from 18,177,563 to 17,391,919 instructions (4.3%). This isolates the existing culling optimization over a longer swim. Hardware frame time and power still need measurement.

The [simulation](movement.cpp) reads both speeds of ordinary [Cheep Cheeps](../../src/ov025/pukupuku.cpp). [Water currents](../../src/ov087/water_current.cpp) use the initial course flags. The previous camera position determines when a jet starts emitting bubbles and when drifting coins and [solitary Bloopers](../../src/ov025/gesso.cpp) enter the room. A lower placement can wait while a shallow one further right activates. The player can reverse direction from a stop, including the first braking step when turning left. The Star Coin collision test checks the common horizontal reach before selecting the vertical bounds of a raised or regular coin.

Both fish speeds use the same resident Vulkan animation poses. Both sizes of right-facing signs use one mesh. [Kelp](../../src/ov025/obj_wakame.cpp) keeps an activation time while the camera is nearby. The renderer selects a pose only for visible plants. The Vulkan tests compare incremental rendering with a full native redraw. They do not establish visual parity with the DS.

[Bloopers](../../src/ov025/gesso.cpp) can respawn when a camera reversal reveals a retired placement. The simulation scans nearby columns, tracks one byte per placement and leaves defeated enemies out. Targeting estimates the player's head position from movement. Different input histories may diverge. This replay leaves the bonus room, other Star Coins, additional sign directions, underwater lighting and some effects unverified.

#### Terrain work during horizontal camera movement

On the 69,454-update `reef-run` route, the [previous build](https://github.com/Parm-1/nsmbds-remaster/commit/d1b0b2745e4b8f77e25cee76a32c0c36e8904fd3) and the current build both submitted 63,266 frames. The incremental renderer dispatched **43,752 fewer terrain workgroups** (0.22%), saving 2,800,128 native pixel evaluations across the route.

| 1× headless Vulkan, compact actor vertices | Before | After |
| --- | ---: | ---: |
| Terrain workgroups | 19,620,455 | 19,576,703 |
| Tile list and header bytes written | 11,344,369 | 11,380,220 |
| Indirect dispatch bytes written | 235,600 | 235,920 |

A separate Linux x86-64 Callgrind measurement used the same replay loop in both builds, compiled with GCC 14.2 at `-O3`. Counting started after cartridge loading and model setup. The loop advanced simulation, built actor lists, tracked scenery and counted the requested tiles, including room transitions. It used 315,859,979 instructions, down 0.31% from 316,833,010. This excludes the Vulkan driver. The tracker requested 50,621 fewer scenery tiles. The final GPU reduction is smaller because actors can still require those tiles.

The earlier packet format used in this test could turn a single row ID into a list of individual tiles when part of the row was skipped. Across the route the CPU wrote an extra 35,851 bytes of tile lists and 320 bytes of dispatch data. The number of dispatches stayed at 62,939.

The [pixel check](tests.cpp) compares every update with a full native redraw. These counts measure submitted work on Linux with Mesa software Vulkan. Frame time and power use on a physical GPU remain unmeasured. Run the player and pixel check from the repository root with your own USA cartridge dump.

```sh
build/linux/course/g3_course --rom "$rom" --play --route reef-run --frames 69454 \
  --headless --scale 1 --actor-vertices compact --skip-unchanged --near-mask on
build/linux/course/g3_course_tests --verify-reef-run "$rom" --scale 1 --compact
```

#### Preparing actor meshes once per model

A running character changes pose every few frames, but the mesh usually keeps the same triangles. The [native loader](models.cpp) now reads each eligible shape's DS display list once. [Geometry::IndexedShape](../src/geometry.cpp) stores the local vertices, joint references and triangle indices. For each pose the loader calculates one clip matrix per used joint and applies the current lighting and material. The cache lives only while the model loads. Vulkan continues to draw from the same resident buffers.

A shape number belongs to a specific mesh. The two player sizes and the two iron balls can share textures while using different meshes. Within a shape, [vertex sharing](../include/g3/vertex_table.hpp) requires identical position, normal, texture coordinates and joint. The loader still checks the final projected vertices before upload. Environment mapping, inherited attributes and unsupported matrix changes use the original command decoder. The bellows and springboard also keep their original vertex order because it determines which parts move.

On Linux x86-64 with GCC 14.2 at `-O3`, Callgrind counted instructions from the start of model preparation to the actor upload callback. The baseline was [`9dd1775`](https://github.com/Parm-1/nsmbds-remaster/commit/9dd1775e0194b4743cb9450e5267adf335ae81f8). Both builds used the same cartridge and level data. Texture and palette writes went to a test receiver without a GPU.

| Start | Vertices | Indices | Poses | CPU instructions before | After | Reduction |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| World 3-3 alone | 96,052 | 28,383 | 418 | 125,561,543 | 46,808,875 | 62.7% |
| `reef-run` with 19 courses resident | 431,403 | 211,374 | 1,459 | 502,475,293 | 178,783,873 | 64.4% |

The texture and palette writes, vertices, indices and pose tables matched byte for byte for a direct World 3-3 start and each route length from one through 19 courses. The [geometry tests](../tests/geometry.cpp) also compare indexed triangles, material changes and the state inherited by the next shape against the original decoder.

#### Measuring player animation load time

Body and head vertices move as the player changes pose. Their texture coordinates stay fixed. The [vertex table](../include/g3/vertex_table.hpp) uses those coordinates to find candidates and compares all 36 bytes before reusing a projected vertex. Two joints that meet in one pose can still separate in the next.

The loader estimates temporary vertex capacity from the animation banks and the number of linked courses. Both player sizes together add about 1,020 vertices per key. For example, World 8-5 uses 138,656 vertices. Reserving 163,840 slots up front avoids repeatedly copying the growing array. The array can grow if the estimate is low. Only the filled portion reaches the graphics backend.

Run the model benchmark from the repository root with your own USA cartridge dump. The four cases cover ground carries in World 8-5, swimming in World 3-3, both sets of carrying animations in World 2-4 and 19 courses loaded together in `reef-run`.

```sh
build/linux/course/g3_course_core_tests --benchmark-models "$rom"
```

The command prepares each level once, warms up once and reports the median process CPU time of nine model builds in milliseconds. It stops the timer when the backend receives the actor tables. Cartridge loading, room preparation, GPU transfers and gameplay are outside the timed interval. These results describe one-time loading work. Frame rate and power draw need separate measurements on the target device.

#### Sharing animation poses during loading

The [model loader](models.cpp) reads the sampling intervals for the translation, rotation and scale channels when it builds the first pose. In the current stepped decoder, every interval is a power of two. Frames within the shortest interval therefore share one pose if the shapes and materials stay fixed. Bloopers, kelp, Cheep Cheeps, Cheep Chomp and net-climbing Koopas use this path. Vulkan receives the same mesh tables and per-frame pose selections.

A Linux x86-64 Callgrind comparison forced one build per frame for the baseline, then enabled sharing. The vertex, index and pose tables matched byte for byte and every frame selected the same pose. Counts cover only the affected animation loading loops.

| Models loaded | Pose builds before → after | CPU instructions before → after | Reduction |
| --- | ---: | ---: | ---: |
| World 3-3 | 181 → 94 | 18,438,174 → 8,494,079 | 53.9% |
| World 1-1 through the start of 3-3 | 405 → 303 | 72,413,289 → 59,085,916 | 18.4% |

These figures describe one-time CPU work. Gameplay frame time, GPU time and power consumption need separate measurements on the target device.

### World 3 Tower climbing nets

Press Enter after clearing World 3-2 or load course slot `3-8` directly. Jump onto the centre pipe and hold Down to launch. Hold Up on the way down to grab a net. Jump between the first three nets. When the player is fully inside the wide panel, press Run to turn it and keep holding Up and Run to climb the other side. Jump straight up, then steer right while holding Up to grab the net above the red Koopa.

For the full clear, cross the low corridor in the third room and jump right. Brake on the platform, jump left onto the narrow ledge, then jump again to reach the upper walkway. Run left and press Up at the large door. Stay on the centre platform above the water. Stomp Bowser Jr. as he turns, let the rebound carry you right, then ground pound his faster return.

```sh
build/linux/course/g3_course --rom "$rom" --play --route tower3 --frames 3957 --headless
build/linux/course/g3_course --rom "$rom" --play --route tower3-run --frames 68854 --headless
build/linux/course/g3_course_core_tests --benchmark-tower3 "$rom"
build/linux/course/g3_course_tests --verify-tower3 "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-tower3-run "$rom" --scale 1
```

Use these shorter runs to isolate the climb and the first two doors.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 3-8
build/linux/course/g3_course --rom "$rom" --play --route fence --frames 600 --headless
build/linux/course/g3_course --rom "$rom" --play --route fence-run --frames 65497 --headless
build/linux/course/g3_course_core_tests --benchmark-fence "$rom"
build/linux/course/g3_course_core_tests --benchmark-dodge "$rom"
build/linux/course/g3_course --rom "$rom" --play --route doorway --frames 1600 --headless
build/linux/course/g3_course --rom "$rom" --play --route doorway-run --frames 66497 --headless
build/linux/course/g3_course_core_tests --benchmark-doorway "$rom"
build/linux/course/g3_course_tests --verify-doorway "$rom" --scale 4
build/linux/course/g3_course_tests --verify-doorway-run "$rom" --scale 1
build/linux/course/g3_course --rom "$rom" --play --route loft --frames 2240 --headless
build/linux/course/g3_course --rom "$rom" --play --route loft-run --frames 67137 --headless
build/linux/course/g3_course_core_tests --benchmark-loft "$rom"
build/linux/course/g3_course_tests --verify-loft "$rom" --scale 4
build/linux/course/g3_course_tests --verify-loft-run "$rom" --scale 1
build/linux/course/g3_course_tests --verify-fence "$rom" --scale 4
build/linux/course/g3_course_tests --verify-dodge "$rom" --scale 4
build/linux/course/g3_course_tests --verify-dodge-run "$rom" --scale 1
python3 renderer/course/benchmark.py --rom "$rom" --route dodge --scale 1 --compare-submissions --runs 3
```

| Route | Starts in | Updates | Coins | Star Coins | Extra lives |
| --- | --- | ---: | ---: | ---: | ---: |
| `fence` | 3-8 | 600 | 0 | 0 | 0 |
| `fence-run` | 1-1 | 65,497 | 93 | 15 | 3 |
| `dodge` | 3-8 | 700 | 0 | 0 | 0 |
| `dodge-run` | 1-1 | 65,597 | 93 | 15 | 3 |
| `doorway` | 3-8 | 1,600 | 0 | 0 | 0 |
| `doorway-run` | 1-1 | 66,497 | 93 | 15 | 3 |
| `loft` | 3-8 | 2,240 | 0 | 0 | 0 |
| `loft-run` | 1-1 | 67,137 | 93 | 15 | 3 |
| `tower3` | 3-8 | 3,957 | 0 | 0 | 0 |
| `tower3-run` | 1-1 | 68,854 | 93 | 15 | 3 |

After the red Koopa, climb down and left. Use the small ledge to jump onto the centre net. Line up with the one-tile opening, jump through it and run left. Climb behind the Star Coin, jump onto the brick and head to the upper left door. Press Up while standing still to enter.

The doorway routes stop at (49.47, 1864) in view 2 with 470 seconds left. The player stays behind the mesh through the transfer. A return through the same door leads back to view 0. Neither route reaches the checkpoint. The 1,600 inputs include the door animations. The level clock pauses for 238 updates, so the last zero-based scene tick is 1,361.

To follow `loft`, climb up the back of the next net. Move left before jumping past the descending green Koopa. Jump right to the upper net, climb toward the ledge, then leap right and brake before pressing Up at the door. This exit puts the player on the floor in front of the net in view 3. The patrols start moving one update before the clock resumes. A fresh jump works on the next update. Turning right from a standstill takes three updates, even after waiting. Both loft routes stop at (1064, 1120) with 459 seconds left, before the checkpoint.

Use `--benchmark-loft` for CPU timings of the final 2,240 updates and the full 67,137-update run. The Vulkan tests compare the incremental renderer with a full redraw on every update. The [melonDS comparison](../play/README.md#world-3-tower-climbing-nets) uses the same tower inputs.

Use `--benchmark-doorway` to isolate these 1,600 updates in the CPU report. The complete run includes all 66,497 updates. The renderer reuses the opening and closing poses on both sides of the door. Placed coins use the existing sprite atlas. The loader marks nearby cells in the pickup index so distant coins require no individual collision tests.

Use `--benchmark-dodge` to measure CPU time per update for simulation alone and for simulation plus scene preparation. The `dodge` row isolates the final 700 updates. The total includes all 65,597 updates and excludes Vulkan submission and presentation.

The fence routes stop at (1360, 2248) with 487 seconds left. The dodge routes add 100 updates and reach (1382.5, 2088) with 485 seconds left. Neither reaches the checkpoint. The [cartridge comparison](../play/README.md#world-3-tower-climbing-nets) covers the panel turn and the jump past the red Koopa. The [simulation tests](core_tests.cpp) hash the player position, velocity, form, coins, Star Coin count and timer on every update. They also cover climbing into a wall, reattaching after a jump into a ceiling and touching a spark on the near side.

[Course loading](course.cpp) finds the two panel pivots and attaches sparks whose collision boxes fit inside a panel. The [C++ simulation](movement.cpp) uses the cartridge's contact probes and fixed-point projection during the 64-step turn. [Vulkan](../shaders/actor.vert) projects a six-vertex strip on the GPU. The strip stays resident and a stationary panel needs only a horizontal scale of +1 or −1. The [redraw bounds](../include/g3/actors.hpp) include the magnified near edge.

Only the centre pipe launches the player. The side pipes have solid rims. The launch camera keeps the native viewport while the DS zooms out. The winged block and alternate paths still need work. The standalone player renders the gameplay screen in full at 4:3.

#### World 3 Tower clear

`tower3` extends `loft` by 1,717 updates. The [course loader](course.cpp) indexes usable doors by position because the arena door sits in view 3 even though its arrival metadata names view 0. The [simulation](movement.cpp) preserves facing on the standing exit, follows the drop into area 2 and uses the faster attack speeds from the [original movement tables](../../src/ov028/koopa_jr.cpp). After the first hit the chase speed doubles to two pixels per tick. Both routes finish at (385.73, 448) with 22,050 time bonus points.

The [native tests](core_tests.cpp) check the door timing, the first hit at update 3,133, the finishing hit at 3,350 and the clear at 3,956, counting from zero. A second input sequence jumps three updates earlier, rebounds to the left and tests the plunge into the water. The [melonDS reference](../play/README.md#world-3-tower-climbing-nets) supplies the player and patrol checks. The Vulkan comparisons use a full native redraw as their reference.

The [model cache](models.cpp) decodes the eight water frames once and bakes the three opacity settings into separate GPU texture banks. The tower and sewer have different crests but identical bottom colors after five-bit alpha rounding. They reuse the same submerged quad and the same strip indices. The camera can scroll across the 320-pixel arena without rebuilding the surface geometry.

Seven horizontal climbing Koopas patrol the entrance room. The second room has seven horizontal and four vertical patrols. The [loader](course.cpp) finds both ends of each net once. The [simulation](movement.cpp) uses these bounds to reverse at the bottom and switch sides at the top. Both speeds share a 21-step jump arc. Contact changes sides before the shell rotates into view.

The [model cache](models.cpp) prepares 83 poses at load time. The horizontal walk, vertical climb, windup and jump use 25, 30, 15 and 13 poses respectively. Both colours and both sides of the net share the same geometry and 4-bit texture. Vulkan rotates the visible instances and selects their palettes. For a direct start in course 3-8, the new clips add 467,856 bytes of resident vertices. The actor index buffer stays at 51,618 bytes.

The [tests](core_tests.cpp) compare 4,222 visible patrol samples with the USA cartridge replay through `loft`, including fractional position, facing, angle, collision side, visible side and animation phase. Alternate inputs test the lethal straight climb, repeated turns while the player waits and the first camera scroll after exiting. Enemies carried by moving panels and other attacks on the climbers still need separate checks.

#### All three Star Coins in World 3 Tower

The `tower3-stars` replay starts Small with a Mushroom in reserve. It takes the right door to the timed red platforms, reaches the upper corridor from the opposite side and clears the boss in 5,812 updates.

```sh
build/linux/course/g3_course --rom "$rom" --play --route tower3-stars --scale 4
build/linux/course/g3_course_tests --verify-tower3-stars "$rom" --scale 4 --compact
```

1. After the cannon launch, cross to the net on the left. Wall jump twice for the first coin and drop to the middle cannon.
2. Flip the wide net, cross behind the sparks and flip it again. Stay on the front face for the second coin. Retrace the path through the narrow gap. Press R to release the Mushroom and catch it below the right net.
3. Break through the three rows of bricks and take the right door. Jump onto the ledge above the spikes on the left, then jump again to press the switch. Climb from the red platforms onto the nets. Jump off the highest red ledge before it disappears. Wall jump from the left side to reach the third coin above the door.

The [input sequence](world_three_stars.hpp) releases the reserve before update 2,190, counting from zero. This action is separate from the movement masks printed by `--print-inputs`. The switch activates at 3,253 and expires at 3,793. Only these two updates change the 29 platform tiles. The simulation reserves space on room entry for the entire batch plus eight ordinary tile changes.

The [loader](course.cpp) chooses the net type from the authored actor in each view. The [renderer](models.cpp) keeps the wide strip, small frame and climbing Koopas in separate texture banks so the door transition can reuse the loaded models. The [tests](selector_tests.cpp) also check the 22-step frame turn, spike damage, platform reset on restart and progression into World 3-3.

### World 3-2 rocking mushrooms

Press Enter after World 3-1 or start World 3-2 directly. Run across the first three mushrooms and make a short hop under the bricks. After the checkpoint, jump as the Goomba drops, then cross the pulleys. Let the first traveling mushroom carry you toward the next set of platforms. Brake on the second mushroom and time the last jump to clear the flying Koopa.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 3-2
build/linux/course/g3_course --rom "$rom" --play --route skyway --frames 2899 --headless
build/linux/course/g3_course --rom "$rom" --play --route skyway-run --frames 64897 --headless
build/linux/course/g3_course_core_tests --benchmark-skyway "$rom"
build/linux/course/g3_course_tests --verify-skyway "$rom" --scale 4
```

| Route | Starting course | Updates | Coins | Star Coins | Extra lives |
| --- | --- | ---: | ---: | ---: | ---: |
| `treetops` | 3-2 | 740 | 3 | 0 | 0 |
| `treetops-run` | 1-1 | 62,738 | 85 | 14 | 3 |
| `skyway` | 3-2 | 2,899 | 11 | 1 | 0 |
| `skyway-run` | 1-1 | 64,897 | 93 | 15 | 3 |

The checkpoint routes stop at (1892, 480) with one stomp and 384 seconds left. The normal flag routes use the same opening, collect the middle Star Coin and finish at (5320, 480) with two stomps, 800 flagpole points, 17,250 time bonus points and no deaths. The linked runs carry the previous courses' counters. The [melonDS comparison](../play/README.md#world-3-2-rocking-mushrooms) replays the same buttons and excludes map travel.

The [course loader](course.cpp) selects seven rocking mushrooms and two traveling mushrooms in this view. They share the existing Vulkan cap and stem models. The [simulation](movement.cpp) measures each contact on the previous surface and carries the rider to the corresponding point on the new one. On pulleys, the next step still uses the angle at contact. Tile pickups happen before the carry.

Travel starts when a rider lands. A cap accelerates to one pixel per update, then reverses at a wall below the visible playfield. The local random stream starts at the USA replay's room entry. Both the direction of the next swing and the sound choice on a chained jump consume draws, even with audio disabled. Other entry histories can produce different swings. Enemy activation uses the cached camera column from the checkpoint route, including the red Koopa that turns just outside the view.

The [CPU tests](core_tests.cpp) check fixed-point position, velocity, form, coins, Star Coin count and clock against USA frames 85,122–88,020 inclusive. The camera comparison covers both axes except for 184 victory frames when the port keeps the full view while the DS zooms in. Separate cases check the contact limits for a rising stomp, a platform reversal, a waiting patrol and a mistimed jump into a flying Koopa.

The [Vulkan test](tests.cpp) compared every output pixel to a full native redraw at 1× and 4× actor scale. Both used 840,338 terrain workgroups over 2,899 updates, down from 2,226,432 for full redraws. The linked 1× run skipped 5,471 unchanged frames. These counts measure submitted work. Hardware timing, energy use and visual parity with the DS need separate tests.

#### All three Star Coins in World 3-2

In `skyway-stars`, brake over the pipe after the checkpoint and hold Down. Cross the rocking mushrooms in the lower room for the first Star Coin and take the ceiling pipe back. The trip changes the timing of the platforms on the way to the next two coins. This route starts Small with an empty reserve and reaches the normal flag in 3,440 updates with two stomps and ten regular coins.

```sh
build/linux/course/g3_course --rom "$rom" --play --route skyway-stars
build/linux/course/g3_course_tests --verify-skyway-stars "$rom" --scale 4 --compact
```

### World 3-2 secret exit

Jump from the first traveling mushroom and hold Up under the rightmost ceiling pipe. Cross the cloud floor, tap Jump to land on the P Switch, then jump onto the pipe on the right. Brake before the wall and hold Down. Cross the rocking mushrooms to the red flag. Press Enter after the clear to continue to [World 3-B](#world-3-b-pipe-maze), slot `3-5`.

```sh
build/linux/course/g3_course --rom "$rom" --play --route skyway-secret --scale 4
build/linux/course/g3_course_tests --verify-skyway-secret "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-skyway-secret "$rom" --scale 4 --compact
python3 renderer/course/benchmark.py --rom "$rom" --player build/linux/course/g3_course --route skyway-secret --scale 1 --runs 4 --skip-unchanged
```

The [replay](skyway_secret.hpp) shares the first 1,135 inputs with `skyway`. It finishes in 2,751 updates with the middle Star Coin, seven coins, two stomps, 400 flagpole points, 17,950 time bonus points and no deaths. The [loader](course.cpp) matches pipe mouths by position. Entry 6 is physically in view 0 even though it names view 2 for arrivals. The [regression test](core_tests.cpp) checks both camera handoffs, all 104 P Switch tiles and their restoration when leaving the cloud room.

The [melonDS replay](../play/README.md#world-3-2-secret-exit) reaches the castle on the same update. The player still moves differently on the cloud and rocking mushrooms. Other bonus paths, enemy interactions, later music cues and audio playback need further work.

### World 3-1 beach and underwater opening

Press Enter after the World 2 castle clear or start directly on the beach. Run right, jump onto the green pipe and hold Down to enter it. Underwater, hold a direction and tap Jump for each stroke. Release Jump to sink faster. Past the currents, stay below the blocks and swim up to the last pipe in the ceiling. Hold Up to enter it, then run right to the flagpole.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 3-1 --scale 4
build/linux/course/g3_course --rom "$rom" --play --route shore --headless
build/linux/course/g3_course_core_tests --benchmark-shore "$rom"
build/linux/course/g3_course_tests --verify-shore "$rom" --scale 1
build/linux/course/g3_course_tests --verify-shore "$rom" --scale 4
build/linux/course/g3_course_tests --verify-shore-run "$rom" --scale 1
build/linux/course/g3_course --rom "$rom" --play --route shoal --headless
build/linux/course/g3_course_core_tests --benchmark-shoal "$rom"
build/linux/course/g3_course_tests --verify-shoal "$rom" --scale 4
build/linux/course/g3_course_tests --verify-shoal-run "$rom" --scale 1
build/linux/course/g3_course --rom "$rom" --play --route jets --headless
build/linux/course/g3_course_core_tests --benchmark-jets "$rom"
build/linux/course/g3_course_tests --verify-jets "$rom" --scale 4
build/linux/course/g3_course_tests --verify-jets-run "$rom" --scale 1
build/linux/course/g3_course --rom "$rom" --play --route coast --headless
build/linux/course/g3_course_core_tests --benchmark-coast "$rom"
build/linux/course/g3_course_tests --verify-coast "$rom" --scale 4
build/linux/course/g3_course_tests --verify-coast-run "$rom" --scale 1
build/linux/course/g3_course_tests --verify-swim-hit "$rom" --scale 4
build/linux/course/g3_course_tests --verify-chomp "$rom" --scale 4
```

| Replay | Start | Updates | Clears | Coins | Star Coins | Extra lives |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| `shore` | World 3-1 | 600 | 0 | 0 | 0 | 0 |
| `shore-run` | World 1-1 | 57,770 | 15 | 78 | 14 | 3 |
| `shoal` | World 3-1 | 1,800 | 0 | 1 | 0 | 0 |
| `shoal-run` | World 1-1 | 58,970 | 15 | 79 | 14 | 3 |
| `jets` | World 3-1 | 3,000 | 0 | 2 | 0 | 0 |
| `jets-run` | World 1-1 | 60,170 | 15 | 80 | 14 | 3 |
| `coast` | World 3-1 | 4,828 | 1 | 4 | 0 | 0 |
| `coast-run` | World 1-1 | 61,998 | 16 | 82 | 14 | 3 |

The `shore` route ends mid-stroke at (328, 440) in area 2 with 293 seconds left. The `shoal` route follows the same opening, sinks below the first school and passes over the next one. It ends at (1320, 392) with the checkpoint active and 266 seconds left. The `jets` route then collects a second moving coin and swims through the currents. It ends at (2632, 490) with 239 seconds left.

The `coast` route continues under the blocks, collects two more moving coins and returns to the beach in area 1, view 1. The camera switches to the destination one update before the player during the pipe wipe. The flag awards 400 points and the time bonus adds 10,650. The course ends at (488, 224) with no deaths. The port keeps the playfield visible during the 184 updates when the original zooms in for the victory animation.

The Vulkan checks compare every output pixel with a full native redraw. On Linux x86-64 with Mesa llvmpipe and synchronization validation, the two paths agreed throughout these replays. The group counts measure terrain dispatch work. They do not measure frame time or energy.

| Replay | Internal scale | Unchanged frames skipped | Terrain groups dispatched | Full redraw groups |
| --- | --- | ---: | ---: | ---: |
| `coast` | 1× and 4× | 282 | 1,519,282 | 3,707,904 |
| `coast-run` | 1× | 5,396 | 17,671,589 | 47,614,464 |

The [portable checks](core_tests.cpp) compare fixed-point player state and camera position over all 3,000 updates against the USA replay. They also check the random stream and 4,155 visible bubble placements after the checkpoint. They check the first five placed fish and all five generated spawns. Three alternate approaches hit a large fish on update 445, a replacement fish on update 991 or a large fish near the floor on update 1,665. [Paired timing](../play/README.md#world-3-1-beach-and-underwater-opening) uses the same input sequence from a fresh save.

Two alternate swim routes exercise [the original player’s transition rules](../../src/ov010/slot_player.cpp). A strike from below against a brick or item block stops the ascent. The next update applies a downward impulse before water drag. An ordinary ceiling still just stops the ascent. A Jump press on the first update after landing switches the swimmer to walking on the seabed. Release Jump and press it again to swim up.

#### All three Star Coins in World 3-1

The `coast-stars` replay starts Small with a Mushroom in reserve. Take the downward pipe on the seabed to find the first Star Coin among the fish. Swim up the exit pipe, turn back to draw Cheep Chomp down and release the Mushroom with R. Catch it just past the second Star Coin. As Super Mario, break a brick from below, swim into the alcove for the third coin, then drop through the gap to escape. The normal flag ends the replay after 6,558 updates, four pipe transfers and twelve regular coins.

The replay releases the reserve before update 3,810, counting from zero. This action is separate from the movement buttons printed by `--print-inputs`. For manual play, bring a Mushroom in your native progress file. Both underwater rooms use the existing kelp animation and camera culling, with six plants along the main path and two in the bonus room.

```sh
build/linux/course/g3_course --rom "$rom" --play --route coast-stars
build/linux/course/g3_course_tests --verify-coast-stars "$rom" --scale 4 --compact
```

#### Cheep Chomp pursuit in World 3-1

The passage contains three [Cheep Chomp](../../src/ov046/bakubaku.cpp) placements. Only one can be active at a time. The fish patrols, follows the swimmer within 120 pixels and starts a bite within 80 pixels. It locks its heading partway through the animation. After a miss it glides for 90 updates before turning to pursue again. The `coast` clear escapes two bites and reaches the overhead pipe.

The [portable simulation](movement.cpp) reads the mouth position from a table that the [model loader](models.cpp) builds from the ROM's bite animation. The game uses the previous pose for contact. A grab freezes the timer and pulls the player toward the mouth. The renderer hides the player as the mouth closes. The fish keeps moving for 65 updates after the swallow. The native player retries at the underwater checkpoint on the update where the original deducts a life.

| USA replay | Grab | Player hidden | Swallow | Death starts | Checkpoint retry |
| --- | ---: | ---: | ---: | ---: | ---: |
| Strike a brick and keep swimming | 3,302 | 3,304 | 3,315 | 3,380 | 3,500 |
| Land under the exit pipe | 4,210 | 4,212 | 4,229 | 4,294 | 4,414 |

Updates start at zero on the beach. The [CPU tests](core_tests.cpp) compare player state and camera coordinates through the last update before each retry. They also check the fish's position, pitch, yaw and animation progress on both catches and the escape. The [Vulkan test](tests.cpp) `--verify-chomp` compares every pixel on the brick route against a full native redraw through the retry, for 3,501 updates.

Only levels with Cheep Chomp load its two animation clips. [The actor vertex shader](../shaders/actor.vert) pitches and turns the resident mesh. During a turn the two scale fields carry yaw cosine and sine, keeping the instance size unchanged. [Actor coverage](../include/g3/actors.hpp) includes the model's depth when calculating which screen tiles to redraw. The CPU can resolve captures without GPU readback.

The separate `--verify-swim-hit` test continues the last stroke pattern into a fish on update 3,033. The player pauses for 31 updates, rises and sinks. The [DS player code](../../src/ov010/slot_player.cpp) checks depth after moving the player two pixels up. At least 32 pixels below the surface, the launch speed is three pixels per update and the fall speed caps at one. The portable tests compare movement and camera coordinates through the update where the DS deducts a life. The native player retries directly at the underwater checkpoint on update 3,142. It skips the return to the world map.

Only courses with water load the two extra player clips. The player holds the first clip’s last key until launch. All animated channels of the second clip advance once every four updates. The renderer bakes the 44 distinct poses once and selects the corresponding mesh during play. The test compares automatic Vulkan draws with a full redraw through the checkpoint reset.

On room entry the simulation selects the camera rules and collision probes. It also checks which moving platforms and enemies the room can spawn, including lifts that first appear offscreen. During play it skips inactive groups. Actors advance once in contact order. If one disappears, later survivors move into the gap in that same pass. This preserves projectile hits, coin pickups and the order of random draws. Wall probes in the same tile share a lookup.

The beach has its own waterline and opacity. It [shares the animated strip](#drawing-deep-water-with-a-flat-color) with the earlier pools. A texture offset selects the precomputed opacity and frame, and the index range selects the matching tint. The [sea layers](../../src/ov010/scrolling_quad_grid.cpp) set the entire cave underwater. The port skips surface physics and wave draws there. [Small](../../src/ov025/pukupuku.cpp) and [large](../../src/ov067/big_pukupuku.cpp) Cheep Cheeps share resident animation poses within each size. Only nearby fish advance and test for collisions.

Each [rectangular generator](../../src/ov025/pukupuku_creator.cpp) counts eight updates inside its zone, then checks for a free slot every 31 updates. The native runtime reserves space for two children per generator on room entry. A child reuses the small fish poses. Leaving the active area or taking a hit frees its slot. Missing zone references are ignored. Generators and moving coins share a local random stream initialized from the clean USA replay at room entry. Other playthroughs can diverge because the port does not yet model every consumer of the shared DS random stream.

The two [moving coins](../../src/ov010/coin.cpp) near the checkpoint travel diagonally. Collision checks use the previous position of each coin and the player's current swim probes. The port retains fractional coordinates until the pickup test. Vulkan draws the spinning coin and its alternating shimmer from resident sprite textures. The two extra textures occupy 2 KiB in the existing texture bank.

Farther along the swim, a trail starts with one diagonal coin. On each of the next two updates it releases a child at a shallower angle. The [original coin routine](../../src/ov010/coin.cpp) measures those offsets from the spawn point. The port reserves room for the entire trail on entry and adds the children after moving existing coins. Each child stays at its initial position for one update.

The seven [pipe currents](../../src/ov087/water_current.cpp) in area 2 push the player up or down. The simulation checks contact before the player moves, then uses the new distance from the pipe to adjust vertical speed for the next update. Active jets share the random stream with the fish and coins. Every 16 updates each jet picks a new bubble position and drift phase. Keeping the last three pairs takes six bytes per jet and covers the 40-update lifetime of a bubble.

The renderer skips plumes outside the view and computes each visible bubble's displacement from its age. Only the final draw position loses the fractional bits, following the [DS sprite placement code](../../src/main/main_oam_entries.cpp). The original 16×16 sprite has a transparent border. Vulkan reuses one 8×8 indexed texture for every bubble. Comparing the two sprite sizes across all 3,000 updates gave identical native frames at 1× and 4×.

Trimming the transparent border also avoids draws near the screen edges. These historical counts cover the whole `jets` replay at 1×, including all other actors, before automatic batching began skipping individual offscreen meshes. Terrain work falls because the smaller sprites leave fewer tiles to restore when they move.

| Bubble texture | Bubble draws | All actor draws | Actor upload bytes | Terrain workgroups |
| --- | ---: | ---: | ---: | ---: |
| 16×16 | 4,254 | 14,700 | 326,980 | 1,058,045 |
| 8×8 | 4,155 | 14,601 | 326,304 | 1,048,240 |

The incremental Vulkan tests compare every pixel with a full redraw of the same native scene. These counts include the pipe transition. Both 1× and 4× produced the same workgroup counts for each route starting on the beach.

| Replay | Unchanged frames in paced play | Terrain workgroups | Full redraw workgroups |
| --- | ---: | ---: | ---: |
| `shore` | 110 | 124,397 | 460,800 |
| `shore-run` at 1× | 5,224 | 16,276,703 | 44,367,360 |
| `shoal` | 110 | 556,973 | 1,382,400 |
| `shoal-run` at 1× | 5,224 | 16,709,279 | 45,288,960 |
| `jets` | 110 | 1,048,240 | 2,304,000 |
| `jets-run` at 1× | 5,224 | 17,200,547 | 46,210,560 |
| `--verify-swim-hit` | 117 | 1,062,991 | 2,413,056 |

Headless timing submits every frame. The window can skip unchanged frames while still running the simulation.

On the 1× headless `shoal-run` replay, [cb22d39](https://github.com/Parm-1/nsmbds-remaster/commit/cb22d391e1c93af324c1cb2368ab0c26d94679c4) sent 7,161,844 workgroups through the foreground path. Testing the two camera positions separately reduced that to 7,012,191, a 2.1% drop. The total number of terrain workgroups fell by 1,182. These counts measure shading work. Frame time and power use depend on the device.

To reproduce the comparison, run this command on each build and subtract `empty_foreground_groups` from `terrain_groups`.

```sh
build/linux/course/g3_course --rom "$rom" --play --route shoal-run --headless --scale 1 --timestamps
```

Two shorter tests branch after the checkpoint. Holding Right collects a moving coin on update 1,815. Two extra strokes pass above it. Underwater lighting and plants still need work.

### Compare with the original game

The [paired benchmark](../play/README.md#benchmark-on-a-linux-gpu) replays the same inputs in both programs. To inspect one active-low 12-bit DS button mask per tick without loading the ROM or starting Vulkan, use `g3_course --print-inputs --route finish`.

Use `--native-route hall`, `--native-route bridge` or `--native-route castle-stars` in the paired benchmark to measure the castle hall separately. The DS player still replays the preceding courses before timing starts at DS frame 30,229. The native player starts at the hall entrance with fresh counters.

| Route | Ticks | Final position | Form | Regular coins | Stomps | State checksum |
| --- | ---: | --- | --- | ---: | ---: | --- |
| `hill` | 1,017 | 2047, 480 | Super | 16 | 1 | `0f4bc63a` |
| `damage` | 1,293 | 2372, 481 | Small | 17 | 2 | `15870318` |
| `triple` | 1,293 | 2372, 481 | Super | 16 | 1 | `68d5fc6c` |

These checksums cover fixed-point X and Y, form, regular coins and Star Coin count at every tick. All three sequences match fresh runs of the USA game from input frame 4,200. Each collects the first Star Coin. `hill` ends just before the hit on `damage`. The hit triggers a 40-tick power change and two recovery ticks. A second stomp leads to the hidden block. The coin counts after the rise animation. Holding jump on ticks 1,012 through 1,027 instead gives the `triple` route used to start both castle runs.

The three longer World 1-1 checks add both velocity components and the fixed-point clock to each sample. The route starts four clock updates after the level timer begins. During a clean boot, the DS has no player object on ticks 1,369 and 1,782 for `pipe` and `finish`, or 1,369 and 1,831 for `stars`, counting from zero. The checksum omits those two ticks. The controller stream still includes them.

| Route | Input ticks | Player samples checked | Final position | Regular coins | State checksum |
| --- | ---: | ---: | --- | ---: | --- |
| `pipe` | 1,932 | 1,930 | 3336, 451 | 26 | `0cfdba7e` |
| `finish` | 2,725 | 2,723 | 4248, 480 | 29 | `eb764437` |
| `stars` | 3,116 | 3,114 | 4248, 480 | 32 | `34f9e115` |

The relay adds a World 1-2 checksum of `aec66196` over all 2,956 ticks, from DS frame 8,306 through 11,261 inclusive. The first course uses the `stars` checksum above. The two checks cover 6,070 player samples across 6,072 gameplay ticks. The remaining two ticks have no player object during World 1-1 room loads. The DS movie adds 990 ticks for the map and course entry. The paired benchmark excludes those ticks in both programs.

The `relay-secret` replay pairs the same 1-1 clear with DS frames 8,306 through 11,874 from a fresh USA boot. The [player-state check](core_tests.cpp) covers 3,568 samples in 1-2 (checksum `62d1bd2f`). Frame 11,142 has no DS player during the pipe transfer. The native test still checks the destination on that frame. Position, velocity, form, regular and Star Coin counts and the fixed-point countdown match across 6,682 samples in both courses combined. The separate scene counter differs during 1-1 and runs one tick behind the DS for 42 updates during the 1-2 power-down. These checks leave animation timing and pixel accuracy open.

The `canopy` route extends that replay with another 989 map ticks and DS frames 12,251 through 14,051. The [portable test](core_tests.cpp) checks the World 1-3 player state checksum `cb8b7e12` over all 1,801 frames. In total the three courses have 7,871 samples across 7,873 gameplay ticks.

The `summit` replay uses the same map transitions. Its final segment covers DS frames 12,251 through 14,623 inclusive. The World 1-3 checksum `56062ab5` covers fixed-point X and Y, power form, coin count, Star Coin count, both velocity components and the course clock on every tick. The input checksum across all three courses is `447a1a83`. These checks cover the recorded paths. They do not establish visual identity or every possible interaction.

The `tower` route adds a 1,033-tick map transition and measures DS frames 15,657 through 17,387 inclusive. The full input checksum is `db8ae23e`. The tower state checksum `57b152c0` matches all 1,731 ticks replayed from tower entry. In the clean-boot check, the DS sample at zero-based tower tick 384 repeated the previous position and velocity while its clock advanced. The next sample and the remaining ticks matched the native run. The clean-boot checksum was `3c800fe0`. The portable test uses the tower-entry reference.

The `ascent` route extends the same DS segment through frame 18,437 inclusive. Its input checksum is `e71b99fc`. All 2,781 tower ticks match the tower-entry replay with state checksum `d205cfb3`. The clean boot differs on the same single sample, giving `297d7013`. After removing the map transitions, the DS and native checkpoints activate on zero-based ticks 4,538, 7,274 and 10,987 in World 1-2, World 1-3 and the tower. The underground detour bypasses the World 1-1 flag.

The `vault` route measures DS frames 15,657 through 18,777 for the tower. The input checksum is `8b7debf2`. The tower-entry replay and native run agree on all 3,121 player samples, including the two door transitions, with state checksum `52a50dee`. The clean boot differs at tower tick 384 as above and gives `7a5fc94e`. A separate test jumps from the wall at tower tick 2,580 and checks the next 55 samples through landing against `d6ecbee7`. A 322-tick continuation in the portable test climbs to the high Star Coin after the return door. All 3,443 tower samples match the tower-entry replay with checksum `9748d9b8`. This leaves the player with all three tower Star Coins and 11 regular coins. The `spire` benchmark includes that continuation.

The `tower-passage` comparison uses DS frames 15,657 through 21,257 inclusive. Its input checksum is `a9db759b`. The original game enters with 78 coins, so compare the change in the coin counter modulo 100. Position, velocity, form, coin counts and countdown agree on 5,600 of 5,601 updates. The single difference is the repeated sample at tick 384 on the common climb. The [core test](core_tests.cpp) checks the passage from tick 2,924 through 4,064 against checksum `d1b0259f` with fresh native counters.

The `spire` route measures DS frames 15,657 through 20,196 inclusive for the tower. The input checksum is `a5bcf7fd`. The tower-entry replay and native run agree on all 4,540 player samples with state checksum `c69d9ed0`. The clean boot repeats the previous position and velocity at tower ticks 384 and 4,121 while advancing the clock. The next sample matches again in each case. Its checksum is `92d17000`. A second test holds Down through landing, then turns left. Its 4,551 samples give `707d2c60`.

The `duel` route measures DS frames 15,657 through 21,728 inclusive for the tower. The input checksum is `20ed5f41`. The native tower checksum is `fe7fd3b1`. The clean boot has the same two earlier differences as `spire` and no readable player at tower tick 4,705 during the area change. Across the 1,531 readable samples from pressing Up through the clear, position, velocity, form, coin counts and clock agree with the DS replay. This segment gives `45d93894`. The boss's fixed-point X and Y agree on all 1,365 samples from tick 4,707 onward, giving `83d3bced`. These checks cover the measured route. The separate pixel test compares two rendering paths within the port.

The `ridge` route adds DS frames 23,255 through 25,290 inclusive. Its input checksum is `67989659`. All 2,036 additional samples of position, velocity, form, regular coins, Star Coin count and fixed-point clock match a clean boot of the USA ROM. The checksum for this segment is `a84a8017`. The hopping Koopa’s position and velocity match for ticks 440 through 494, including the transition to walking on tick 493 (`9426d275`). Moving the jump one tick earlier causes a lethal side hit (`abc9a434` through tick 493). These checks apply to the recorded input sequences.

The `sky` replay adds DS frames 26,397 through 29,004 inclusive after 1,106 map and entry ticks. The complete native input checksum is `837ca492`. All 2,608 samples from World 1-5 match the clean boot for fixed-point X and Y, velocity on both axes, form, regular coins, local Star Coin count and fixed-point time remaining. Both traces give `31ceb056`. The two stomps on walking Koopas at local ticks 445 and 469 change the vertical velocity on the contact tick. This check covers the recorded route. The earlier tower timing differences still apply, and the trace does not compare images.

The `castle` replay adds DS frames 30,229 through 32,216 inclusive after 1,224 map and entry ticks. Its native input checksum is `4f32eabd`. The port matched the clean boot on all 1,988 castle samples for fixed-point X and Y, velocity on both axes, form, regular coins, local Star Coin count and time remaining (`adacbbef`). The camera's left and top coordinates in pixels also matched (`8f371c9a`). These checks include the horizontal push from a descending spike and the bounce off the final Dry Bones. The earlier tower differences still apply.

The reference uses a fresh save and the menu inputs in [benchmark.py](../play/benchmark.py). Loading a mid-level emulator state can change the timing by a tick. The `stars` detour checks the second Star Coin on tick 1,681, the third on tick 2,149 and a stomp on tick 2,241.

#### Castle hall image comparison

The simulation and camera checks above compare game state. The DS and native player can display that state at different times. To compare the visible images, a separate test captured the top LCD from a clean boot of the USA game in melonDS software mode on each of the 1,988 hall ticks. Native playback used the same controls and the 41 coins carried over from World 1-5. The isolated `hall` benchmark starts with fresh counters, so its HUD differs.

The table counts exact RGB matches at 256 × 192. The last DS frame is 32,216, with top and bottom screen checksums `ade723c3` and `7c7657df`. Verifying the endpoint matters because the lava keeps moving while the player stands still.

| Samples | Indexed texture | RGBA8 texture |
| --- | ---: | ---: |
| Same tick, all 1,988 frames | 37.71% | 39.07% |
| Native image two ticks earlier, all 1,986 overlapping frames | 73.03% | 77.70% |
| Last frame, same tick | 42,390 / 49,152 | 44,748 / 49,152 |

Across the same 1,976 interior DS frames, comparing offsets from six ticks earlier through six later gave the most matches at two ticks earlier. The offset is only for analysis. The player continues to render the current simulation tick. At the same tick, the new texture increased the exact match count on every frame. All 9,161,259 changed pixels fell in the bottom 22 rows. Wave positions, particle effects and counters still differ from the DS.

### Read the counters

| Field | Meaning |
| --- | --- |
| `frames` | Simulation ticks |
| `rendered_frames` | New GPU submissions |
| `reused_commands` | Submissions that replayed a recorded Vulkan command buffer with current frame data |
| `recorded_commands` | Fresh scene recordings, calculated by `benchmark.py` as `rendered_frames - reused_commands`. This excludes separate presentation commands |
| `recorded_pct` | Percentage of submitted frames that needed a fresh scene recording. The benchmark omits this when no frame was submitted |
| `actor_cache_hits` | Submissions that reuse a rasterized actor layer |
| `actor_retention` | 1 when retained actor clears are enabled |
| `partial_actor_passes` | Passes that preserve actor color outside the update rectangle |
| `retained_actors` | Visible instances preserved on a draw list change, including changes that require no actor pass |
| `actor_passes` | Passes that clear and rasterize the actor layer, including replayed commands |
| `row_clears` | One clear draw per actor pass in rows, spans and rectangles modes. Zero with attachment clears |
| `clear_spans_per_row` | Fixed strips per tile row. One for rows, four for spans and zero otherwise |
| `clear_instances` | Number of clear quads submitted to Vulkan, including zero-width strips in fixed modes |
| `clear_upload_bytes` | Bytes written for rectangle lists and their indirect draws. Separate from `actor_upload_bytes` |
| `reused_clear_lists` | Rectangle draws that reused the current upload slot’s list without rewriting it |
| `actor_draws` | Indexed draw records prepared for those passes. Each record in a multi-draw call counts once. Single-instance draws can retain empty scissors, which the command recorder skips |
| `actor_instances` | Mesh instances in those records. Subtract `actor_draws` to count draws saved by instancing |
| `actor_history_writes` | Actor records copied to the CPU history for a color image. A resized list counts every new record. This excludes GPU uploads and projected rectangles |
| `actor_vertices` | Vertex count across the loaded poses |
| `actor_table_bytes` | Shared attributes in bytes. Zero selects direct vertex fetches |
| `actor_index_bytes` | Bytes in the 16-bit local index stream |
| `actor_mesh_bytes` | Total resident vertex, attribute and index data, excluding allocation padding |
| `actor_upload_bytes` | Host bytes written to the mapped draw, instance and indirect count buffers. Excludes resident mesh data and camera uniforms |
| `actor_projections` | Draws whose screen bounds were computed on a CPU pass, including draws that ended up offscreen |
| `reused_actor_masks` | Frames where color changed and the host reused the image’s complete actor tile mask and projected rectangles. Excludes unchanged images |
| `reused_actor_bounds` | Draws that reused their previous screen rectangles during an actor pass. Together with `actor_projections` this counts submitted, culled and retained instances on draw list changes |
| `culled_actors` | Instances omitted on an actor cache miss because their bounds miss the screen or scissor. Includes entirely empty passes |
| `actor_batch_limit` | Maximum number of draws in a GPU-counted actor batch. Zero means counts are fixed when commands are recorded |
| `counted_actor_passes` | Actor passes in which the GPU reads the draw count from the upload slot |
| `actor_pixels` | Scaled pixels covered by all actor clears. Includes empty gaps within attachment clears and fixed strips. Rectangle mode counts only occupied tiles. Excludes geometry overdraw, compression and attachment store costs |
| `actor_clear_pct` | Average percentage of the scaled actor image cleared per actor pass. The benchmark omits this when there were no actor passes |
| `color_bytes` | Vulkan memory allocated for all actor color images, including device alignment. Excludes depth, scenery and window images |
| `atlas_builds` | Scene submissions that updated at least one atlas row after warmup |
| `atlas_dispatches` | Compute dispatches for those updates. One dispatch covers up to four separate runs of changed rows |
| `atlas_groups` | Atlas workgroups after warmup. Each uses 64 invocations to write 256 RGBA8 pixels, or 1 KiB |
| `full_atlas` | 1 with `--full-atlas`, which refreshes all 3,584 groups whenever the room graphics change |
| `terrain_groups` | Number of 8 × 8 terrain tiles shaded, excluding atlas creation. Divide by `768 × rendered_frames` for the fraction of full work |
| `empty_foreground_groups` | With `--timestamps`, the number of dispatched tiles marked to skip foreground lookups. Divide by `terrain_groups` when nonzero. Pixels already covered by the HUD could skip those reads in either path |
| `near_mask` | Actual mode after device selection, 1 for masked sampling and 0 for direct sampling |
| `empty_near_groups` | With `--timestamps`, the number of dispatched tiles that skip the near layer, zero in direct mode. Each skipped tile has a common horizontal offset. Foreground or HUD pixels can already obscure some of these samples |
| `projected_distant_groups`, `projected_near_groups` | With `--timestamps`, dispatched tiles with a shared horizontal offset for each background. Divide each count by `terrain_groups` when nonzero. A tile can count for both layers |
| `terrain_threads` | Threads per terrain workgroup, either 32 or 64 |
| `terrain_invocations` | The benchmark multiplies `terrain_groups` by `terrain_threads` to count shader invocations |
| `vram_upload_bytes` | Bytes staged and copied to device VRAM for changed cell words or trimmed page runs |
| `vram_page_bytes` | Bytes the same writes would transfer at full 4 KiB page granularity |
| `terrain_dispatches` | Terrain compute dispatches after warmup. A submission can skip terrain while updating the actor layer |
| `terrain_dispatch_bytes` | Bytes written to indirect terrain commands. Each slot starts with 12 bytes. Later updates write four bytes per changed dimension |
| `terrain_id_bytes` | Bytes the CPU wrote for individual terrain tiles, four-tile runs and the list header. A retained list can issue workgroups with zero new bytes |
| `terrain_view_bytes` | Bytes written to the camera and actor coverage blocks, including first use of a slot |
| `reused_view_bytes` | Camera and coverage bytes left in the slot because the previous data still applies |
| `projection_bytes` | Bytes written to Vulkan for the foreground mask, map origins, row offsets and optional near mask. |
| `reused_projection_bytes` | Bytes skipped because that frame slot already holds the same projection data. |
| `batched_presents` | Combined render and display submissions |
| `overlay_frames`, `overlay_tiles` | High-resolution actor frames and total occupied tiles before checking window damage. Includes frames without a comparison. At 1× both layers share one compute pass |
| `overlay_upload_runs`, `overlay_upload_bytes` | Host-generated actor runs and bytes copied for direct presentation, including each 16-byte indirect command. Reusing a list adds no writes |
| `drawn_overlay_tiles`, `overlay_runs` | With `--timestamps`, tiles and instanced quads in the GPU-selected actor draws. These counters cover only `compared_windows` and exclude direct presentation |
| `partial_presents` | Window submissions with a nonempty update covering less than the game view, including devices without incremental presentation |
| `present_regions` | Rectangles submitted as incremental presentation hints during gameplay. Zero when the extension is unavailable |
| `present_region_pixels` | Sum of those rectangle areas in display pixels. Excludes initial window clears. Actual compositor traffic depends on the driver |
| `window_pixels` | Potential background pixels before tile comparison. Counts the whole 4:3 view for a tiled draw, scissor rectangles for a direct draw and the entire window for initialization |
| `compared_windows` | Window submissions running the native image comparison, including snapshot initialization |
| `half_windows` | Comparisons using the two four-row bands and facing columns at 720–1079 pixels |
| `fine_windows` | Comparisons using exact background edges at 1080 pixels and above. Together with `half_windows`, at most `compared_windows` |
| `window_groups` | Eight-tile workgroups dispatched for presentation, including 96 for each new snapshot. The number avoided is `96 × compared_windows − window_groups` |
| `actor_only_groups` | With `--timestamps`, groups that emitted only actor runs and skipped all workgroup barriers. These groups are included in `window_groups` |
| `window_work_bytes` | Bytes the CPU writes for comparison headers and group masks. Snapshot initialization and a slot that already holds the current list contribute zero. Excludes other camera data and driver traffic |
| `window_snapshot_bytes` | Pixel storage per swapchain image. Zero before allocation, 196,608 at 1× and 98,304 at higher actor scales. Excludes draw lists and alignment |
| `window_snapshot_read_bytes` | With `--timestamps`, logical bytes read from prior snapshots. Resets, actor-covered tiles and tiles uncovered since this image was last drawn need no read |
| `reused_window_plans` | Comparisons that reuse a previously packed list and any associated compositor hints. The GPU still checks the active groups |
| `skipped_window_pixels` | With `--timestamps`, background pixels skipped by the tile comparison, including trimmed edges and regions covered by the detailed actor overlay |
| `background_pixels` | With `--timestamps`, the benchmark subtracts `skipped_window_pixels` from `window_pixels`. Includes clears and excludes the separate actor draw |
| `background_tiles` | With `--timestamps`, native background tiles touched by the indirect draw, including partially shaded tiles |
| `background_splits` | With `--timestamps`, tiles divided into two rectangles before neighboring rectangles join |
| `background_runs` | With `--timestamps`, quads drawn for the background. Each spans one to eight tiles. Split tiles can contribute to two quads |
| `main_core_pct`, `process_core_pct` | CPU time on the main thread and across the process, each as a percentage of one core |
| `late_ticks`, `worst_late_us` | Paced ticks that finished their work past the scheduled deadline, including catch-up ticks, and the largest such delay |
| `pacing_recovered_us` | Total time reclaimed by shortening subsequent sleeps |
| `pacing_pending_us` | Delay still available for gradual recovery at the end of the run |
| `pacing_dropped_us` | Delay discarded when the recovery limit was reached or the schedule reset |
| `device_us_per_tick` | Vulkan command time before the window pass, averaged across all ticks including those with no new work |
| `atlas_frame_us` | Mean device time for a complete scene submission that rebuilt the atlas, including uploads, actors and compositing |
| `regular_frame_us` | Mean device time for the other submitted scenes in the same run |
| `window_tail_us_per_tick` | Additional device time after scene completion through the batched window draw, averaged across all ticks |
| `device_to_window_us_per_tick` | Scene time plus the window interval, averaged across all ticks |

### Measure scroll uploads

The near and distant layers can move at different rates. When all 24 tile rows on a layer share a known horizontal offset, [the renderer](../src/vulkan.cpp) packs X and Y into one four-byte map origin. [The Vulkan shader](../shaders/terrain.comp) advances that address by 512 texels per line and wraps at the map edge. It skips the horizontal offset table for that layer.

A single unknown or different offset selects the ordinary 48-byte table. Rows crossing a scroll-rate change still use individual scanlines. Each frame slot initializes both tables after a geometry submission and keeps the last table for each layer during uniform motion. Returning to the same mixed offsets can reuse that table. `reused_projection_bytes` counts matching data only when the renderer checks it. A bypassed table adds nothing to either byte counter.

On the 65,497-update `fence-run` replay at 1×, this reduced projection writes from 6,509,304 to 4,049,616 bytes (37.8%) with near-layer masking disabled. Both builds dispatched 18,753,292 terrain groups and wrote 14,132,673 bytes of tile IDs. The test compared the final RGB image and gameplay state with [the previous build](https://github.com/Parm-1/nsmbds-remaster/commit/1c2c3bc3d59a01771c8db29d563e759967c9c0b1). These counts measure host writes into mapped memory.

To compare builds, set `old` to the previous player and `rom` to your cartridge dump. The [benchmark](benchmark.py) reports `projection_bytes` and `reused_projection_bytes` for each build. It checks the final pixels and player state before reporting timings.

```sh
python3 renderer/course/benchmark.py --rom "$rom" --route skyway-run --scale 1 --near-mask on --terrain-threads 32 --previous "$old" --runs 2
```

The following offscreen replays compared [b3d5152](https://github.com/Parm-1/nsmbds-remaster/commit/b3d51529553dde382f2f6988e41029a921fb7080) with independent layer uploads on Mesa llvmpipe at 1×, using 32-thread workgroups and near-layer masking. The byte counts include foreground and near masks and both map origins. Only the offset writes changed.

| Route | Projection bytes before | Projection bytes after | Reduction |
| --- | ---: | ---: | ---: |
| `run` | 84,704 | 79,232 | 6.46% |
| `skyway` | 575,744 | 524,960 | 8.82% |
| `skyway-run` | 8,666,744 | 8,281,688 | 4.44% |

These are logical bytes copied to mapped memory. Cache traffic, device time and power consumption depend on the hardware.

### Measure terrain atlas updates

The first load expands all 1,536 foreground panels and both scrolling maps. Subsequent loads [track changes in the source graphics](../src/atlas_damage.hpp) before overwriting the CPU copy. A tile can depend on a different map entry, character or palette bank. The character ranges overlap, so a single byte can affect the foreground and both maps. Transparent backdrop tiles keep their previous transparent pixels. An animated foreground tile can contain a reference even when its source character is blank.

The tracker accumulates changes across loads until a camera submission consumes them. Each affected row spans eight lines of the atlas. A [batch](../src/atlas_damage.hpp) joins up to four runs of changed rows in a single Vulkan dispatch. Each workgroup recovers its destination row from a 16-byte push constant. Unchanged rows between the runs receive no workgroups. A fifth run starts a new dispatch. Ordinary frames only check whether work is pending. The CPU never reads the device atlas.

Use `--compare-atlas` to alternate full rebuilds and changed rows with one player. Choose a route that loads different graphics after warmup. Both modes skip identical graphics and cell-only edits. The benchmark checks the selected mode, dispatch bounds, terrain and actor work, final player state and offscreen pixels. To force the reference path in the player, pass `--full-atlas`. The separate `--full-redraw` option controls scenery rendering each tick.

```sh
python3 renderer/course/benchmark.py --rom "$rom" --route sky --gpu low-power --scale 1 --compare-atlas --timestamps --runs 3
build/linux/course/g3_course_tests --verify-atlas "$rom"
build/linux/course/g3_course_tests --verify-skyway-run "$rom" --scale 1
```

These pixel checks include the first full build. The area test compares the spawn view, top left, center and bottom right of each area in cartridge order. The replay checks each gameplay update against a full native redraw.

| Pixel comparison | Full atlas groups | Changed-row groups | Fewer groups |
| --- | ---: | ---: | ---: |
| 176 areas, 704 views | 612,864 | 440,864 | 28.06% |
| 17-course replay, 64,897 updates | 121,856 | 85,728 | 29.65% |

Compared with [the previous renderer](https://github.com/Parm-1/nsmbds-remaster/commit/d2aa787ad7c348629f32c809a7e1ccd347f29ebe), the 176-area check fell from 466 to 236 atlas dispatches. Skipping gaps removed 10,928 workgroups and 10.67 MiB of logical atlas writes. Both builds reserve the same 3.5 MiB atlas.

The player benchmark excludes warmup. The 19,161-tick `sky` route performed nine atlas updates in 17 dispatches with 23,888 groups, down from 31 dispatches with 24,656 groups. With `--route skyway-run --scale 1 --near-mask on --terrain-threads 32`, 33 atlas updates took 50 dispatches and 82,144 groups, down from 110 dispatches and 84,112 groups. That avoided 125,952 shader invocations and 1,968 KiB of writes. Both runs sent 18,523,872 terrain workgroups for gameplay. These savings occur when rooms change. Hardware timing and energy use still need measurement.

To measure room changes, run the `sky` route with `--timestamps`. The player groups the existing scene timestamps by whether each frame rebuilt the atlas. Both means exclude warmup, skipped ticks and the final window pass. They describe the work in two different sets of frames. Other scene costs can vary too, so subtracting the means cannot isolate shader time. Runs without rebuilds omit both fields. The benchmark checks that the weighted means reproduce the total scene time.

### Measure the window pass

With `--timestamps`, each tiled window draw copies a [44-byte record](../src/window_history.hpp) to host-visible memory. The record contains both indirect draw commands and the shaded background pixel count. The background statistics word packs the tile count into the low 16 bits and the split count into the high 16 bits. The last word holds the actor tile count in bits 0–9, the number of tiles read from the snapshot in bits 10–19 and the number of actor-only groups in bits 20–31. One atomic addition per group updates all three counts. The frame limits of 768 tiles and 96 groups prevent overflow. The CPU reads the record after the existing presentation fence. Ordinary play skips this readback. Windowed CPU and wall times include presentation. A third timestamp after the batched window draw measures how long the graphics queue takes to finish that frame after the scene. This interval can include waits for the acquired image. Work that overlaps scene rendering contributes only once. The timestamps end before display scanout and exclude independent repaints. Headless runs retain their two scene timestamps.

### Check power use on hardware

Run the same route with the same output size, actor scale, brightness and refresh rate. Check the reported device and drawable size. The first command collects counters on devices with timestamp support. The second omits instrumentation for an external power measurement.

```sh
python3 renderer/course/benchmark.py --rom "$rom" --route ridge --gpu low-power --window-height 1080 --timestamps --runs 1
python3 renderer/course/benchmark.py --rom "$rom" --route ridge --gpu low-power --window-height 1080 --runs 3
```

Record joules per completed route and check whether each run sustains 60 Hz. Compare `process_cpu_us` alongside `main_cpu_us` to include driver workers. A software Vulkan device such as llvmpipe runs the graphics work on the CPU. Use a physical GPU for power measurements representative of hardware rendering.

### Terrain edits and VRAM transfers

The renderer keeps a CPU copy of VRAM. When a tile changes, it records the edited byte range on its page. Adjacent dirty pages still share one Vulkan copy region. The renderer rounds the two outer edges to whole 32-bit words, using the CPU copy to preserve neighboring values. An isolated two-byte cell edit transfers four bytes. The first submission still initializes the entire buffer.

The `--verify-coast-run` pixel check recorded 7,364,064 transferred bytes across 61,998 updates, including initialization and room changes. Whole dirty pages for those same writes would total 8,728,576 bytes. The 15.6% reduction applies to these buffer transfers only. Actor instances, terrain tile IDs, atlas writes and presentation use separate counters. The player benchmark subtracts warmup traffic.

When entering a room, the portable renderer also skips empty panel references if character zero is transparent and the panel has no animation. A completely transparent background character gets a known visibility profile. The renderer still checks all 64 pixels before classifying it as blank.

### Compare terrain workgroup sizes

The native player accepts `--terrain-threads auto`, `32` or `64`. Automatic mode reads the Vulkan subgroup size once at startup. It uses 32 threads per tile on devices with subgroups of up to 32 lanes and 64 threads on wider devices. This keeps a 64-lane subgroup occupied on GPUs that use one. The best setting can depend on the driver, so measure on the target hardware.

In the [terrain compute shader](../shaders/terrain.comp), a 32-thread group assigns two pixels on the same scanline to each invocation. The shader resolves counters, wipes and foreground for both pixels first. If either pixel still needs the near background, it calculates one shared row offset and samples only the exposed columns. It repeats that check for the distant layer after applying the near layer. The two X coordinates wrap independently at column 512. The 64-thread version handles one pixel per invocation.

```sh
python3 renderer/course/benchmark.py --rom "$rom" --route sky --compare-terrain-threads --scale 1 --timestamps --runs 4
python3 renderer/course/benchmark.py --rom "$rom" --route run --compare-terrain-threads --window-height 1080 --scale 4 --runs 4
```

The benchmark alternates `single` (64 threads) and `paired` (32 threads). It checks the device, final pixels, player state, frames rendered, terrain groups and atlas rebuilds before comparing timings. The [incremental rendering tests](#verify-incremental-rendering) force 32 threads for the incremental path and 64 for the full redraw, comparing every frame.

The paired shader uses a 4 × 8 workgroup. Each invocation decodes the tile once, then shades columns X and X+4 of one row. Adjacent lanes access consecutive texels. The two pixels still sample their own colors, animation, scrolling layers, counters, transitions and actors. The camera uniform, tile IDs and dispatch dimensions stay the same, and the CPU sends no extra frame data.

#### Skipping hidden backgrounds

The [paired pixel test](tests.cpp) gives the four left pixels to the HUD, foreground, near layer and distant layer in turn. Their partners four columns to the right need different samples. The two backgrounds wrap at different columns. Both workgroup sizes run all four combinations of projected and per-scanline offsets.

On the 64,897-tick `skyway-run` route, a diagnostic shader counted calls to `rowOrigin` and compared them with the [previous paired shader](https://github.com/Parm-1/nsmbds-remaster/blob/d406a49a17388d53babad7910a9becf9fb8cd48c/renderer/shaders/terrain.comp). The previous shader calculated the distant offset in every invocation and the near offset whenever the tile passed its near-layer mask.

| Background | Previous calculations | Visible samples only | Reduction |
| --- | ---: | ---: | ---: |
| Distant | 593,574,912 | 189,008,690 | 68.16% |
| Near | 386,742,976 | 254,518,457 | 34.19% |
| Both | 980,317,888 | 443,527,147 | 54.76% |

The diagnostic ran offscreen at 1× on Linux x86-64 with Mesa llvmpipe, 32 threads per tile and near masking enabled. It included 32 warmup frames and one final capture. Counting each layer once per workgroup if any lane needed its offset gives 30,634,934 before and 15,418,506 after. The normal player has no shader counters. These figures measure calculations inside the same dispatches. Hardware timing and battery use require separate measurements.

#### Sharing a foreground panel lookup

A foreground cell identifies a 16 × 16 panel. The low four bits of the panel atlas address give its column. If the first pixel is in columns 0–11, the second can add four to that address and skip another cell map read. In columns 12–15 it resolves the next cell normally, including at the right edge of the wrapping map. HUD ink or a fully black transition can skip the first lookup. In that case the second pixel starts without a saved address. The 64-thread shader still resolves each pixel independently.

The [panel edge test](tests.cpp) crosses both map boundaries at all 16 horizontal offsets. It checks the color and collision tint against expected values and includes a HUD pixel followed by exposed scenery. In a separate diagnostic build, counters at the cell and atlas reads gave these results on Linux x86-64 with Mesa llvmpipe, offscreen at 1×. The independent path reads one cell word per foreground atlas sample, as the [previous paired shader](https://github.com/Parm-1/nsmbds-remaster/blob/b2a4f6030cbdd9509201b3763d7c7d85ddc85264/renderer/shaders/terrain.comp) did.

| Route | Ticks | Independent cell reads | Paired cell reads | Reduction |
| --- | ---: | ---: | ---: | ---: |
| `run` | 450 | 5,036,106 | 2,974,152 | 40.94% |
| `hall` | 1,988 | 17,781,882 | 10,931,502 | 38.52% |
| `drain` | 5,305 | 100,769,443 | 61,558,779 | 38.91% |
| `coast` | 4,828 | 42,471,022 | 26,716,335 | 37.10% |

Across these routes both paths sampled 166,058,453 foreground atlas pixels. The paired path skipped 63,877,685 cell reads (38.47%). With a 4× actor overlay on the 450-tick `run` route, reads fell from 3,523,542 to 2,213,455 at each of 720p, 1080p and 2160p. The scene shader works at the same native resolution across those windows. These are shader operations. Cache behavior determines the effect on memory traffic. The normal player contains no per-pixel counters.

To isolate this change, use `--terrain-threads 32` with `--previous` so both builds use paired pixels even if the GPU defaults to 64 threads. The benchmark checks the reported size for each run. Use `--terrain-threads 64` as a control.

```sh
old=/path/to/previous/build/linux/course
python3 renderer/course/benchmark.py --player build/linux/course/g3_course --previous "$old/g3_course" --rom "$rom" --route drain --scale 1 --terrain-threads 32 --runs 6 --timestamps
```

With the normal players and six alternating pairs per route, the median paired device time per tick changed by −6.11% on `drain`, −1.00% on `hall` and +3.15% on `coast`. These were offscreen results on a shared Linux host running software Vulkan. Timing and energy on a physical GPU remain unmeasured.

#### Comparing thread counts

The 1× offscreen `sky` replay uses 5,330,455 terrain tiles. Pairing reduces shader invocations from 341,149,120 to 170,574,560. The two pixels still need their own color calculations, so timing and energy savings must be measured separately.

The earlier comparison between 64 and 32 threads gave these medians across four runs per mode on a shared Linux x86-64 VM. Mesa llvmpipe used two workers with process affinity to logical CPUs 0, 2 and 4. The window test used Xvfb and 450 simulation ticks. Process CPU includes the software Vulkan workers. GPU timestamps were enabled only for the offscreen run.

| Test | Metric | 64 threads | 32 threads |
| --- | --- | ---: | ---: |
| Six courses offscreen | Frames per second | 868.14 | 911.57 |
| Six courses offscreen | Process CPU µs per tick | 1,190.53 | 1,142.30 |
| Six courses offscreen | Main thread µs per tick | 25.26 | 25.48 |
| Six courses offscreen | Device µs per tick | 1,012.99 | 956.71 |
| 1080p window | Frames per second | 59.09 | 59.26 |
| 1080p window | Process CPU µs per tick | 13,986.90 | 13,736.75 |
| 1080p window | Main thread µs per tick | 210.46 | 233.73 |
| 1080p window | Late ticks out of 450 | 62 | 46 |

Pairing improved offscreen throughput in three of the four comparisons. Whole-process CPU time fell in both tests, while the main thread used more CPU time, particularly during presentation. Both window modes missed deadlines. Repeat on physical hardware before drawing conclusions about frame pacing or battery life.

For the translated Metal kernels `g3_terrainShader`, `g3_actorTerrain`, `g3_windowTerrain` and `g3_windowActors`, set unsigned function constant 2 to the threadgroup width. Use 4 for paired pixels or 8 for single pixels and dispatch groups of that width by 8 by 1. The separate `g3_terrainAtlas` kernel always uses 8 × 8 × 1 threads.

### Compare actor vertex layouts

The [portable model loader](models.cpp) builds full-precision vertices once. Many poses have different positions but share texture coordinates, texture parameters and the fourth position component used for animation. The [Vulkan backend](../src/vulkan.cpp) packs these attributes when loading the actor bank. Animation changes the selected pose and instance data. All three layouts preserve the position bits, triangle order and local indices.

| `--actor-vertices` | Per vertex | Per distinct record | Contents |
| --- | ---: | ---: | --- |
| `direct` | 36 bytes | None | Original vertex with all attributes |
| `shared` | 20 bytes | 16 bytes | XYZ, record index, palette mode and RGBA8. The table contains W, S, T and texture. |
| `compact` | 16 bytes | 20 bytes | The table also holds the palette mode. The last vertex word carries tint and alpha or full RGBA8. |

The [compact layout](../include/g3/actor_vertices.hpp) takes advantage of two properties of the native models. Most vertices have the same red, green and blue components. Saving one intensity byte and one alpha byte leaves two bytes for the record index. The colored water overlays have a Z coordinate of positive zero. Their index goes in the low half of the Z word. The upper half is tagged with `0xffff`, a pattern that no finite float can have. This leaves all four color bytes intact. The [vertex shader](../shaders/actor.vert) uses the GPU's normalized RGBA8 vertex input for both representations to preserve the original rounding before interpolation.

The loader falls back to direct vertices if a table needs more than 65,536 records, palette mode exceeds 16 bits, or the table saves no space. Compact mode also falls back if a colored vertex has any Z bits set, including negative zero, or the input uses the reserved tag. The benchmark rejects a fallback when a specific layout is requested.

These resident sizes include the attribute table and local indices. Each row measures the whole bank loaded for that route. The longer replay preloads the linked courses.

| Route | Vertices | Direct bytes | Shared bytes | Compact bytes | Saved vs shared |
| --- | ---: | ---: | ---: | ---: | ---: |
| `finish` | 48,677 | 1,802,466 | 1,043,282 | 854,166 | 18.1% |
| `loft` | 89,848 | 3,286,146 | 1,870,418 | 1,517,166 | 18.9% |
| `drain` | 99,298 | 3,634,836 | 2,074,660 | 1,685,296 | 18.8% |
| `coast` | 114,247 | 4,176,834 | 2,375,986 | 1,926,454 | 18.9% |
| `hall` | 122,084 | 4,647,906 | 2,745,362 | 2,270,406 | 17.3% |
| `loft-run` | 425,701 | 15,746,628 | 9,187,476 | 7,548,368 | 17.8% |

`auto` keeps shared storage on hardware GPUs and direct fetches on software Vulkan. The compact layout is opt-in. The smaller vertex stream trades off against a larger table record and a shader selection. Cache behavior, frame time and energy per frame need hardware measurements.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 3-8 --actor-vertices compact
python3 renderer/course/benchmark.py --rom "$rom" --route dodge --scale 4 --compare-actor-vertices --runs 6
python3 renderer/course/benchmark.py --rom "$rom" --route loft --scale 4 --compare-actor-vertices compact --runs 6
build/linux/course/g3_course_tests --verify-loft "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-loft-run "$rom" --scale 1 --compact
```

With no argument, `--compare-actor-vertices` alternates direct and shared layouts. Adding `compact` alternates shared and compact. Both comparisons require matching draw workloads, final images and game state. The verification commands compare all four channels on every update against a full redraw with direct vertices. Omit the trailing `--compact` to verify the original shared layout.

### Actor upload measurements

These Linux x86-64 replays compare the [original upload cache](https://github.com/Parm-1/nsmbds-remaster/commit/356c6f57c0d908db04c79e15029608d65e887e92) with [smaller updates](https://github.com/Parm-1/nsmbds-remaster/commit/0e64419a7bc891a55927d18cfcbd63566d7cacb0). Both builds ran offscreen at 1× with shared vertices, near-layer masking and unchanged-frame skipping. Each pair had the same final image, game state, actor draws, actor instances and terrain workgroups.

| Route | Batching | Draws | Previous bytes | New bytes | Saved |
| --- | --- | ---: | ---: | ---: | ---: |
| `run` | auto | 528 | 8,028 | 5,068 | 36.9% |
| `hall` | auto | 11,372 | 173,692 | 145,596 | 16.2% |
| `coast` | auto | 21,165 | 498,692 | 303,412 | 39.2% |
| `drain` | auto | 17,001 | 244,564 | 174,732 | 28.6% |
| `loft` | auto | 10,938 | 217,636 | 122,308 | 43.8% |
| `loft` | fixed | 11,799 | 229,880 | 125,600 | 45.4% |
| `loft` | instanced | 9,541 | 210,228 | 127,860 | 39.2% |
| `loft-run` | auto | 231,897 | 3,431,892 | 2,502,404 | 27.1% |

The counter measures host writes to mapped Vulkan buffers for draw commands, instances and indirect counts. It excludes the resident mesh, camera, terrain and clear lists. Physical memory traffic, frame time and battery use depend on the device. These runs used Mesa llvmpipe.

To repeat the instancing comparison, point `previous` at the earlier executable.

```sh
python3 renderer/course/benchmark.py --rom "$rom" --previous "$previous" --route loft --scale 1 \
  --actor-vertices shared --actor-batches instanced --near-mask on --skip-unchanged --runs 4
```

### Compare actor batching

The standalone player defaults to `--actor-batches auto`. It skips meshes outside the screen or scissor, issues one draw per visible mesh and lets Vulkan read the draw count on supported devices. The `fixed` reference mode keeps individual meshes in mixed visible and hidden lists and disables GPU draw counts. Try `--actor-batches instanced` to group consecutive compatible meshes. Instancing remains opt-in because timing results varied on the software Vulkan driver.

On Linux x86-64 with Mesa llvmpipe, the default headless player at 1× submitted the following work over each route. The two builds reached the same final gameplay state and produced identical final RGB images. Both used GPU draw counts. The baseline is [caadc96](https://github.com/Parm-1/nsmbds-remaster/commit/caadc9691fbd51796b1aa7c6da167a4c14c04cfe).

| Route | Automatic batching | Actor draws | Actor upload bytes | Reused command buffers | Actor pixels cleared |
| --- | --- | ---: | ---: | ---: | ---: |
| `jets` | Before filtering | 14,601 | 326,304 | 2,654 | 83,390,208 |
| `jets` | With filtering | 14,305 | 320,072 | 2,654 | 83,388,160 |
| `jets-run` | Before filtering | 211,217 | 2,910,468 | 54,040 | 1,265,188,928 |
| `jets-run` | With filtering | 201,981 | 2,809,992 | 54,278 | 1,266,755,392 |

The continuous run saved 9,236 draws, 100,476 upload bytes and 238 command recordings. Reusing cached clear rectangles raised the cleared area by 0.12%. Terrain work stayed at 17,200,547 workgroups. The net time and energy cost depend on the physical GPU.

Use `--actor-batches auto`, `--actor-batches fixed` or `--actor-batches instanced` to keep the same submission mode across builds. This also works with `--previous`. See [actor upload measurements](#actor-upload-measurements) for matched replays.

Use `--compare-instancing` to alternate the default and instanced paths in one executable. The benchmark checks the number of actor passes and candidate instances, the final state and the final image. Use `--compare-actor-batches` to measure the combined effect of visibility filtering and GPU draw counts against the fixed path.

```sh
python3 renderer/course/benchmark.py --rom "$rom" --route ridge --scale 1 --compare-actor-batches --runs 3
python3 renderer/course/benchmark.py --rom "$rom" --route sky --compare-instancing --runs 4
python3 renderer/course/benchmark.py --rom "$rom" --route stars --scale 4 --window-height 1080 --compare-instancing --runs 2
```

Compare `recorded_commands` and `actor_pixels` together. Reusing a recording saves CPU work but can clear a larger rectangle on the GPU. Check the CPU timings and power on the target device. If `actor_batch_limit` is zero, instanced mode still culls hidden meshes, groups adjacent instances and adjusts the clear area.

### Actor tile coverage

The [portable coverage code](../include/g3/actors.hpp) projects each visible mesh into a rectangle or a set of strips. A rectangle includes its left and top edges and excludes its right and bottom edges. An 8 × 8 sprite aligned to the grid therefore occupies one tile. Moving it half a native pixel down and right makes it overlap four tiles. The compositor must restore the old footprint as well as draw the new one.

The CPU clips each edge to the scissor, then rounds the lower coordinates down and the upper coordinates up. Subtracting the screen width or height before truncating an upper coordinate gives the outward rounding on the negative side of zero. Even at the renderer’s 16× limit, the nearest sample center is 1/32 of a native pixel from an integer boundary. The mask stays at 96 bytes for all scales. The Vulkan compositor, the optional row clears and the high-resolution window overlay all use it.

#### Rotating and deforming actors

A wheel changes orientation every tick. Rotating its bounding square can mark empty corners for redraw. The [CPU projection](../include/g3/actors.hpp) now records the maximum distance along the two axes and along the diagonals. This forms an octagon around compact, centered meshes. A single rectangle encloses the rotated octagon. Long platforms still use strips, except at quarter turns when their edges line up with the screen.

For a mesh turning in depth, the loader records the ranges of `x + z` and `x - z`. Projection uses the appropriate diagonal for the part shared by the two rotation coefficients. Only the remainder needs the original axis bounds. For moving dunes and springs, signed vertex weights limit the vertical displacement in each direction. The [vertex shader](../shaders/actor.vert) and the resident mesh buffers are unchanged.

The loader tracks the consecutive indices it has already visited. It remembers one extra vertex because a strip can introduce vertex 3 before vertex 2. Larger gaps leave the intervening indices unmarked. Each pose takes 32 additional bytes of CPU memory on Linux x86-64, or 46,688 bytes across the 1,459 poses in `reef-run`.

#### Actor coverage measurements

The comparison used [`fdd1133`](https://github.com/Parm-1/nsmbds-remaster/commit/fdd1133a06d5ab18e323ce61a376f9a0ee180dbc) as the baseline. Both Linux players ran all 69,454 updates with the same USA cartridge, compact actor vertices, near masking and unchanged-frame skipping. They rendered 63,266 frames and reached the first swim in World 3-3 with 94 coins, 15 Star Coins and zero deaths.

| Work over the 1× replay | Before | After | Reduction |
| --- | ---: | ---: | ---: |
| Occupied 8 × 8 actor tiles | 7,164,595 | 6,781,632 | 5.35% |
| Terrain workgroups | 19,576,703 | 19,349,990 | 1.16% |
| Actor attachment clear pixels | 1,494,731,776 | 1,478,821,504 | 1.06% |
| Actor draws | 236,922 | 236,436 | 0.21% |
| Terrain tile list bytes | 11,380,220 | 11,238,876 | 1.24% |

The occupancy count comes from replaying the recorded actor lists and counts a tile once per rendered frame, even if several actors overlap. Some angles added 4,168 tiles across the replay, while others removed 387,131. A changed background or a departing actor can still require a tile even when the current actor misses it. The command cache reused 57,121 recordings, down from 57,134.

The effect varies by course. On the direct `wheels` route at 4×, terrain workgroups fell from 1,457,244 to 1,328,662 (8.82%) and actor clear pixels fell from 1,322,813,440 to 1,217,752,064 (7.94%) over 4,575 updates. The `iron` route at 4× saw a smaller change in terrain workgroups (0.64%) and a similar reduction in actor clear pixels (7.46%).

In separate 1280 × 720 and 3840 × 2160 windows, the first 480 updates of `wheels` sent 154,875 candidate tiles to the actor overlay, down from 213,560 (27.48%) at each size. The window pass dispatched 40,083 workgroups instead of 42,428 (5.53% fewer). The GPU can reject unchanged tiles before drawing. With `--timestamps` at 720p, `drawn_overlay_tiles` fell from 213,480 to 154,662 and the number of overlay quads fell from 14,532 to 12,620.

In a separate Linux x86-64 Callgrind run with GCC 14.2 at `-O3`, replaying the actor lists through projection, history updates and damage tracking took 97,169,796 instructions, down 5.16% from 102,454,121. Building the coverage table once took 39,872,780 instructions, down 3.70% from 41,402,947. These counts exclude gameplay simulation and the Vulkan driver. Replaying the same lists on x86-64 and on ARM64 under QEMU gave identical tile masks, damage masks and render regions.

The [portable tests](core_tests.cpp) cover signed rotations, mirroring, scissor edges, vertex order and moving weights. An independent check used the previous projection code for the full redraw and the new code for the incremental pass. The RGBA output matched throughout `reef-run` at 1× and on the direct `wheels` and `iron` routes at 4×. The 4× checks also enabled Vulkan synchronization validation. These are workload and image checks on Mesa software Vulkan. Frame time and energy use still need measurements on a physical GPU.

To compare builds from the repository root, set `previous` to the earlier player and `rom` to your USA cartridge dump. The standard tests compare incremental rendering with a full redraw within the current build. Run the window command with both players at each height.

```sh
python3 renderer/course/benchmark.py --player build/linux/course/g3_course --previous "$previous" \
  --rom "$rom" --route reef-run --scale 1 --actor-vertices compact --near-mask on --skip-unchanged --runs 3
build/linux/course/g3_course_tests --verify-wheels "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-iron "$rom" --scale 4 --compact
build/linux/course/g3_course --play --rom "$rom" --route wheels --frames 480 --scale 4 \
  --window-height 2160 --window-tiles on --skip-unchanged --near-mask on --actor-vertices compact --timestamps
```

#### Earlier castle replay

Over all 21,149 ticks of `castle`, the two coverage functions processed the same 86,331 actor entries. Counting each covered tile once per tick, the new bounds marked 2,279,918 tiles compared with 2,602,220 previously. Terrain dispatches fell by 130,850 groups (2.0%). Moving scenery already required many of those tiles. In a separate window check at 4×, the overlay drew 10,974 tiles compared with 11,871 across four 42-frame samples at 720p, 1080p, 1440p and 2160p. Each output matched the centered full redraw.

The previous build also supplied an independent reference for the new bounds. All 21,149 RGBA frame digests matched the previous full redraw at both 1× and 4×. The 1× test used rectangular clears and the 4× test used GPU row clears. Both used an incremental terrain pass.

The 1× headless `castle` replay cleared fewer pixels in both modes. It also needed more command recordings. The table isolates the coverage change from [4287770](https://github.com/Parm-1/nsmbds-remaster/commit/4287770) to [2b187a6](https://github.com/Parm-1/nsmbds-remaster/commit/2b187a6), when the row shader still used a single span across the screen.

| Actor clear mode | Pixels in 4287770 | Pixels in 2b187a6 | Reduction | Recordings in 4287770 | Recordings in 2b187a6 |
|---|---:|---:|---:|---:|---:|
| `bounds` | 468,009,152 | 459,686,848 | 1.78% | 1,847 | 1,890 |
| `rows` | 188,124,992 | 170,116,160 | 9.57% | 333 | 338 |

On Linux x86-64 with Mesa llvmpipe, rectangular clears used less process CPU time in four of four pairs. The median paired reduction was 8.88%. Elapsed time fell by 3.5% to 34.2% across those pairs, with an 8.34% median. These offscreen timings include software graphics and vary with VM load. The row counts came from a separate instrumented pair. Use hardware measurements to choose a clear mode for a device.

On the 4× `walls` climb with row clears, the actor pass cleared 1,190,688,768 pixels instead of 1,289,767,936 (7.68% fewer). The compositor dispatched 1,213,736 terrain groups instead of 1,270,510 (4.47% fewer). Both builds recorded 134 command buffers. Across four alternating pairs in the same VM, the median paired reductions in process CPU time and elapsed time were 13.00% and 13.89%, respectively.

To compare two players, build [4287770](https://github.com/Parm-1/nsmbds-remaster/commit/4287770671ef1bc165a4022cfee451077b7ea312) separately and set `previous` to its `g3_course` executable. Use `--actor-clears` to hold the mode constant across both builds. Use `--compare-actor-clears` to alternate the modes within one build.

```sh
python3 renderer/course/benchmark.py --rom "$rom" --previous "$previous" --route castle --scale 1 --actor-clears bounds --gpu low-power --runs 4
python3 renderer/course/benchmark.py --rom "$rom" --previous "$previous" --route walls --scale 4 --actor-clears rows --gpu low-power --runs 4
```

### Compare actor clears

The standalone player supports six ways to initialize color and depth before drawing actors.

| `--actor-clears` | Vulkan work per actor pass |
|---|---|
| `bounds` (default) | Use the render pass to clear one rectangle. |
| `retained` | Clear only the rectangle containing changed actor tiles and redraw the actors that intersect it. |
| `rows` | Draw one strip per tile row between the first and last occupied tiles. |
| `spans` | Split each 32-tile row into four groups of eight. Draw one strip per group between its first and last occupied tiles. |
| [`rectangles`](#clear-only-occupied-actor-tiles) | Clear occupied tiles. Merge runs with matching left and right edges on consecutive rows. |
| [`retained-rectangles`](#retain-actors-and-clear-occupied-tiles) | Keep stationary actors between updates when their tiles do not overlap any changes. |

With `retained`, the renderer compares each actor image with its own previous draw list. This also works with three rotating images. It intersects the old and new damage with the tiles that can still be sampled. The compositor restores any vacated tiles from the scenery. If the remaining damage is empty, the renderer skips the actor pass entirely. Otherwise it clears a rectangle aligned to the 8×8 tile grid. It preserves color outside this rectangle and draws every intersecting mesh in the original order, with scissors limited to the rectangle. Depth stays transient. The command cache can only reuse a partial pass with exactly the same rectangle. A fresh or invalidated attachment always starts with an ordinary clear.

The generated test moves one quad between two adjacent tiles with 16 stationary quads spread across the screen. After the three upload slots warm up, 24 moves require 24 instances and 1,536 cleared pixels at 1×. The `bounds` reference uses 408 instances and 1,179,648 cleared pixels. Over those 24 moves the shared image now needs 24 CPU draw record writes, down from 408 when [the whole list was copied](https://github.com/Parm-1/nsmbds-remaster/commit/d598ce8c81d8c8d236eae989192eec3fb8f21386) on every change. This count measures host copies only. The test compares the images byte for byte at 1×, 2× and 4× and exercises overlap, clipping, removal and a switch from raw geometry. The result depends on how far apart the changed actors are. Moving the whole scene together can leave little color to preserve. Compare CPU time, command recording and energy on the target GPU before selecting this mode.

With `spans`, two actors at opposite ends of a row can leave the middle of the screen untouched. Empty groups collapse to zero width. Each GPU mode adds one instanced draw. A driver may implement attachment clears without writing every pixel to memory, so fewer cleared pixels alone cannot predict frame time or energy use.

```sh
build/linux/course/g3_course --rom "$rom" --play --actor-clears retained --scale 4 --window-height 1080
build/linux/course/g3_course_tests --verify-retained "$rom" --scale 4
python3 renderer/course/benchmark.py --rom "$rom" --route castle --compare-actor-clears bounds,retained --gpu low-power --runs 4
build/linux/course/g3_course --rom "$rom" --play --actor-clears spans --scale 4 --window-height 1080
python3 renderer/course/benchmark.py --rom "$rom" --route castle --compare-actor-clears rows,spans --scale 1 --gpu low-power --runs 4
python3 renderer/course/benchmark.py --rom "$rom" --route walls --compare-actor-clears bounds,spans --scale 4 --gpu low-power --runs 4
python3 renderer/course/benchmark.py --rom "$rom" --route stars --compare-actor-clears --window-height 1080 --scale 4 --runs 4
```

Without an explicit pair, `--compare-actor-clears` compares `bounds` with `rows`. The benchmark alternates run order, checks the requested mode and requires the same terrain work, final game state and final image. Pairs with `retained` compare candidate actors before filtering and allow the number of draws to change. Other pairs require identical actor work. The `--verify-retained` test compares every rendered frame on the 21,149-tick `castle` route against full redraws. `row_clears` counts passes with a clear draw. `clear_spans_per_row` reports 0, 1 or 4. The per-frame `--verify-hall` and `--verify-castle` tests compare `spans`, instancing and incremental compositing with fixed draws, attachment clears and a full redraw.

The `rows` and `spans` variants of the [clear vertex shader](../shaders/clear.vert) consume the compositor’s 24 occupancy words. The split variant reads the current upload slot at binding 1 and extracts one byte per instance. Each strip writes transparent black and depth 1. The actor pass discards the previous attachment contents, so the compositor must only read covered tiles. Actors can move without a new command recording or a separate upload of strip positions. A cached actor image skips the clear and geometry draws. The DS renderer keeps its original render pass.

On the 21,149-tick `castle` replay at 1×, the three configurations produced the same end image and game state. Splitting rows reduced the cleared area by 19.62% compared with `rows`. Both modes used 18,165 clear draws. Each pixel counts once for color and depth together.

| Configuration | Strip instances per clear | Pixels cleared | Command recordings |
|---|---:|---:|---:|
| `bounds` | 0 | 459,686,848 | 1,890 |
| `rows` | 24 | 170,116,160 | 338 |
| `spans` | 96 | 136,744,000 | 338 |

Replaying the same masks with four-tile groups would clear 135,161,152 pixels, another 1.16% reduction at twice the vertex count. Eight tiles per group keeps each group in one byte.

The table below compares `spans` with the default `bounds` in the same build. Four rounds per route varied the order of all three modes. Each percentage is the median of the within-round changes. The Linux x86-64 VM used Mesa llvmpipe with LLVM 19.1.7, two driver workers and three logical CPUs. The runs were offscreen with no frame cap, validation layers or timestamp queries.

| Replay | Pixels cleared | Command recordings | Main thread CPU | Whole process CPU | Elapsed |
|---|---:|---:|---:|---:|---:|
| `castle` 1× | −70.25% | −82.12% | −11.68% | +12.64% | +10.73% |
| `walls` 4× | −61.85% | −71.85% | −17.51% | +9.65% | +6.87% |

The software driver runs the strip draws on CPU workers. At 1×, `spans` took more process CPU time than either alternative in all four rounds. At 4× it used less process CPU time than `rows` in two rounds and more in two. Keep `bounds` as the starting point and check the target GPU before choosing a mode for power savings.

For Metal, pair the selected vertex function below with `g3_clearFragment`. Disable blending and culling, and enable depth writes with comparison `always`. Draw four triangle-strip vertices per instance, starting at vertex and instance zero. Use the same viewport orientation as the actor geometry. The shaders have been translated for iOS. The native Metal pipeline and hardware measurements are still pending.

| Vertex function | Instances | Input |
|---|---:|---|
| `g3_clearVertex` | 24 | Attribute 0 reads 24 occupancy words at byte 16 of the camera upload. Use `MTLVertexFormatUInt`, stride 4 and step function `perInstance`. |
| `g3_spanVertex` | 96 | Bind the 112-byte `Coverage` block at vertex buffer 0. It contains the 16-byte camera followed by 24 unsigned 32-bit occupancy words. |
| `g3_rectVertex` | 1–384 | Attribute 0 reads one `MTLVertexFormatUInt` per instance at stride 4. Bind the rectangle words after the 16-byte indirect draw arguments. |

Before the actor coverage change, four alternating pairs per case ran offscreen on a Linux x86-64 VM with Mesa llvmpipe, LLVM 19.1.7, two driver workers and three logical CPUs available to the process. The table shows the change from bounds to rows. Each time column gives the median of the four pairwise percentage changes. Negative values mean less time.

| Route and scale | Command recordings | Cleared pixels | Main thread CPU | Process CPU | Elapsed |
| --- | ---: | ---: | ---: | ---: | ---: |
| `run` 1× | 46 → 12 | 2,373,120 → 478,912 | −14.9% | −2.3% | +2.4% |
| `hall` 1× | 31 → 23 | 82,034,688 → 41,850,688 | −13.2% | +2.2% | −0.8% |
| `hall` 4× | 51 → 23 | 1,267,433,472 → 669,611,008 | −27.6% | −5.8% | −10.0% |
| `castle` 1× | 1,922 → 413 | 465,805,248 → 187,648,512 | −18.2% | +3.7% | +3.5% |

The main thread spent less CPU time in three of four pairs in each case. At 1×, process CPU and elapsed time each improved in only two pairs per route. At 4×, the hall improved in three pairs on both metrics. This software renderer executes the extra clear draw on the CPU. Hardware fast clears and tile memory can change the tradeoff.

#### Clear only occupied actor tiles

`--actor-clears rectangles` uses the same 32 × 24 coverage mask as the compositor. Two actors at opposite edges of a tile row can share one draw while leaving every empty tile between them untouched. This helps when the actor attachment is large and most of the scene is scenery.

The [portable code](../include/g3/actor_history.hpp) extends a rectangle into the next row whenever that run has the same left and right edges. Other runs can appear or disappear independently. For example, a tall column stays one rectangle even if a small actor several tiles away occupies only two rows. Each 32-bit word holds the left, top, exclusive right and exclusive bottom tile coordinates in successive bytes, starting with the low byte. A checkerboard has the maximum 384 rectangles. A full screen needs one. The mask includes conservative bounds, so a covered tile can still contain transparent texels.

The [Vulkan backend](../src/vulkan.cpp) reserves 1,552 extra bytes per upload slot for either rectangle mode. The CPU initializes the 16-byte indirect draw once per slot. When the clear list changes it writes four bytes per rectangle and updates the four-byte instance count only if the length changes. A slot with identical coverage needs no list upload. The player reports the number of count updates as `clear_count_writes` and includes those bytes in `clear_upload_bytes`. Both counters exclude initialization and warmup. Vulkan reads the live count and uses the [vertex shader](../shaders/clear.vert) to place each quad. The clear writes transparent black and depth 1. A changed rectangle count can reuse an existing command buffer. A cached actor image skips the entire pass.

These earlier World 3-1 measurements used the implementation that merged only identical rows. Each Linux x86-64 headless run on Mesa llvmpipe used 600 updates, 433 actor passes and 4× actor scale. The counts exclude 32 warm-up frames.

| Mode | Cleared actor pixels | Clear instances | Scene command recordings |
| --- | ---: | ---: | ---: |
| `bounds` | 199,786,496 | 0 | 99 |
| `rows` | 72,679,424 | 10,392 | 34 |
| `spans` | 63,995,904 | 41,568 | 34 |
| `rectangles` | 63,758,336 | 1,906 | 34 |

Compared with `bounds`, the rectangle path cleared 68.1% fewer pixels. Compared with `spans`, it issued 95.4% fewer clear instances. The [original upload path](https://github.com/Parm-1/nsmbds-remaster/commit/9575a641aad62512652b0e694af66abf7180e372) rewrote all four draw fields. It uploaded 12,212 extra bytes and reused 81 rectangle lists. On the 57,770-update `shore-run` at 1×, switching from `spans` to `rectangles` cut clear instances from 4,662,336 to 260,820. The two modes recorded 1,404 scene commands each. Cleared pixels fell from 374,840,256 to 370,523,520. The CPU wrote 1,588,544 extra bytes across 48,566 actor passes and reused 7,245 lists.

These counts measure work submitted. In one paired run on a shared llvmpipe host, the new path used 0.1% more process CPU time and took 15.2% longer per update. Other checks ran concurrently. Hardware attachment clears, tile memory, extra uploads and the indirect draw can change the timing and power tradeoff. The default remains `bounds`.

```sh
build/linux/course/g3_course --rom "$rom" --play --course 3-1 --scale 4 --actor-clears rectangles
build/linux/course/g3_course_tests --verify-rectangles "$rom" --scale 4
build/linux/course/g3_course_tests --verify-rectangles-run "$rom" --scale 1
python3 renderer/course/benchmark.py --rom "$rom" --route shore --scale 4 --compare-actor-clears bounds,rectangles --runs 5
python3 renderer/course/benchmark.py --rom "$rom" --route shore-run --scale 1 --compare-actor-clears spans,rectangles --runs 3
```

The first verification compares the World 3-1 opening with a full redraw. The linked verification starts at World 1-1 and checks every pixel for 57,770 updates. Both use fixed actor draws and ordinary attachment clears for the reference.

### Retain actors and clear occupied tiles

Use `--actor-clears retained-rectangles` to preserve stationary actors between separate changes. For example, two characters can move on opposite sides of a coin. If neither touches the coin's tiles, Vulkan leaves the coin in the color image. The [redraw planner](../include/g3/actor_history.hpp) compares the current actors with the last draws on that specific image. It intersects changed tiles with current coverage, so the compositor can restore any vacated space from the scenery. The compositor keeps the complete coverage mask to sample the preserved actors.

If an unchanged mesh shares a changed tile, the renderer clears the occupied tiles inside the bounding box and redraws all intersecting actors in their original order. A mesh crossing an edge gets a scissor. The same path lets an animated water surface preserve the uniform tint below it. A partial [Vulkan pass](../src/vulkan.cpp) loads the previous color image and keeps depth transient. A future Metal backend can use the same tile masks and draw order with a color load action of `load`.

The following measurements predate support for keeping stationary actors between edits. This Linux x86-64 run used Mesa llvmpipe, automatic actor batching, one shared actor image and 1× internal scale. Each mode submitted all 65,497 updates of `fence-run` after warmup, dispatched 18,753,292 terrain groups and produced the same final RGB image and game state. Fresh recordings count scene command buffers. Actor draws exclude the clear draw.

| Clear mode | Fresh recordings | Actor draws | Cleared actor pixels | Clear instances |
|---|---:|---:|---:|---:|
| `bounds` | 6,329 | 224,099 | 1,400,158,336 | 0 |
| `retained` | 15,752 | 194,557 | 1,082,552,128 | 0 |
| `rectangles` | 1,225 | 224,099 | 413,834,752 | 316,135 |
| `retained-rectangles` | 5,579 | 194,557 | 324,902,464 | 266,748 |

Compared with `bounds`, the combined mode reduced recordings by 11.9%, actor draws by 13.2% and cleared pixels by 76.8%. Plain `rectangles` required the fewest recordings. The combined mode issued one extra indirect clear draw per actor pass and loaded color on 15,888 partial passes. A tile-based GPU may have to read back color from memory. Measure frame time and energy on the target device before changing the default.

```sh
build/linux/course/g3_course --rom "$rom" --play --actor-clears retained-rectangles --scale 4
build/linux/course/g3_course_tests --verify-retained-rectangles "$rom" --scale 4
build/linux/course/g3_course_tests --verify-retained-rectangles-run "$rom" --scale 1
python3 renderer/course/benchmark.py --rom "$rom" --route fence-run --scale 1 --compare-actor-clears bounds,retained-rectangles --runs 3
```

On `fence-run` the combined mode reused 6,910 lists and changed 48,421. Only 21,576 changes needed a new instance count. Updating that word separately reduced the CPU writes for clears from 1,787,280 to 1,098,848 bytes (38.5%). This measures bytes written into mapped memory. Actual bus traffic depends on the hardware.

The two verification commands compare each frame with a full redraw. The first covers the first 600 updates of the World 3 tower. The second starts in World 1-1 and reaches the same point after 17 course clears. This checks the native renderer against the same game simulation. Cartridge behavior and hardware efficiency need separate tests.

#### Measuring actor clears through World 3 Tower

The 18-course `tower3-run` replay compares the same `retained-rectangles` option [before](https://github.com/Parm-1/nsmbds-remaster/commit/58307bb78f9d1543908da5e5c3c28c35e530478e) and [after](https://github.com/Parm-1/nsmbds-remaster/commit/1ba399581609f06ca7102d96156d3d5ae0266356) the changes above. Both Linux x86-64 builds used Mesa llvmpipe at 1×, automatic batching, compact vertices and one shared actor image. They submitted 62,774 frames over 68,854 updates, dispatched 19,494,176 terrain groups and finished with identical player state and final RGB images.

| Work after warmup | Previous | Updated | Change |
| --- | ---: | ---: | ---: |
| Clear rectangle instances | 278,538 | 205,916 | −26.1% |
| Cleared actor pixels | 337,835,648 | 333,153,024 | −1.4% |
| Actor draws | 203,974 | 200,451 | −1.7% |
| Scene command buffer recordings | 5,257 | 4,668 | −11.2% |
| Clear list and count writes in bytes | 1,148,144 | 847,684 | −26.2% |
| Actor command and instance writes in bytes | 2,673,748 | 2,692,676 | +0.7% |

The last two rows together saved 281,532 bytes of CPU writes (7.4%). A clear instance is one rectangle in an indirect draw. The renderer still issued one clear draw for each of the 57,819 actor passes. Partial passes rose from 17,079 to 17,880. Loading the previous color image can cost bandwidth on a tile-based GPU. The default remains `bounds` until hardware tests establish the frame time and energy tradeoff.

An isolated x86-64 Callgrind test with GCC 14 replayed 58,159 actor updates through the redraw planner, rectangle builder and simulated upload slots. This took 47,733,447 instructions, down from 50,756,263 (6.0%). The test excludes simulation, projection, Vulkan calls and GPU execution. The same input under ARM64 emulation produced matching aggregate draw, clear and pixel counts.

Run these commands from the repository root with a local ROM. For scene command recordings, subtract `reused_commands` from `rendered_frames`.

```sh
build/linux/course/g3_course --play --rom "$rom" --route tower3-run --headless --frames 68854 \
  --scale 1 --skip-unchanged --near-mask on --actor-vertices compact --actor-clears retained-rectangles --timestamps
build/linux/course/g3_course_tests --verify-tower3 "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-tower3-run "$rom" --scale 1 --compact
```

Both [Tower checks](tests.cpp) compare every output pixel with a full native redraw using direct vertices, fixed draws, three rotating actor images and ordinary attachment clears. The shorter check isolates the climb and boss fight. The linked run begins in World 1-1.

### Compare actor image counts

Use `--actor-images 1` (default) or `--actor-images 3` with `g3_course`. The benchmark alternates both settings within the same build, checks the final game state and image, and verifies the allocation ratio. The first command measures uncapped throughput. The second includes a paced 720p window.

```sh
python3 renderer/course/benchmark.py --rom "$rom" --route ridge --scale 1 --compare-actor-images --runs 3
python3 renderer/course/benchmark.py --rom "$rom" --route stars --window-height 720 --scale 4 --compare-actor-images --runs 3
```

One shared image saves two allocations and lets consecutive frames reuse a pose. Three images allow the next actor pass to overlap earlier sampling. Check `actor_passes`, `color_bytes`, frame time and energy per run on your target device. Total memory and timing depend on the GPU.

### First room transition on software Vulkan

Some CPU Vulkan drivers compile a pipeline on its first dispatch. In paced play with a linked room or course, the renderer exercises the scenery and wipe variants offscreen before the clock starts. A layered window uses a single wipe variant. Tiled windows also display the unchanged opening scene until the first swapchain image can be compared, with at most one extra presentation per swapchain image. Physical GPUs keep their original startup path. Uncapped headless benchmarks still use the same 32 opening frames.

On Linux x86-64 with llvmpipe, a fresh Mesa shader cache and 4× rendering, the first 350 ticks of `chute` had nine late frames before this change and zero afterwards in a headless test. The full 1,007-tick paced run reused 125 images, missed three deadlines and matched the full redraw's final image. A 720p virtual window with Vulkan validation still missed deadlines. This moves compilation to startup, which can take longer on a cold cache. It does not measure physical GPU timing or power.

## Measure uncapped throughput

```sh
build/linux/course/g3_course --rom "$rom" --play --course 1-1 --headless --frames 450
build/linux/course/g3_course --rom "$rom" --play --course 1-1 --headless --route mushroom --frames 450
build/linux/course/g3_course --rom "$rom" --course 1-1 --headless --frames 3000 --timestamps
build/linux/course/g3_course_tests "$rom"
```

The first command runs the same rightward run and six jumps as frames 4200 through 4649 of [the World 1-1 input preset](../play/benchmark.py). The second uses a shorter run and a late jump to collect the mushroom. Both routes start from the entrance. Use `--route run` (the default) or `--route mushroom` with `--play --headless`. The third command sweeps a camera through the starting view with gameplay disabled. Each headless run warms up for 32 frames, then measures the frame loop and final queue drain. Timing excludes loading, shader creation, presentation and readback. `--dump NEW.ppm` captures the last view after timing. `--timestamps` requires device timestamp support.

The report gives elapsed time (`mean_us`), main-thread CPU time (`main_cpu_us`) and whole-process CPU time (`process_cpu_us`) per simulation tick. With timestamps, `device_us` measures the Vulkan interval per submitted frame and `device_us_per_tick` divides total device time by simulation ticks. `reused_commands` counts measured frames that resubmitted an existing Vulkan command buffer with fresh camera and draw data. `atlas_builds` counts terrain atlas builds after warmup. `pipes`, `final_area` and `final_view` report completed transfers and the ending location. Unpaced headless runs submit every tick by default. On llvmpipe, process CPU includes the software GPU workers. Use the [player benchmark](../play/README.md) for comparisons that include both screens and the full game.

### Compare submitting every tick with submitting changed images

`--skip-unchanged` lets an uncapped replay use the interactive player's change detection. The simulation still advances once per input. When the actors, scenery, counters and transitions leave the image unchanged, the player can keep the previous image and skip the Vulkan submission. Windowed play and `--realtime` already do this.

```sh
build/linux/course/g3_course --rom "$rom" --play --headless --route fence-run --skip-unchanged
python3 renderer/course/benchmark.py --rom "$rom" --route fence --compare-submissions --runs 5
```

The comparison alternates submission modes in one executable and checks the final image and game state. It requires an uncapped, offscreen run. `frames` counts simulation ticks and `rendered_frames` counts submissions. The benchmark shows their difference as `skipped_frames`. Use `--skip-unchanged` with `--previous` only when both builds support the flag. For energy measurements, repeat the same route with `--realtime` and a fixed display configuration.

On Mesa llvmpipe at 1× with the climbing Koopas, `fence-run` submitted 59,990 of 65,497 updates. The 5,507 skipped submissions (8.4%) had no new terrain to shade. Both modes used 18,754,422 terrain groups and 55,688 actor passes. Skipping frames changes which upload slot serves the next actor, so recorded commands and clear areas can differ slightly. The final RGB captures matched byte for byte.

### Compare two builds

To compare two native builds, run

```sh
python3 renderer/course/benchmark.py --rom "$rom" --scale 3 --runs 5 \
  --previous /path/to/older/g3_course
```

Both builds must support the World 1-1 routes. This runs each route five times per executable, alternates order, and reports medians. The script checks the Vulkan device, final gameplay counters and final RGB image before comparing timings. The temporary image is captured after the timer stops. Omit `--previous` for a single build or select a single route with `--route`.

To measure the same 450 running and jumping inputs with the standalone port and the melonDS software core, build both players and run

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 --native-course build/linux/course/g3_course --runs 3
```

The command alternates the two headless players. It checks repeatability within each program. The original game runs both screens, sound processing and emulated CPUs. The partial native port renders one screen and covers fewer gameplay systems. Use these numbers for the cost of the two programs on this input sequence. For renderer comparisons on the same simulation, use [the DS player benchmark](../play/README.md#benchmark-on-a-linux-gpu).

The optional ROM test loads every main-world area and compares rolling checksums of the player's fixed-point X and Y coordinates against a reference run of the USA game. The primary sequence covers all 450 updates including nine coins and the damage reaction. A second sequence tests 407 updates including a short jump, braking, a reversal and walking off two ledges. The subsequent enemy encounter differs when backtracking. A third sequence checks position, form and transformation timer on all 450 updates of the mushroom route. Four more sequences check walking, braking, running and jumping at the hill against the USA game. The checksums do not cover visual parity.

The optional Vulkan test checks two 16×32 Koopa sprites against RGB samples from the original game, the 1,932-tick round trip, the Star Coin detour, rotating meshes, each phase of the flagpole sequence, the state of both rooms after a restart, and isolated ceiling and side contacts. It resolves 182 direct links between ordinary pipe records and one pipe leading to a slide entrance. Two other special exits remain unsupported. Some records occupy different sections of one pipe. These counts describe the ROM data, and gameplay through every link is unverified. Normal CTest runs use synthetic resources without a ROM.

## CPU and GPU work

At build time, [port.py](port.py) selects the original course index functions, object row and slope writers, tile and palette tables, scroll rules, frame cycles, movement parameters, block contents, projectile velocities, transformation scales and slope profiles. It also adapts the original entrance offsets, standing contact bounds, pipe sensors, target-position functions, [flagpole score bands and colliders](../../src/ov012/goal_flag.cpp) and [Star Coin contacts, masks and hold duration](../../src/ov054/star_coin.cpp). Native stores replace the original fixed-address page allocator. The matching project remains untouched. The loader follows the cartridge FAT and decompresses LZ10 resources into a [resident map](../include/g3/terrain.hpp).

[The simulation](movement.cpp) handles input, velocities, tile contacts, item collection, camera tracking and active enemies in fixed-point coordinates. The player retains the previous slope contact for acceleration, braking and the first step of a jump. At build time the port selects 19 sine and cosine pairs from the original table. Movement projects speed along the slope with fixed-point multiplies. At each entrance a binary search separates the sorted Goomba records. Two indices track new spawns as the player travels left or right. Stomps use the [original Goomba contact box and bounce speed](../../src/ov010/goomba.cpp) and [vertical overlap limit](../../src/ov000/reactive_object.cpp). The port reads [Koopa walking and hopping speeds, contact bounds and shell timing](../../src/ov010/koopa_troopa.cpp) and [kick speed](../../src/ov000/reactive_object.cpp) from the matching sources. A hopping Koopa checks contact after the player moves. The [sprite loader](models.cpp) combines the body, feet and wings into one indexed quad per pose at load time. Courses without hopping Koopas skip this upload. Star Coins use the [body rectangles](../../src/ov010/slot_player_value_tables.cpp) and consume the preceding tick’s contact before the player moves. A ground pound lowers this rectangle. When the supporting bricks break, the player drops through the opening under gravity. Collision queries use the host map directly. A changed cell marks only its containing 4 KiB page for upload. The simulation never waits for GPU collision results. At startup the loader decodes one room per reachable area and view, then releases the ROM buffer. A transfer switches the active room and uploads only changed pages.

The compiler builds three versions of the [tile contact routine](movement.cpp) for the player, actors with two foot probes and actors with a single centre probe. All use the same fixed-point rules. On a rising step, only a head probe in another tile needs a second lookup. The final wall check can reuse a clear result when both probes still sample the same cells. Breaking or revealing a block invalidates that result. The [contact tests](core_tests.cpp) check both sides of a tile seam at 1/4096-pixel precision.

On entering a room, the simulation checks whether its view contains a source pipe or door. This avoids trying to resolve an entrance every tick in views without one. Moving stones keep their collision surfaces active while paused at an endpoint. A stone that leaves the activation window resynchronizes with the scene clock when it returns.

The clock uses the [original timer step and goal conversion loop](../../src/ov000/course_scene.cpp). The loader reads the original layout anchors, [sprite entries](../../src/ov054/counter_digit_gauge_cell_oam_entries.cpp), four-bit graphics and palettes. This adds 2,400 bytes to each resident terrain record. Five decimal digits fit in the existing camera uniform. Vulkan resolves the visible counter pixels in the terrain pass. At higher window scales, the scenery alpha channel marks opaque counter pixels so actors crossing the first 16 rows stay behind them. The capture path writes fully opaque RGBA.

[Transition visibility](../include/g3/wipe.hpp) limits incremental terrain and window updates during pipe wipes and door irises. A tile needs a final write when it goes black and a fresh write when it reappears. Vulkan keeps both the previous and current visible regions, including the entire feathered edge. It can drop background animation, cell edits and actor damage outside both regions. The actor image stays cached for reopening. The frame tracker also skips a held wipe when the actors stay fixed and the mask covers every scenery change.

The mask uses native 8 × 8 tiles at every output scale. Full redraws, target resets and rotating foregrounds retain the original coverage. To compare two builds, run each command with the same ROM and compare `terrain_groups`, `terrain_dispatches` and `actor_draws`. The workgroup count measures terrain compute work. Frame times and power usage require separate measurements.

```sh
for route in ghost-stars steer-stars coast-stars; do
    build/linux/course/g3_course --rom "$rom" --play --headless --skip-unchanged --scale 1 --route "$route"
done
```

For cross-screen pipes, the renderer reads the 16×32 transition texture from the ROM once. Its 512-byte mask stays in the terrain buffer. A separate specialization of [the terrain shader](../shaders/terrain.comp) handles the wipe, so ordinary frames skip its sampling and blending. Only the moving edge reads the mask. Covered pixels skip scene shading. At higher window scales the actor overlay reads the same transmission from scenery alpha. Fully black frames omit the actors, and paced play reuses unchanged images. The timing follows the World 1-1 replay. The edge projection approximates the original 3D transition. Ordinary doors use the same shader specialization with a second 16 KiB mask. The door hinge animation uses two 30-frame clips sampled once at load time. The launcher rim and shaft share one four-quad mesh.

[The model loader](models.cpp) decodes the selected MDL0, TEX0 and JNT0 resources from the local cartridge. It samples animation poses once at load time and uploads indexed meshes to device-local memory. Vertices with identical attributes share an index within each pose, preserving texture seams, color and triangle order. Poses with the same triangle order share their 16-bit index sequence. Each draw adds the pose's base vertex, so the combined mesh can exceed 65,535 vertices. Identical poses also share vertex data. Both direct and indirect Vulkan draws use these offsets. A pose ID selects precomputed bounds in constant time.

When looking for matching poses, the loader groups candidates by index count. It still checks the exact count, triangle order and vertex data before sharing a whole pose. It also reuses a scratch array to map vertices to their final indices. The vertex, index and pose arrays matched byte for byte for World 1-1, World 3 Tower and the 18-course replay.

For the 1,395 poses in `loft-run`, Callgrind counted 547.79 million instructions before these changes and 530.75 million after them with shared vertices (3.1% fewer). With compact vertices the count dropped from 563.60 million to 546.56 million (3.0% fewer). The Linux x86-64 release probe measured model construction, packing into a host buffer and destruction with courses already loaded. It excluded texture and palette transfers, Vulkan driver work and gameplay. These savings apply once when loading the models.

During paced play, [FrameChanges](frame_changes.hpp) compares the visible actors before submitting work to Vulkan. When it needs a new list, it exchanges two vectors with the model builder. The renderer consumes a read-only view before the next update. A room change keeps the allocation and resets the camera, terrain masks and draw history. Callers that supply temporary lists still get a private snapshot. The [renderer’s per-image history](../include/g3/actor_history.hpp) tracks what actually reached each image separately.

On the 61,998-update `coast-run` replay, exchanging buffers avoided 53,859 list copies (11,513,996 bytes on Linux x86-64). The comparison buffer grew from 1,040 to 8,788 bytes of peak reserved space and allocated once across all rooms. The [camera](../include/g3/terrain.hpp) also uses a 2,000-byte read-only table for the five coin and timer digits. The packed word still carries the same animation flags and switches to the transition phase during a wipe.

Item and Koopa sprites share the same buffer. The loader builds cropped quads for emerging items, reads [Koopa frame geometry and durations](../../src/ov011/file_table_slot_oam_entries.cpp) and shares texture data between mirrored poses. Four 256-color palettes expand once to RGBA8 using the LCD color conversion. The [actor shader](../shaders/g3.frag) looks up the texture index and the expanded color. Index zero stays transparent. The graphics pass rasterizes the current poses within a bounded area. If poses, transforms and materials match the last draw into the actor image, the compositor reuses the pixels. With a shared image, the host copies the corresponding 96-byte coverage mask alongside the 16-byte camera into the next upload slot. With three images the matching mask stays in that slot. A change to the mesh, texture or palette invalidates all retained actors. Each pose has its own bounds computed from its indices. The boss and both door leaves use poses prepared once when an arena is reachable. No skeletal animation runs on the CPU during play.

Each actor image keeps the clipped screen rectangles used to draw it. A draw that is offscreen has an empty range. A rotating board or curved platform can have several strips. The renderer preserves their separate bounds, including clipping at pipe edges. Each strip uses eight bytes on the CPU, plus four bytes per actor for the end of its range. The next projection uses separate scratch storage so a shared attachment keeps the old positions until the compositor has marked both views.

The [portable actor history](../include/g3/actor_history.hpp) compares draws once for each distinct image involved in a frame. With a shared color image, the reuse decision, projection cache and compositor use the same comparison. A retained pass can also share its damage mask with the compositor. When the list length stays the same, the host copies only changed records into history, even if stationary draws lie between two changes. A continuous group of changes uses one bulk copy. A resized list reuses projections in its common prefix and suffix and replaces all draw records. A matching draw can reuse its projected rectangles. A change confined to the palette or lava animation also reuses the rectangles and repaints the covered tiles. If every change on the target image is of this kind, the renderer keeps the complete tile mask, visible area and clipped rectangles. This saves a traversal of the geometry bounds and mask writes for shared color and for rotating images with retained clears. Mesh or texture uploads still invalidate history. A position or shape change marks all old and new rectangles of the affected draws, including any overlapping parts of a stationary actor. When all draws change, the host combines both complete tile masks. A hit on a rotating image still compares against the immediately preceding frame. Replacing meshes, textures or palettes invalidates the saved draw lists.

The generated Vulkan test places 16 stationary triangles between two moving draws. Each moving draw leaves one tile and enters another per tick. Over 24 ticks the [previous renderer](https://github.com/Parm-1/nsmbds-remaster/commit/640cbbe273d04527098e623914077b85f6ad2b17) needed 480 terrain groups and projected 432 actors. The new path needs 96 groups and 48 fresh projections, reusing 384 sets of bounds. Both paths still issue 432 actor instances. The test compares every pixel with a full redraw at 1× with shared color and instancing, and at 4× with rotating attachments and fixed draws. The reference changes an unused palette entry on every frame to invalidate actor history. These work counts exclude the initial draw and describe this generated scene. The effect on total CPU time and device energy depends on how many actors remain stationary during gameplay.

When device-local memory is also CPU-visible, cached and coherent, the loader writes the complete mesh bank directly to its destination. This avoids a mesh-sized staging allocation, a buffer copy and a queue drain on the first load. Other devices use a staging buffer and one transfer. Replacing meshes waits for earlier draws to finish on either path.

The standalone player rotates three CPU upload buffers and command sets. By default they point to one persistent RGBA8 actor image. On the same graphics queue, a render pass dependency orders the next clear after earlier color writes, compute and fragment samples, and capture reads. This also covers scaled windows where a display pixel reads an actor texel at a different coordinate. The CPU still waits only when reusing a busy slot. The full DS player keeps its three independent color images.

| Actor scale | One image | Three images | Saved |
| --- | ---: | ---: | ---: |
| 1× | 192 KiB | 576 KiB | 384 KiB |
| 4× | 3 MiB | 9 MiB | 6 MiB |
| 8× | 12 MiB | 36 MiB | 24 MiB |
| 12× | 27 MiB | 81 MiB | 54 MiB |

The table counts uncompressed color data at 256 × 192 times the internal scale on each axis. On the headless `ridge` replay, one image reduced actor passes from 14,242 to 13,738 across 16,553 ticks. The savings depend on how often a pose repeats.

All slots share a single transient D32 depth image. A render pass clears its region and discards depth on completion. A framebuffer-local dependency orders overlapping depth accesses. Allocation alignment, compression and lazy device memory can change the physical cost.

The Star Coin uses a single mesh with 290 vertices and 864 indices. Storing the 64 angles separately would take 18,558 vertices and 55,296 indices. The host selects one pair of fixed-point values from the original sine table. The vertex shader uses the pair to rotate positions and normals, generate texture coordinates and evaluate the lighting. Coverage accounts for depth as the model turns.

On the first camera submission after a course load, [a compute shader](../shaders/terrain.comp) updates the [affected bands](#measure-terrain-atlas-updates) of the static panels and both scrolling layers in a 3.5 MiB device-local atlas. The mutable cell grid remains independent. Picking up a coin, hitting a block or switching between rooms with identical graphics keeps the atlas intact.

For animated panels the same compute pass resolves both flips and records the palette bank and frame-zero byte offset in each existing 32-bit atlas entry. Four adjacent texels share the same source word. Each 1 KiB animation block holds two rows of four 128-byte frames. The block number selects the coin, brick or question-block animation bits in the camera options. At draw time the shader adds the current frame offset and reads the indexed color. Before tick 11 the question blocks still use the original contiguous characters 2 through 5. The atlas size, CPU uploads and number of Vulkan passes stay the same.

The generated animation test checks all 16 animated character IDs across 16 palette banks, all four flip combinations and all four frames, including the switch at tick 11. A CPU reference reads the original character and palette arrays directly. The test checks 655,360 RGBA pixels across single- and paired-pixel Vulkan workgroups, including transparent texels showing the background.

One invocation expands a 32-bit word holding four adjacent color indices. A horizontal flip swaps the two words of a tile row and reverses the four colors within each word. A zero word writes four transparent pixels without fetching the palette. A full update takes 229,376 invocations for 917,504 output pixels.

For Vulkan and the translated `g3_terrainAtlas` Metal kernel, dispatch 16 × N groups of 8 × 8 threads per batch. N is the number of changed rows in the batch. Pass `AtlasBatch.runs` as four unsigned 32-bit words. Vulkan uses the existing 16-byte push constant range. The generated Metal kernel takes the constant at buffer 1, between the terrain at buffer 0 and the atlas at buffer 2.

- Words 0–2 hold exclusive ends of the first three runs in dispatch rows. Unused boundaries are 224.
- Word 3 packs four unsigned byte offsets, starting at the least significant byte. For each run, subtract its starting dispatch row from its first absolute atlas row. Restart the dispatch row at zero for the next batch.
- For rows 2, 67, 222 and 223, use `{1, 2, 224, 0x00dc4202}` and N = 4. A full build uses `{224, 224, 224, 0}` and N = 224.

The writer uses aligned four-pixel vectors and the gameplay shaders read individual pixels. The 1,536 panels start at byte zero. The two 512 × 512 maps begin at byte offsets 1,572,864 and 2,621,440. Make the writes visible before the first terrain draw.

The [tile packer](../include/g3/terrain.hpp) uses a pointer-sized index during packing. An earlier optimization baked each group’s horizontal tile offsets into the lookup table. In an x86-64 Callgrind test with GCC 14, replaying the 64,897 gameplay masks plus 33 warmup submissions took 47,516,046 instructions, down from 50,024,989. This measures list preparation and copies to a simulated upload buffer. Both versions wrote exactly 14,023,476 bytes of tile IDs and band boundaries.

Each frame slot also keeps host copies of the foreground and near masks, map origins and per-row offsets. The two layers have independent offset tables, so updating one leaves the other resident. A geometry pass invalidates those copies because it shares the upload buffer. The renderer never reads back mapped GPU memory to make the comparison.

The camera uniform for each frame slot uses 1,392 bytes. The first 112 bytes hold camera and actor coverage. Window dispatch and comparison groups take the next 208 bytes. The terrain list uses 16 bytes for its aligned header and 768 bytes of storage for tile and run IDs. At offset 1,104, six vectors hold 24 unsigned 32-bit foreground masks in top-to-bottom order. Bit zero marks the leftmost tile. Set a bit only if every foreground sample in that tile is transparent and collision tint is off. Supply zeros when coverage is unknown.

The header’s last two words at bytes 328 and 332 hold the distant and near map origins. Decode each independently. With bit 31 set, bits 0–8 hold X and bits 9–17 hold Y. Add `line * 512` and mask with `0x3ffff` before applying the horizontal offset within the line. With bit 31 clear, the word holds only Y and the shader consults the horizontal table.

At byte 1,200, `projectedX[6]` packs 24 little-endian unsigned 16-bit entries per layer, distant first and top row first. Encode a common horizontal map offset of 0–511 as 1–512. Use zero for any row whose offset is unknown or varies by scanline. Clear both origin flags and the 96-byte table to use the per-line path everywhere. Update the offsets for the current camera even when the tile IDs stay unchanged.

At byte 1,296, `emptyNear[6]` holds 24 unsigned 32-bit masks in top-to-bottom order. A set bit skips the near layer for one 8 × 8 tile, starting at the left edge with bit zero. Supply zero for unknown coverage, including any row with a zero near offset. Vulkan and the translated Metal kernels use the same layout. Boolean specialization constant 3 (Metal function constant 3) defaults to true. Set it to false for direct sampling without a mask. The 48-byte actor records follow this uniform. Geometry and course rendering share the same upload allocation.

### Encoding terrain tile positions

Vulkan shades one 8 × 8 tile per workgroup. When only complete rows starting at the top need redrawing, the host dispatches a 32-column grid. Each group knows its tile coordinates without a list. An empty update needs no terrain dispatch.

On a mixed update, the [CPU](../include/g3/terrain.hpp) examines aligned sets of four adjacent tiles in each row. If all four changed, it sends a single byte for that run. Otherwise it sends a byte per changed tile. The [Vulkan shader](../shaders/terrain.comp) still shades exactly one tile per workgroup. It can now reconstruct a group of four even on a mostly empty row.

| Camera byte offset | Contents |
| ---: | --- |
| 320 | Number of workgroups assigned to runs, a multiple of four |
| 324 | Two little-endian 16-bit ends for individual tile IDs. The first counts tiles in rows 16–23 and the second counts tiles in rows 8–23 |
| 328, 332 | Distant and near map origins |
| 336 | Up to 576 individual tile IDs, at most 24 per row |
| 912 | Up to 192 run IDs, at most eight per row |

The first workgroups draw runs. Group `i` reads the byte at `912 + (i >> 2)`, multiplies it by four and adds `i & 3`. The result is a screen tile index from 0 to 767, with X in the low five bits. The remaining groups subtract the run workgroup count to get a byte index starting at 336. Each byte stores X in the low five bits and the row within an eight-row band in the high three bits. The two end positions select the band.

For example, marking columns 8–11 and 31 on row 23 needs two ID bytes. The first four workgroups share run ID 186. The fifth reads tile ID 255 in the bottom band. A full row in a mixed update needs eight run IDs, up from one row ID in the previous format. A grid of complete rows starting at the top still needs no IDs.

Both sequences start at the bottom of the screen. Each of the three upload slots keeps 24 masks and 25 pairs of 16-bit end positions (196 CPU bytes), plus an eight-byte copy of the last list header. A change to the top HUD can leave the lower screen's IDs in place. The CPU rebuilds the changed row and those above it, skips empty copies and writes each changed header word separately. Geometry can overwrite the list and its header, so the next list restores both words even if they are zero. The camera uniform stays at 1,392 bytes.

#### Four-tile runs on the 19-course replay

The baseline is [`ff3cbe5`](https://github.com/Parm-1/nsmbds-remaster/commit/ff3cbe588fa2d7419b5fc6f1a36f5e886d3af903). Both Linux x86-64 players ran the same USA cartridge and 69,454 updates at 1× on Mesa llvmpipe. They skipped 6,188 unchanged frames and dispatched 19,349,990 terrain workgroups. The same 11,082,491 groups skipped the foreground and 6,983,687 skipped the near background.

| Work on `reef-run` | Previous | Four-tile runs | Change |
| --- | ---: | ---: | ---: |
| Terrain list and header bytes in the headless player | 11,238,876 | 6,511,872 | −42.06% |
| List and header bytes in a replay of scenery masks for layered windows | 9,191,490 | 5,438,846 | −40.83% |
| CPU instructions for the headless list and simulated uploads | 42,815,154 | 58,919,515 | +37.61% |
| CPU instructions for the window list, simulated uploads and counting occupied actor tiles | 73,806,669 | 53,124,376 | −28.02% |

The CPU tests used GCC 14.2 at `-O3` for baseline x86-64 and Callgrind. They replayed the recorded damage masks from 63,266 rendered updates and 32 warmup submissions through three simulated slots. The headless path includes actors in terrain damage. The layered window uses the scenery masks before actor damage and counts the tiles that could need an actor overlay. The two paths start with different inputs.

Finding four-tile runs costs more CPU instructions than identifying complete rows. On the layered window path, counting all 24 mask rows together more than offset that cost on this build. The portable implementation sums counts in byte lanes. Builds with hardware population count can process two rows per instruction. ARM64 NEON counts six vectors and sums them once. These measurements exclude simulation, the driver and frame timing. They describe bytes written by the host and CPU work in the specified routines. Power and frame time still need testing on a physical GPU.

The [portable tests](core_tests.cpp) independently decode cached lists, including a screen containing 576 singles and a screen containing 192 runs. The [Vulkan tests](tests.cpp) redraw selected tiles in red over a black background and check every pixel. To reproduce the player counters, set `previous` to the earlier player and `rom` to your own USA cartridge dump.

```sh
python3 renderer/course/benchmark.py --player build/linux/course/g3_course --previous "$previous" \
  --rom "$rom" --route reef-run --scale 1 --terrain-threads 32 --actor-vertices compact \
  --near-mask on --skip-unchanged --timestamps --runs 3
build/linux/course/g3_course_tests --verify-reef-run "$rom" --scale 1 --compact
```

#### Reusing terrain dispatches

Each Vulkan upload slot retains a `VkDispatchIndirectCommand`. A width of 32 selects a grid. A width of one selects the tile list. The first dispatch sets all three dimensions, including a depth of one. Once the slot fence signals, the CPU writes only the width or height that changed. Switching from a single full row to one listed tile changes just the width. Geometry leaves the command intact because it lives beyond the shared upload range.

On the 20-course `haunt-run` replay, [860e0ec](https://github.com/Parm-1/nsmbds-remaster/commit/860e0ecc0de74ed56edc762da95a252db32652e3) and the updated player each submitted 73,267 frames and dispatched 23,207,029 terrain workgroups. Of 72,914 dispatches, 11,370 reused both dimensions, 58,021 changed only the height, 46 changed only the width and 3,477 changed both. The two list header words changed independently on 11,843 submissions.

| CPU writes to mapped Vulkan memory after warmup | Before | After | Bytes saved |
| --- | ---: | ---: | ---: |
| Tile IDs and list headers | 7,569,809 | 7,522,437 | 47,372 |
| Indirect terrain commands | 274,360 | 260,084 | 14,276 |
| Combined | 7,844,169 | 7,782,521 | 61,648 |

The 1× headless comparison used Linux x86-64 and Mesa llvmpipe. In a separate Callgrind test, GCC 14 at `-O3` replayed the same tile masks through three simulated slots. Preparing the lists and indirect commands took 67,357,206 instructions, down from 68,503,922 (1.67%). This included 32 warmup submissions. Independent decoders on x86-64 and emulated ARM64 recovered the requested tiles. These measurements cover part of the CPU work. GPU time and power use still need measurements on hardware.

```sh
build/linux/course/g3_course --rom "$rom" --play --route haunt-run --frames 81047 \
  --headless --scale 1 --skip-unchanged --near-mask on --actor-vertices compact --terrain-threads 32 --timestamps
build/linux/course/g3_course_tests --verify-haunt-run "$rom" --scale 1 --compact
```

#### Earlier dispatch measurements

The 1× headless `tower3-run` replay on Linux x86-64 covered 68,854 gameplay ticks. Of 62,774 submissions, 310 needed no terrain pass. The [previous build](https://github.com/Parm-1/nsmbds-remaster/commit/ac53a832fb04755792d59fad2e8fc6b7edd5a7af) wrote 12 bytes for each of the 62,464 dispatches. The [updated renderer](https://github.com/Parm-1/nsmbds-remaster/commit/d4706df07367bd977b33a119bb53e64bf44efe43) wrote **233,896 bytes instead of 749,568** for those commands, a **68.8% reduction**. Both versions dispatched 19,494,176 workgroups and wrote 11,264,923 bytes of tile IDs and list headers.

| Change within one slot at `d4706df` | Dispatches | Bytes per dispatch |
| --- | ---: | ---: |
| Same dimensions | 9,560 | 0 |
| Height only | 50,119 | 4 |
| Grid to list or list to grid | 2,785 | 12 |

To reproduce these earlier totals with a local ROM, run the following from the repository root at `d4706df`. Compare `terrain_dispatch_bytes` with `12 × terrain_dispatches`. The player excludes warmup from both counters.

```sh
build/linux/course/g3_course --rom "$rom" --play --route tower3-run --frames 68854 \
  --headless --scale 1 --skip-unchanged --near-mask on --actor-vertices shared --terrain-threads 32 --timestamps
```

The portable packer now keeps its row and output indices at pointer width. An isolated x86-64 Callgrind test with GCC 14 replayed the same damage masks, including 32 warmup submissions. Preparing tile lists and indirect commands in simulated upload memory took 43,879,460 instructions, down from 46,304,273 (5.2%). The list headers, IDs and indirect commands matched the previous build byte for byte across all 62,806 submissions on x86-64 and under ARM64 emulation. These measurements cover CPU work and mapped writes. Frame time, GPU memory traffic and energy use need separate measurements on the target hardware.

#### Measuring tile list traffic

This earlier comparison used the complete-row encoding that preceded [four-tile runs](#four-tile-runs-on-the-19-course-replay). The 1× headless Linux replays used `--skip-unchanged --terrain-threads 32 --near-mask on` on Mesa llvmpipe. The [previous build](https://github.com/Parm-1/nsmbds-remaster/commit/1b133a24190f4db375b080a349f41b54e4693473) listed each tile individually on mixed updates. Both builds finished with the same player state, frame submissions, terrain workgroup counts and final images.

| Route | Updates | Submissions | Terrain groups | Previous bytes | New bytes | Reduction |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `run` | 450 | 449 | 112,559 | 88,778 | 75,355 | 15.1% |
| `doorway` | 1,600 | 1,512 | 602,943 | 303,409 | 182,455 | 39.9% |
| `hall` | 1,988 | 1,988 | 1,117,483 | 447,073 | 240,360 | 46.2% |
| `coast` | 4,828 | 4,546 | 1,531,227 | 1,349,797 | 931,570 | 31.0% |
| `drain` | 5,305 | 4,870 | 1,973,684 | 1,398,576 | 982,705 | 29.7% |
| **Total** | 14,171 | 13,365 | 5,337,896 | 3,587,633 | 2,412,445 | 32.8% |

An isolated x86-64 Callgrind replay of the five sets of damage masks, including 32 warmup submissions per route, used 8,599,646 instructions for list preparation and simulated uploads, down from 9,752,987 (11.8%). These counts describe one part of CPU work. All threads in a workgroup take the same new branch when decoding a list. The table measures bytes written by the host. Driver transfers, frame time and energy use depend on the device.

To compare two release builds, set `previous` to the older player and run the same route and options on both.

```sh
python3 renderer/course/benchmark.py --rom "$rom" --player build/linux/course/g3_course \
    --previous "$previous" --route doorway --scale 1 --skip-unchanged \
    --terrain-threads 32 --near-mask on --runs 5
```

#### Earlier tile encoding

These historical counts isolate the change to byte IDs using the same 1× headless replays as [1066d8b](https://github.com/Parm-1/nsmbds-remaster/commit/1066d8b999c00189920b88057106592a370e33c2). They include the boundary words in every update. The number of workgroups stayed the same during that change. See [incremental rendering](#verify-incremental-rendering) for the later reductions from scrolling.

| Route | Terrain groups | Previous list bytes | Packed list bytes | Reduction |
| --- | ---: | ---: | ---: | ---: |
| `stars` | 626,306 | 1,052,040 | 546,052 | 48.1% |
| `relay` | 1,567,921 | 2,713,084 | 1,396,006 | 48.5% |
| `ridge` | 4,465,259 | 6,585,882 | 3,389,493 | 48.5% |

#### Transparent sprite borders

When [loading a sprite](models.cpp), the port finds the smallest rectangle containing every nonzero palette index. Index zero stays transparent across palette changes. A mirrored or rising sprite gets its own insets. [Actor coverage](../include/g3/actors.hpp) subtracts those insets once when it builds the bounds for a pose. The renderer still submits the original vertices and texture coordinates. Moving the vertices to the visible edges changed one sampled pixel in the underwater route at tick 469.

These are post-warmup counters from two Linux builds with the same gameplay, on Mesa llvmpipe at 1×. Only the coverage calculation changed. Both used `--skip-unchanged --actor-vertices compact --terrain-threads 32 --near-mask on --timestamps`.

| Route | Clear mode | Terrain workgroups before → after | Actor instances before → after | Actor pixels before → after |
| --- | --- | ---: | ---: | ---: |
| `lagoon` | `bounds` | 1,896,944 → 1,883,384 | 25,820 → 25,565 | 114,109,504 → 112,701,440 |
| `lagoon` | `retained-rectangles` | 1,896,944 → 1,883,384 | 24,855 → 24,613 | 28,174,528 → 26,870,016 |
| `pumpkin` | `bounds` | 812,602 → 812,539 | 6,093 → 6,092 | 34,798,208 → 34,857,792 |
| `pumpkin` | `retained-rectangles` | 812,602 → 812,539 | 4,994 → 4,985 | 4,889,728 → 4,872,128 |

`actor_pixels` counts the area cleared for actors. With [retained rectangles](#retain-actors-and-clear-occupied-tiles), the underwater replay cleared 4.63% fewer pixels and the Ghost House replay cleared 0.36% fewer. The default `bounds` mode can reuse a command with a larger clear rectangle. On `pumpkin` it reused three more commands and cleared 0.17% more pixels. The `hill` control showed no change in the three counters with `bounds`. Actual frame time and energy use need measurement on the target GPU.

#### Actor visibility and lighting

Automatic and instanced modes use the same bounds calculation for tile coverage and visibility. Even one visible strip of a rotating platform retains the whole mesh. The renderer keeps every projection in the image history so a hidden actor can reappear in its original slot. Automatic mode only copies the draw list when it needs to remove hidden meshes. Instanced mode groups consecutive visible instances with identical indices, base vertex and scissor. It preserves submission order. At a pipe mouth, the player gets a separate scissor to hide the portion inside the pipe at every internal scale.

The portable model loader keeps lighting channels ready between material writes. For a single white light in slot zero with grayscale ambient and diffuse colors and no specular or emission term, it evaluates brightness once and copies the rounded result to all three channels. Changes to light color or material take effect on the next normal. The light mask still latches at the start of each primitive. Other materials process enabled lights in register order and skip the specular calculation for a zero coefficient. This work occurs when preparing poses on the CPU, before the Vulkan mesh upload.

When compacting a pose, the loader chooses a lookup bucket from the vertex position or, for the [player body and head](#measuring-player-animation-load-time), the texture coordinates. It still compares all 36 bytes before reusing a vertex so texture seams, normals, colors and materials stay distinct.

The [vertex shader](../shaders/actor.vert) reads 28 bytes per instance for the transform, palette and animation flags. In automatic and fixed modes, a 20-byte indirect command precedes each instance in a 48-byte record. Instanced mode writes separate commands with the first instance and instance count. Both streams occupy the same upload allocation. Devices with multi-draw indirect and indirect first instances can issue adjacent draws that share a scissor in one call. Other Vulkan 1.1 devices use a single indirect draw or direct indexed draws with the same instance ranges.

Each of the three upload slots keeps a CPU copy of its first 32 commands and 32 instances, plus the last indirect count. The host compares packed records at their final indices after clipping and grouping. Identical records need no writes. Later records always pass through, so this cache places no limit on the number of actors. The three copies use 4,608 bytes for records plus their counters. A raw geometry submission invalidates the slot before overwriting the same memory.

Animation poses often share a local index sequence. If only the base vertex changes, [the uploader](../src/vulkan.cpp) writes the four-byte `vertexOffset` in place. A change to the index range, instance count or first instance still replaces all 20 bytes. A cached instance has three independent regions. The host checks XY first, then compares the remaining 20 bytes together because a moving actor often keeps the same scale and appearance.

| Instance offset | Bytes | Rewritten when |
| ---: | ---: | --- |
| 0 | 8 | X or Y changes |
| 8 | 12 | Horizontal scale, depth or vertical scale changes |
| 20 | 8 | Palette, effects, animation flags or rotation changes |

In the generated scene with 16 stationary actors and two moving actors, the test lets all three slots warm up for six ticks. Over the next 18 passes, the host writes 288 bytes in either layout. Rewriting all records would take 9,432 bytes with instancing or 15,552 bytes with 18 indirect draws per pass, before any optional count writes. These figures describe host stores to the upload buffers. Measure CPU time and energy on the target device to account for the cost of the comparisons and the memory system.

For the translated `g3_actorVertex` entry point, a Metal vertex descriptor can read the two streams used by instanced mode. Use a 36-byte stride per vertex and a 28-byte stride per instance, both with step rate one. Offsets are relative to the corresponding stream.

| Attribute | Value | Stream | Byte offset | Metal vertex format |
| --- | --- | --- | ---: | --- |
| 0 | Position | Vertex | 0 | `.float4` |
| 1 | Texture coordinates | Vertex | 16 | `.float2` |
| 2 | Color | Vertex | 24 | `.uchar4Normalized` |
| 3 | Texture and palette mode | Vertex | 28 | `.uint2` |
| 4 | Anchor, horizontal scale and depth | Instance | 0 | `.float4` |
| 5 | Vertical scale | Instance | 16 | `.float` |
| 6 | Palette offset and animation flags | Instance | 20 | `.uint` |
| 7 | Rotation, rope bend or wave phases | Instance | 24 | `.short2` |

For the shared layout, use `g3_sharedActorVertex` from the generated `sharedActorVertex.metal`. Bind the attribute table as a read-only array of `uint4` at vertex buffer 0, with the vertex and instance streams at separate buffer indices. Set the vertex stride to 20 bytes. Location 0 is `.uint4` at offset 0 and location 2 is `.uchar4Normalized` at offset 16. Omit locations 1 and 3. Keep instance attributes 4–7 unchanged. The fourth word of location 0 packs the palette mode in the upper half and the record index in the lower half. Each record holds the float bits of position W, S and T followed by the texture word.

For the compact layout, use `g3_compactActorVertex` from `compactActorVertex.metal`. The vertex stride is 16 bytes. Location 0 is `.uint4` at offset 0 and location 2 is `.uchar4Normalized` at offset 12, so both read the last word. Keep the instance stream unchanged. At vertex buffer 0, each table record contains five scalar `uint` fields in order W, S, T, texture and palette mode. Preserve the 20-byte stride. A Metal `uint4` followed by a `uint` would add padding. The build validates SPIR-V and translates the shader to Metal. Device testing is still required.

Bits 26–27 of attribute 6 select the interpretation of attribute 7. Zero keeps the ordinary rotation or platform transform. One supplies the horizontal and vertical rope bend in 1/128 pixels. Two supplies two signed phases with 65,536 units per revolution. For the wave mesh the low 16 bits of attribute 6 select the texture offset in eight-byte units. Other indexed materials use bits 0–25 for the palette offset.

Each indexed draw contains five 32-bit words in order, matching `MTLDrawIndexedPrimitivesIndirectArguments`. Use the index count, instance count, first index in 16-bit elements, signed base vertex and first instance. The Metal vertex formats above describe storage before vertex fetch converts colors and extends the two signed shorts. Apple SDK compilation and device tests are still pending.

In both automatic and instanced modes, the player checks for `VK_KHR_draw_indirect_count`, multi-draw support, indirect first instances and a sufficient device draw limit. An eligible submission writes a four-byte count after the slot’s geometry storage. The GPU reads that count and the instances from the same upload buffer with `vkCmdDrawIndexedIndirectCountKHR`. The host updates them only after both slot fences retire.

The renderer chooses the largest supported batch limit among 4, 8 and 16 draws at every internal resolution. A group can grow or shrink within the limit without a new recording. Each draw can cover multiple instances. Custom scissors, larger groups and devices without the required features use fixed draw counts.

#### Reuse scene commands across changes in actor visibility

Each of the three frame slots keeps up to eight recordings for actor draws and captures. After the slot fences signal, the host checks recent recordings for the same actor and terrain passes, transition state and capture mode. The draw limit or fixed count and the scissors must also match. Only draws with custom scissors need a saved list of rectangles. A miss uses a free entry or replaces the least recently used one. Transfers, atlas rebuilds, initial image transitions and direct indexed draws use a separate one-time command buffer. Rebinding the output or replacing the actor mesh invalidates the affected recordings.

The Vulkan backend packs the validated draw count and seven independent pass flags into one integer before it searches the eight entries. Each recording stores its clear area in pixels. A match still has to cover the entire requested rectangle and use the same scissors. If the most recent recording fits the tighter pixel budget, the host can submit it immediately without updating the eviction order.

A frame without an actor draw or capture can use a direct lookup. Each slot allocates up to five additional command buffers on demand. One skips shading altogether. The others handle ordinary or transitioning scenery, either by itself or combined with the previous actor image. At higher window scales the window pass overlays the actors, so both cases share the scenery recording. These commands have no scissors or actor render area. They leave the eight recently used recordings in place. Rebinding the output or replacing the meshes invalidates both sets.

With `--actor-clears bounds`, automatic and instanced modes round the visible bounds outward to whole 8×8 native tiles. The render area must cover this rectangle. The host limits extra clearing on both new and cached recordings using the table below. Multiply the pixel budget by the square of the internal scale to get the allowance in the actor image. This policy leaves the actor resolution, sample positions and camera unchanged.

| Internal scale | Extra native pixels per pass | Expansion step in native pixels | Stationary edge margin |
| --- | ---: | ---: | ---: |
| 1× | 12,288 | 32 | 2 |
| 2× and 3× | 8,192 | 16 | 2 |
| 4× and higher | 4,096 | 8 | 0 |

The first match within half the budget wins. For a larger match the search normally continues for a tighter fit. Only a miss needs a motion estimate. An edge that jumps more than 16 native pixels often comes from a newly visible actor and gets no padding. Receding edges normally get no padding.

For groups up to 64 native pixels wide, each outward pixel adds one expansion step, up to 32 pixels of padding. Wider groups at 1× get one step. The [1× motion rules](#predicting-actor-movement-at-native-scale) adjust these margins for small movements.

For wider groups at 2× and above, each actor color target keeps an extra eight bytes of unpadded bounds. The host checks each edge independently. On the first outward movement it adds four native pixels at 2× or 3× and none at 4× or above. After two consecutive outward movements of 1–16 pixels, it adds one step per pixel of the latest horizontal movement or half a step per pixel of vertical movement, capped at 32. Extending a wide area vertically clears an entire row of tiles. If the padded area exceeds the budget, the host tries half these margins once. All modes fall back to the required rectangle if the result still exceeds the limit.

After a complete search, the slot remembers the rectangle for which its most recent recording was the smallest fit. If the next request covers that rectangle and the same recording still qualifies, a smaller match would also have passed the earlier search. The host can stop after checking the first entry. It still checks the pass flags, pixel budget, bounds and scissors. Promoting a different entry on an early match discards that result.

An instrumented 1× `gallery` run on Mesa llvmpipe compared the old and new searches on the same submissions. It checked hits, render areas and eviction order. Across 3,151 actor lookups, the search examined 8,842 entries, down from 11,026 (19.8% fewer). All choices matched. This measures CPU lookup work. GPU time, frame rate and energy use require separate measurements.

Commands that run only once skip the motion estimate. Submissions for transfers, atlas updates, initial layout transitions or direct draws clear just the current tile bounds. For example, an initial 6×6 triangle inside one tile clears 16×16 pixels at 2× scale.

On Linux x86-64 with Mesa llvmpipe, the default `bounds` path submitted all 65,497 updates of `fence-run` at 1×. The table counts CPU command recordings and actor render areas. Actual clear cost depends on the GPU.

| Build | Fresh scene recordings | Actor clear area in pixels | Actor passes |
|---|---:|---:|---:|
| [Before one-time clear trimming](https://github.com/Parm-1/nsmbds-remaster/commit/89b477395526ba8cde930d3ad66ef80c8291f7c4) | 6,329 | 1,400,158,336 | 55,645 |
| [One-time clear trimming](https://github.com/Parm-1/nsmbds-remaster/commit/29210b1135a32bb842b68a3a2c2e00a5d14a6475) | 6,329 | 1,399,158,784 | 55,645 |
| Separate dispatch recordings and limit motion prediction | 5,888 | 1,395,863,680 | 55,645 |

The last change saved 441 recordings (7.0%) and cleared 3,295,104 fewer actor pixels (0.24%). The final RGB capture and gameplay state matched. All three builds used 18,753,292 terrain workgroups.

The following checks compare automatic bounds at every update with fixed draws, a full terrain redraw and independent actor images. The first covers the World 3 tower opening at 4×. The second follows all 65,497 inputs from World 1-1 at 1×. Both compare all four output channels.

```sh
build/linux/course/g3_course_tests --verify-bounds "$rom" --scale 4
build/linux/course/g3_course_tests --verify-bounds-run "$rom" --scale 1
```

The `fixed` comparison mode retains the previous alignment of 32, 16 and eight native pixels at the respective scales. Its cached area may cost up to 50% more than a new recording. All modes clear every tile the compositor can sample.

The 16,553-tick headless `ridge` replay submits every tick. The table compares [b812400](https://github.com/Parm-1/nsmbds-remaster/commit/b8124005bcb491c28fdbdb7f3bc16ba4c49c2c2a) and [the four-entry cache](https://github.com/Parm-1/nsmbds-remaster/commit/2ca1666c1b22ee457654007fd5ae2a25ea0c2953) before the background strip optimization. Both issued 14,242 actor passes on Mesa llvmpipe with multi-draw indirect. The table counts CPU recordings and pixels in the actor render areas. Measure execution time and power on the target GPU separately.

| Scale | Fresh recordings before | Fresh recordings with cache | Actor pixels before | Actor pixels with cache |
| --- | ---: | ---: | ---: | ---: |
| 1× | 3,938 | 2,613 | 343,467,008 | 342,379,520 |
| 4× | 6,298 | 5,093 | 4,281,412,608 | 4,205,812,736 |

#### Predicting wide actor movement at higher resolutions

The World 1-1 `finish` replay uses 2,725 inputs and submits 2,471 frames with unchanged frames skipped. On Linux x86-64 with Mesa llvmpipe, these are the results against [f88b558](https://github.com/Parm-1/nsmbds-remaster/commit/f88b558eac6d0288f888ce770aecfd81ea32f174). The final gameplay state and RGB image matched the baseline at each scale.

| Scale | Fresh recordings before → after | Actor pixels cleared before → after |
| --- | ---: | ---: |
| 1× | 293 → 293 | 25,899,008 → 25,899,008 |
| 2× | 396 → 391 | 89,373,696 → 88,940,544 |
| 4× | 623 → 576 | 304,446,464 → 305,655,808 |

At 4× the host recorded 7.54% fewer scene commands for 0.40% more actor pixels cleared. The balance varies by course. Measure elapsed time and power separately on each device.

To reproduce, run both executables with a fresh output path for each replay. Set `scale` to 1, 2 or 4. Subtract `reused_commands` from `rendered_frames` for fresh recordings and compare `actor_pixels` and the two output files.

```sh
"$player" --rom "$rom" --play --headless --route finish --scale "$scale" --skip-unchanged --dump "$output"
```

#### Predicting actor movement at native scale

At 1× the renderer leaves 16 pixels of room when the top or bottom edge moves outward by one pixel. For example, near the top of a jump this can avoid clearing two extra tile rows. An edge that moves inward by up to four pixels keeps the two-pixel stationary margin. The same command can then cover a small reversal across a tile boundary. [The motion test](tests.cpp) checks the cleared pixels, command reuse and the four-pixel cutoff.

These rules apply when recording a new pass with automatic or instanced batching and `--actor-clears bounds`. They leave the required area, the maximum extra area, the cache size and all scales above 1× unchanged. The viewport and actor geometry stay the same.

The comparison for [961f902](https://github.com/Parm-1/nsmbds-remaster/commit/961f902e08f19f7085937b2be29ccf56b92df686) uses [d5dc85c](https://github.com/Parm-1/nsmbds-remaster/commit/d5dc85c6186d2bf7f865699c0b60f97a4b6f2b17) as the baseline on Linux x86-64 with Mesa llvmpipe. Both players use the same inputs, one shared actor image and 1× rendering. Each row is a separate run. The longer replay includes parts of the shorter ones.

| Replay | Inputs | Fresh recordings before → after | Actor pixels cleared before → after |
| --- | ---: | ---: | ---: |
| `haunt-run` | 81,047 | 7,283 → 7,192 | 1,642,867,456 → 1,638,716,800 |
| `haunt` | 7,426 | 672 → 660 | 71,384,320 → 70,979,520 |
| `shortcut` | 6,512 | 589 → 564 | 65,796,864 → 66,047,680 |
| `lagoon` | 4,767 | 511 → 527 | 112,701,440 → 111,413,888 |

On `haunt-run` the CPU recorded 91 fewer scene commands (1.25%) and the actor render areas covered 4,150,656 fewer pixels (0.25%). Both runs submitted 73,267 frames, drew 67,869 actor passes and dispatched 23,207,030 terrain workgroups. The shorter routes show the tradeoff. The secret exit reused more commands with a slightly larger clear area. World 3-3 used more recordings to clear a smaller area. These counters measure work submitted to Vulkan. Measure CPU time, GPU time and power separately on each target.

To repeat the comparison, set `old` to the baseline executable and `rom` to your cartridge dump. The benchmark checks the final pixels and gameplay state before reporting the counters.

```sh
python3 renderer/course/benchmark.py --player build/linux/course/g3_course --previous "$old" \
  --rom "$rom" --route haunt-run --scale 1 --actor-vertices compact --actor-clears bounds \
  --terrain-threads 32 --near-mask on --skip-unchanged --runs 1
```

### Command reuse through the castle

The automatic mode ran the same 21,149 inputs as [0fe2172](https://github.com/Parm-1/nsmbds-remaster/commit/0fe21727e63d121b726e8659c15b5a63446c6733) on Mesa llvmpipe with indirect draw counts. Each run issued 18,142 actor passes, 76,854 indexed draws and 6,464,764 terrain groups. Both builds finished with the same gameplay counters and the same RGB image at each scale.

| Scale | Previous recordings | New recordings | Change | Previous actor pixels | New actor pixels | Change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1× | 2,634 | 1,922 | −27.0% | 498,016,256 | 465,805,248 | −6.47% |
| 2× | 4,135 | 2,682 | −35.1% | 1,781,212,160 | 1,739,482,624 | −2.34% |
| 4× | 5,659 | 4,088 | −27.8% | 6,560,985,088 | 6,546,764,800 | −0.22% |

Use `--compare-actor-batches` to compare both modes in the same build. At 2×, automatic mode cleared more pixels on the short run and fewer over the full castle route.

| Route | Fixed recordings | Automatic recordings | Fixed actor pixels | Automatic actor pixels |
| --- | ---: | ---: | ---: | ---: |
| `run` | 108 | 56 | 6,463,488 | 8,393,728 |
| `castle` | 4,651 | 2,682 | 1,774,606,336 | 1,739,482,624 |

The larger cache can retain up to 12 additional primary command buffers across all three frame slots. Driver memory use and energy per tick require measurements on the target device.

### Actor instancing on the six-course replay

These measurements predate the eight-entry cache, the new clear budgets and visibility filtering in automatic mode.

The `sky` route submits 19,161 ticks through World 1-5. In a 1× offscreen run on Mesa llvmpipe, both batching modes processed 64,308 candidate meshes on actor cache misses. Both dropped 141 meshes in wholly empty passes. Instanced mode skipped another 1,500 clipped meshes and saved 11,712 draws by instancing.

| Work over the replay | Auto (default) | Instanced | Reduction |
| --- | ---: | ---: | ---: |
| Indexed draw records | 64,167 | 50,955 | 20.6% |
| Mesh instances | 64,167 | 62,667 | 2.3% |
| Draw and instance bytes | 3,080,016 | 2,773,776 | 9.9% |
| Fresh scene command buffers | 2,471 | 2,316 | 6.3% |
| Actor pixels cleared | 414,269,440 | 388,646,144 | 6.2% |

This driver supports indirect draw counts. These historical totals use `20 × actor_draws + 28 × actor_instances` and exclude the four-byte count on each counted pass. Current builds report actual host writes in `actor_upload_bytes`, including changed counts. Actual memory traffic depends on the device.

For a timing check, the same release executable alternated modes on a shared Linux x86-64 VM with two Mesa llvmpipe workers and affinity to logical CPUs 0, 2 and 4. Four uncapped `sky` pairs gave the following medians.

| Measurement at 1× | Auto | Instanced |
| --- | ---: | ---: |
| Main-thread CPU time per tick | 23.75 µs | 21.10 µs |
| Process CPU time per tick | 1,069.81 µs | 966.62 µs |
| Frames per second | 940.37 | 1,152.63 |

Instancing finished faster in three pairs. Individual runs ranged from 908 to 965 fps in automatic mode and from 934 to 1,303 fps with instancing. An earlier comparison between separate development builds showed a 6.4% throughput loss on the same route. The software driver executes shaders on the CPU, and timing varied substantially on this host. Use the [same-build comparison](#compare-actor-batching) and [energy measurements](#check-power-use-on-hardware) to choose a mode on a physical device.

Two more alternating pairs ran the 3,116-tick `stars` replay at 4× in a 1920×1080 Xvfb window with pacing enabled and timestamp queries disabled. Automatic mode averaged 59.45 fps and instanced mode averaged 59.78 fps. Instancing reduced fresh recordings from 970 to 931 and main-thread CPU time from 211.06 to 207.90 µs per tick. Process CPU time increased from 12.51 to 13.20 ms per tick, and the median number of late ticks rose from 442 to 564. These mixed results are why individual mesh draws remain the default.
