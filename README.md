# New Super Mario Bros. DS — Native ports and remaster

**NSMBDS** brings *New Super Mario Bros.* for Nintendo DS to modern hardware. The native ports and the remaster are one project. The goal is to let players choose the original presentation or turn on remastered visuals in the same game.

The first target is a **native Linux port in C++ with Vulkan** on x86-64 and ARM64. It runs without an emulator and reads levels and artwork from your cartridge dump. The repository also includes a matching Nintendo DS decompilation and a melonDS player for the original game and performance comparisons.

[Play options](#native-ports-and-remaster-options) · [Linux players](#playing-on-linux) · [Build the port](#build-the-native-linux-port) · [Check coverage](#standalone-port-coverage) · [Benchmark](#benchmark-the-port-against-melonds) · [Find code](#repository-map-for-developers-and-coding-agents) · [DS decompilation](#nintendo-ds-decompilation)

## Native ports and remaster options

- **Native ports** aim to preserve the original 4:3 image, level data and gameplay timing. The standalone Linux build currently shows one gameplay view. The original dual-screen layout is available in the ROM player and planned for standalone play.
- **Remaster** uses a full-screen 4:3 view as its starting point. The planned overlay will bring information from the second screen into that view. The ROM player can preview the layout today. The custom overlay and remastered artwork are planned features.

Both options share the goal of keeping every part of the original image visible from 720p to 4K while minimizing CPU, GPU and battery use. The current builds expose different parts of that design.

## Playing on Linux

| I want to… | Start here | What runs |
| --- | --- | --- |
| Play a ported level or test native performance | [`g3_course`](#build-the-native-linux-port) | Portable C++ simulation and Vulkan graphics. Start at a course entrance. |
| Play from the title screen with sound and saves | [`g3_play`](#play-the-original-nintendo-ds-game) | The original DS program running in the melonDS 1.1 core on Linux x86-64. Choose two screens or one. |
| Develop the renderer or replay a graphics trace | [`g3_linux`](renderer/README.md#build-and-check) | Graphics samples and [captured frames](renderer/capture/README.md). Samples run without a ROM. |
| Rebuild the original DS program | [Matching build](INSTALL.md) | ARM9 code, overlays and libraries compiled with the original toolchain. |

### Standalone port coverage

**All 86 main-world course slots have a verified native clear.** These include 85 mapped courses and one spare cannon room. Each clear covers a tested route. All 18 alternate map exits also have tested routes. Unrestricted play and complete collectible coverage still need work. The linked replay covers 49 slots. The [World 1-A replay](renderer/course/README.md#world-1-a-shark-passage) visits the optional island and collects all three Star Coins. Both [World 2-A exits](renderer/course/README.md#world-2-a-spinning-pads) have replays. The upper pipe leads to the third Star Coin and the secret flag. The [World 3-A replay](renderer/course/README.md#world-3-a-water-striders) crosses the river and visits the upper room. The [three-coin route](renderer/course/README.md#world-3-a-mini-pipe) uses water-strider bombs to open the submerged Mini pipe. [World 3-B](renderer/course/README.md#world-3-b-pipe-maze) has a separate flag clear and a test of the lower pipe room. The [World 3-C replay](renderer/course/README.md#world-3-c-jumping-fish) collects all three Star Coins. The [World 4-1 replay](renderer/course/README.md#world-4-1-dorrie) rides Dorrie across the swamp and collects all three Star Coins. The [World 4-2 replay](renderer/course/README.md#world-4-2-seesaw-mushrooms) climbs into the clouds and returns through the pipe with all three Star Coins. The [World 4-3 replay](renderer/course/README.md#world-4-3-morays) swims past five giant morays and enters the bonus pipe. The [World 4-4 replay](renderer/course/README.md#world-4-4-wigglers) climbs two vines and collects all three Star Coins. The [World 4-5 replay](renderer/course/README.md#world-4-5-bob-ombs-and-drawbridges) opens a wall with a Bob-omb and crosses six drawbridges. The [World 4-6 replay](renderer/course/README.md#world-4-6-deep-swamp) rides Dorrie through the swamp and visits the bonus room for all three Star Coins. The [World 4-A replay](renderer/course/README.md#world-4-a-vines-and-wheels) swings across the poison and clears both bonus rooms. The [World 4 Ghost House](renderer/course/README.md#world-4-ghost-house) has a normal exit replay and a [three-coin route](renderer/course/README.md#world-4-ghost-house-three-star-coins) to the cannon. The [World 4 Tower replay](renderer/course/README.md#world-4-tower) turns two small net frames, collects the first Star Coin and defeats Bowser Jr. The [World 4 Castle replay](renderer/course/README.md#world-4-castle) crosses the swinging platforms and defeats Mega Goomba with three ground pounds. The [World 5-A bonus route](renderer/course/README.md#world-5-a-pulsing-mushrooms) climbs a vine to a spinning launcher and reaches the flag with all three Star Coins. The [World 5-B replay](renderer/course/README.md#world-5-b-ice-fields) uses the P Switch to reach the second Star Coin and takes all three to the normal flag. The [World 5-C replay](renderer/course/README.md#world-5-c-brick-bridge) builds the brick bridge and returns through the ceiling pipe. The [World 6-A replay](renderer/course/README.md#world-6-a-sand-tornadoes) enters the quicksand shaft and the giant Piranha Plant room to collect all three Star Coins. The [World 6-B replay](renderer/course/README.md#world-6-b-swinging-rods) uses the moving rods and a Paratroopa bounce to collect all three Star Coins. The [World 7-4 replay](renderer/course/README.md#world-7-4-spinning-platforms) links spinning platforms and spring mushrooms to reach all three Star Coins. The [World 7-5 replays](renderer/course/README.md#world-7-5-bob-ombs-and-cannons) reach both flags and use Bob-ombs to uncover the secret pipe. The [World 7-6 replays](renderer/course/README.md#world-7-6-vine-and-clouds) climb the vine and reach both flags. The [two World 7-1 replays](renderer/course/README.md#world-7-1-cloud-rails) take different pipes and cover all three Star Coins between them. In [World 7-2](renderer/course/README.md#world-7-2-steerable-lift), the player steers a rising platform through a shaft that wraps horizontally. Both exits of the [World 7 Ghost House](renderer/course/README.md#world-7-ghost-house) count as one clear. The [World 7-A replay](renderer/course/README.md#world-7-a-pipe-maze) follows the pipe maze in both directions and collects the first two Star Coins. The [World 7-3 replay](renderer/course/README.md#world-7-3-giant-wiggler) rides the giant Wiggler and collects the first two Star Coins. The [World 7-7 replay](renderer/course/README.md#world-7-7-rail-climb) follows the camera through a switchback on rail platforms and collects all three Star Coins. The [World 7 tower replay](renderer/course/README.md#world-7-tower) collects all three Star Coins and defeats the boss on a sliding floor. The [World 7 Castle replay](renderer/course/README.md#world-7-castle) rides two Snake Blocks, collects all three Star Coins and defeats the boss. Five [Warp Cannon courses](renderer/course/README.md#warp-cannons) have separate replays. Jump onto the barrel and press Down to launch. Press Enter after the fade to start the first course in the destination world.

The gameplay tests now reach all 176 course areas. An area counts after one simulation update, including targeted tests. Multiple camera views can share an area. The [World 5-3](renderer/course/README.md#world-5-3-ice-hills) and [World 8-2](renderer/course/README.md#world-8-2-cistern) Mini replays visit the last two side rooms from the regular entrances and continue to the flag. The [8-2 three-coin route](renderer/course/mini_detours.hpp) takes a different path through the brick shaft.

The linked replay clears seven in World 1, eight in World 2, six in World 3, seven in World 5, nine in World 6 and all twelve in World 8. After the [World 3 Tower](renderer/course/README.md#world-3-tower-climbing-nets), it reaches the [3-3 beach flag](renderer/course/README.md#world-3-3-underwater-entrance), takes the normal [Ghost House exit](renderer/course/README.md#ghost-house-exits) and defeats Cheepskipper. In World 5 the route goes from the snowfields through the ice cave, Tower and ice hills to the Ghost House, then across the moving mushrooms in 5-4 to Petey Piranha in the castle. [Print the course order](renderer/course/README.md#normal-course-order) without a ROM or GPU. Both World 3 Ghost House exits count toward the same slot. Use `--play --course 6-12` to enter the [spare cannon room](renderer/course/README.md#warp-cannons) directly. Its native replay, `--route warp-6`, launches toward World 8 without changing the normal map route.

The [World 1-2 secret exit](renderer/course/README.md#world-1-2-secret-exit) leads straight to the World 1 Tower. Use the last seesaw to reach the ceiling route. The `relay-secret` replay starts in World 1-1 and takes five Star Coins to the red flag. [`relay-stars`](renderer/course/README.md#world-1-star-coin-clears) keeps the Super Mushroom power-up and takes all six.

The [World 2 Tower bonus room](renderer/course/README.md#world-2-tower-rail-frames) is playable from the course entrance. Use `--play --course 2-8` for manual control or `--play --route wheel-bonus` to see the second Star Coin route through the boss.

In the [World 1 Tower](renderer/course/README.md#world-1-tower-hidden-passage), jump through the upper gap in the moving-block room. The ceiling pipe returns to the upper shaft. The `tower-passage` replay takes this shortcut, beats Bowser Jr. and continues toward World 1-4. For the red flag, start with `--play --course 1-7 --shell-reserve`. Release the Blue Shell in the hidden room and break through to the right pipe to unlock the World 1 cannon. The practice option supplies the item.

To earn a Blue Shell during play, start [World 1-A](renderer/course/README.md#world-1-a-shark-passage) with `--play --course 1-6`. Swim under the roulette block after the island and hit it when the shell appears. Catch it and keep it through the flag to carry the form into World 1 Castle. The `shark-shell` replay starts small with an empty reserve.

[World 2-3](renderer/course/README.md#world-2-3-secret-exit) has two verified exits. Hit the ceiling switch while the sewer is flooded to reach the high passage. The red flag opens World 2-A (slot 2-7). The normal exit continues to World 2-4.

Start the [World 5 Ghost House](renderer/course/README.md#world-5-ghost-house) with `--play --course 5-8` or press Enter after 5-3. Lure the Broozers into punching through the bricks, climb the stairwell and ride the lift to the normal exit. Watch from the entrance with `--route manor --frames 4945` or replay the first 26 clears with `--route manor-run --frames 105504`. For the secret flag, use `--route manor-secret`. It follows the hidden vine from the main hall, takes the alternate lift and collects the third Star Coin before opening the route to the World 5 cannon. Use `--route manor-stars` for all three Star Coins and the secret flag. The shorter `shaft` replay begins inside the second area.

Press Enter after the normal exit or start [World 5-4](renderer/course/README.md#world-5-4-moving-mushrooms) with `--play --course 5-4`. The camera moves continuously. Jump before the yellow caps sink and ride the rising caps to reach higher platforms. Bullet Bills aim at your height when they fire. Jump over them or land on top. Use `--route caps --frames 8848` to watch the crossing or `--route caps-run --frames 114351` to replay the first 27 clears from World 1-1.

Press Enter after 5-4 or start [World 5 Castle](renderer/course/README.md#world-5-castle-petey-piranha) with `--play --course 5-10`. Duck under the springboard, cross the checkpoint and press Up at the boss door. Dodge Petey Piranha’s dive and stomp him when he flips over. Collect the key to finish. The `ice-gate` replay stops at the door. Use `--route petey --frames 5890` to see the whole castle or `--route petey-run --frames 120259` to replay the first 28 clears.

Press Enter after the castle to reach [World 6-1](renderer/course/README.md#world-6-1-cliff-ledges), or start with `--play --course 6-1`. Press Up to climb from a hanging ledge and Down to lower yourself. Use `--route cliff --frames 2302` for this level or `--route cliff-run --frames 122545` for the first 29 clears. Use `--route cliff-hang` for the third Star Coin or `--route mini-cliff` for the hidden pipe room.

[World 6-2](renderer/course/README.md#world-6-2-tides-and-pipe-launchers) follows the cliff. Start with `--play --course 6-2` or press Enter after the 6-1 time bonus. Swim through the flooded passages and press Down on the second launcher to cross the high wall. For the cloud room, press Down on the first vertical launcher instead. Ride the moving lift, jump into the winged blocks and take the pipe back to the water. Use `--play --route tide-clouds` to replay that detour, `--route tide --frames 4641` for this course or `--route tide-run --frames 127212` for the first 30 clears.

The [first World 6 Tower](renderer/course/README.md#world-6-first-tower) is slot `6-9`. Press Enter after 6-2 or use `--play --course 6-9`. Climb between the moving spikes, press Up at the doors and defeat Bowser Jr. on a tilting platform. Replay this tower with `--route tower6 --frames 4097` or the first 31 clears with `--route tower6-run --frames 131747`.

In [World 6-3](renderer/course/README.md#world-6-3-rolling-logs), take the pipes under the walls and keep moving across the logs before they roll you into the poison. Start with `--play --course 6-3`. The `forest` replay collects the second Star Coin. The `forest-run` replay carries Super Mario from the tower to the flag for the 32nd clear.

[World 6-4](renderer/course/README.md#world-6-4-firebars) adds rotating firebars, a red switch and a climb across narrow ledges. Press Enter after 6-3 or start at `--play --course 6-4`. The `firebars` replay takes the upper pipe to the third Star Coin. The `firebars-run` replay continues from 6-3 in Super form and takes the lower route to the flag.

[World 6-6](renderer/course/README.md#world-6-6-spin-platforms-and-pipe-cannons) follows 6-5. Start with `--play --course 6-6` to climb past Chain Chomps, turn brick walls into coins and launch from pipe cannons. The `spin-cliffs` replay collects all three Star Coins. The linked route `spin-cliffs-run` reaches the same flag from World 1-1 in 161,715 ticks.

[World 6 Castle](renderer/course/README.md#world-6-castle-monty-tank) follows 6-6. Start with `--play --course 6-11` to cross the lava, climb the shaft and fight Monty Tank. The `tank-castle` replay collects the second Star Coin and the key. The linked replay reaches the same ending from World 1-1 in 167,330 ticks.

The [second World 8 tower](renderer/course/README.md#world-8-second-tower) leads to the final castle. Play with `--play --course 8-10` or watch `--play --route snake` collect all three Star Coins and defeat the masked boss. The `snake-run` replay starts in World 1-1 and clears 48 courses in 216,865 ticks with 49 Star Coins.

The [World 8 final castle](renderer/course/README.md#world-8-final-bridge-and-rescue) now has a playable route through the boss fight and rescue. Start at `--play --course 8-12` or watch `--play --route rescue` collect all three Star Coins and hit the bridge switch. The `rescue-run` replay connects World 1-1 to this ending in 227,692 ticks with 52 Star Coins. Boss behavior and cutscene timing still need comparison against the DS. Credits and postgame play remain outside this route.

For [World 8-2](renderer/course/README.md#world-8-2-cistern), use `--play --course 8-2` to swim through the caves, trigger timed water switches and cross the floating barrels. The `cistern-run` replay reaches the flag from World 1-1 in 174,804 ticks with 31 Star Coins. It takes the normal exit without collecting the Star Coins in 8-2. Use `--route mini-cistern` to visit all eight views or `--route cistern-stars` to collect all three Star Coins.

[World 8-1](renderer/course/README.md#world-8-1-graveyard) has two verified routes. The linked route collects the second and third Star Coins there. Use `graveyard-stars` to visit the upper room and collect all three, or `graveyard-stars-run` to finish the first 38 courses with 32 Star Coins.

The [second World 6 Tower and 6-5](renderer/course/README.md#world-6-second-tower-and-6-5) are clears 34 and 35. Start at `--play --course 6-10` to climb the tower and fight Bowser Jr. above the lava. In `--play --course 6-5`, a whirlpool leads to a hidden underwater room. The `whirlpool` replay collects all three Star Coins.

Play the [World 5 Tower](renderer/course/README.md#world-5-tower) with `--play --course 5-9` or press Enter after clearing 5-2. Ride the lift and jump across the rolling iron balls. After beating Bowser Jr., press Enter to continue to [5-3](renderer/course/README.md#world-5-3-ice-hills). Use `--route glide-run --frames 100560` to replay through the 5-3 flag. Use `--route mini-glide` for the pipe maze under the ice.

Play [World 5-1](renderer/course/README.md#world-5-1-snow) with `--play --course 5-1` or press Enter after the World 3 Castle clear. Use `--route snow --frames 2073` to replay the snowfields or `--route snow-run --frames 88509` for the linked route through 5-1.

Play [World 3 Castle](renderer/course/README.md#world-3-castle-cheepskipper) from the normal Ghost House exit or start with `--play --course 3-9`. To replay the full castle through key pickup and the time bonus, use `--route skipper --frames 5389`. The linked replay uses `--route skipper-run --frames 86436` and starts at World 1-1.

To play the [World 3 Ghost House](renderer/course/README.md#world-3-ghost-house), start with `--play --course 3-7` or continue from the World 3-3 flag. The `parlor` replay climbs the timed staircase, slides down the far side and jumps the pit. Boos approach when you turn away. In the first side room, the left block launches a Super Mushroom and the right block releases another Boo. The replay takes the mushroom and returns to the hall.

In the second side room, hold Jump as you land on a pumpkin to reach the [first Star Coin](renderer/course/README.md#pumpkin-rebounds). The `pumpkin` replay crosses the room in both directions, breaks two pumpkins and brings the Star Coin back into the hall.

The [`gallery` replay](renderer/course/README.md#second-star-coin) continues from the fourth door. Jump from a single brick onto the moving lift, ride up to the timed staircase and double back left for the second Star Coin. The replay stops on the upper landing.

The [`stairwell` replay](renderer/course/README.md#timed-door) continues to the hidden switch. Press it to reveal two timed doors. Hold Up as you run into either doorway. The upper door leads to the stairwell in area 2. The [normal exit](renderer/course/README.md#ghost-house-exits) replay (`haunt`) raises the last staircase and jumps to the top of the flagpole for a 1-Up. The secret exit replay (`shortcut`) takes the lower door straight to the red flagpole. Both collect two of the three Star Coins.

To play World 3-3, use `--play --course 3-3`. Press Down on the green pipe and tap Jump to swim. Dive left under the wall for the first Star Coin, then swim up past the checkpoint. Drop back down to the blue switch to stop the currents. Swim through the lower passage and hold Up under the exit pipe. The `lagoon` replay shows the route to the flag. Use `lagoon-run` to start in World 1-1.

To play the tower, use `--play --course 3-8`. Launch from the middle pipe, hold Up to grip a net and press Run to flip the panel. The `doorway` and `loft` replays stop after the first and second doors. Run `tower3` to see all three doors and the stomp and ground pound that finish the fight. The [`tower3-stars` replay](renderer/course/README.md#all-three-star-coins-in-world-3-tower) takes the right door and climbs the timed red platforms for the third Star Coin.

[World 3-2](renderer/course/README.md#world-3-2-rocking-mushrooms) now includes the pulley crossings, both traveling mushrooms and the flying Koopas before the goal. Use `treetops` for the checkpoint, `skyway` for the normal exit, `skyway-stars` for the bonus pipe and all three Star Coins, or [`skyway-secret`](renderer/course/README.md#world-3-2-secret-exit) for the ceiling pipe and red flag that open World 3-B.

In [World 3-1](renderer/course/README.md#world-3-1-beach-and-underwater-opening), the player dives through the beach pipe, swims past two schools of Cheep Cheeps, crosses the checkpoint and navigates seven pipe currents. The `coast` route collects four coins and takes the overhead pipe back to dry land. The `coast-stars` replay visits the underwater bonus room and uses a reserve Mushroom to reach the third Star Coin. Cheep Chomp pursues the swimmer and can swallow the player. Separate tests cover two captures and an ordinary fish collision through the underwater checkpoint retry.

Native tests now step all **268 views in 176 areas**. The last two are the [World 4 Ghost House side room](renderer/course/README.md#world-4-ghost-house) and the [final castle staircase](renderer/course/README.md#world-8-final-bridge-and-rescue). A view counts after one gameplay update. This includes direct starts and targeted tests. The [Ghost House switch replay](renderer/course/README.md#lower-door-round-trip) also tests the hanging blocks, a Super Star pickup and the return through the door. Tests have carried 186 of 240 distinct Star Coins to a clear. Of 80 courses with Star Coins, 55 have a verified three-coin clear, including [World 3-B](renderer/course/README.md#world-3-b-pipe-maze) and [World 7-2](renderer/course/README.md#world-7-2-steerable-lift). Worlds 1 and 8 have one for every coin-bearing course, including [World 8’s first tower](renderer/course/README.md#world-8-first-tower). Enemy behavior, menu and map flow, sound, DS save compatibility and the second display still need work. The [DS matching report](#progress) measures the reconstruction of the original program.

### Required ROM

Use your own legally obtained, uncompressed USA Nintendo DS cartridge dump. The repository includes no ROM or extracted game assets. Both Linux players accept a local path. Only the matching DS build needs the [specific extraction layout](extract/README.md).

| Release | Game code | Expected SHA-1 for the standalone port and matching build |
| --- | --- | --- |
| USA | `A2DE` | `a22713711b5cd58dfbafc9688dadea66c59888ce` |

## Build the native Linux port

Use a C++20 compiler, CMake 3.20+, Ninja, Python 3.9+, SDL2, OpenSSL development headers and a [Vulkan 1.1 driver](renderer/README.md#build-and-check). On Debian or Ubuntu, install the build dependencies and clone the project.

```sh
sudo apt install build-essential git cmake ninja-build python3 libsdl2-dev libssl-dev libvulkan-dev glslang-tools
git clone https://github.com/Parm-1/nsmbds-remaster.git
cd nsmbds-remaster
```

Run the remaining commands from the repository root. Leave `G3_NATIVE` off (the default) for a build that can move between CPUs of the same architecture.

```sh
cmake -S renderer -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DG3_COURSE=ON
cmake --build build/linux --parallel 2
ctest --test-dir build/linux --output-on-failure
```

Set `rom` to the path of your cartridge dump in the current shell. Check its digest against the table above, then start World 1-1.

```sh
rom="/path/to/your-game.nds"
sha1sum "$rom"
build/linux/course/g3_course --rom "$rom" --play --course 1-1
```

Use the **arrow keys** to move, **Z** or **Space** to jump and **X** or **Left Shift** to run. Hold Run when touching a resting shell to pick it up, then release to throw. An extra Super Mushroom or Fire Flower appears between the counters. Press **R** to [release the reserve item](renderer/course/README.md#reserve-items). **Enter** follows the [normal or secret exit](renderer/course/README.md#interactive-course-progression) after a clear, **Home** restarts the course and **F11** toggles full-screen. See the [controls and build guide](renderer/course/README.md#build-and-run) for pipes, doors, ground pounds and [Linux ARM64](renderer/course/README.md#linux-arm64).

Interactive play loads one course and its connected rooms at a time. Try `--play --course 2-7` for World 2-A. The normal flag leads through a map pipe to World 2 Castle. The secret flag opens the cannon course. Launch and press Enter after the fade to continue into World 5-1. Press **M** for the [course selector](renderer/course/README.md#course-selector). Use Left and Right for courses, Up and Down for worlds and Enter to play. The selector shows earned Star Coins, cleared exits and destinations opened by those exits. Gold coin tiles mark [paid paths](renderer/course/README.md#star-coin-gates). Spend five Star Coins to open a course. Press **Tab** in the selector to see the [world route map](renderer/course/README.md#world-route-map). Follow the arrows to move between courses and press Enter at a pipe to travel through it. All eight worlds have static maps. The [Mini Mario castle exits](renderer/course/README.md#mini-mario-castle-exits) in Worlds 2 and 5 open Worlds 4 and 7. Try `--play --route mini-castle` to watch the full World 2 Castle route. Mini Mario can [run and jump on water](renderer/course/README.md#running-on-water-as-mini-mario) in courses with a water level, including the moving tide in 6-2. Map animation and Toad House activities are still pending.

For the [World 8-4 Mini Mario maze](renderer/course/README.md#world-8-4-scuttlebugs), use `--play --course 8-4 --mini-reserve`. Press **R** on the long moving stone after the second Star Coin to release the Mini Mushroom. Use `--play --route mini-scuttle` to watch a three-coin clear.

Try `--play --route mini-pipe` to see [Mini Mario in World 1-4](renderer/course/README.md#mini-mario-pipes). The replay picks up a Mini Mushroom, enters the narrow pipe, wall jumps to the first Star Coin and finishes the course with two Star Coins. For [all three Star Coins](renderer/course/README.md#all-three-star-coins-in-world-1-4), use `--play --route ridge-stars`. This longer route also opens the second bonus room and crouches through the tunnel in Super form.

[World 1’s bonus rooms](renderer/course/README.md#world-1-bonus-rooms) are reachable from the regular entrances. Try `--play --route opening-vine` for the hidden vine, red ring and underground pipe in 1-1. Use `--play --route relay-bonus` for the pipe after the 1-2 checkpoint and the red flag.

Each of the eight World 1 courses with Star Coins now has a tested three-coin clear. These are separate replays. World 1-A earns a Blue Shell from the roulette block. Use `--play --route castle-stars-clear` to watch the castle bonus room and boss fight in one run.

Watch [World 1-5’s bonus room](renderer/course/README.md#world-1-5-spring-bonus) with `--play --route sky-stars`. The replay uses the pulley lifts to reach the ceiling pipe and returns to the main course with all three Star Coins.

Use `--play --route oasis-stars` to watch a [three-Star-Coin clear of World 2-4](renderer/course/README.md#world-2-4-underwater-room). Small Mario swims through the underwater room, returns for the second Star Coin and takes the normal flag to the World 2 Tower.

Use `--play --route mini-oasis` to watch the [World 2-4 secret exit](renderer/course/README.md#world-2-4-secret-exit). This practice replay starts in Mini form, runs left across the water and takes the short pipe to the red flag. That exit leads to World 2-6.

[Revisiting a course](renderer/course/README.md#revisiting-a-course) shows a different model for Star Coins you already earned. They count once, even if you follow the World 7 loop or press Home after a clear.

For [native course saves](renderer/course/README.md#native-course-saves), run the following command each time you play. After a clear, wait for **Saved** in the window title. The next launch starts at the destination course with your inventory and earned Star Coins.

```sh
build/linux/course/g3_course --rom "$rom" --play --progress player1.g3progress
```

Without `--progress`, closing the native player resets progress. The native file and the DS player's `.g3.sav` use separate formats.

On Linux with GCC 11 or newer, the optional [profile-guided build](renderer/course/README.md#profile-guided-linux-build) uses the course replays to optimize CPU work during gameplay. The guide includes a paired comparison against the standard Release build.

To play World 3-2 in a 1080p window, run

```sh
build/linux/course/g3_course --rom "$rom" --play --course 3-2 --window-height 1080 --scale 4
```

The window fits the entire 4:3 image at 720p, 1080p, 1440p or 2160p (4K). Black bars preserve the aspect ratio. The `--scale` option controls internal character resolution independently of the window size. The terrain retains its original 256 × 192 pixel grid.

## Play the original Nintendo DS game

Use [the Linux ROM player](renderer/play/README.md) for the original title screen, menus, world map, sound and saves. It builds separately with a clean checkout of [melonDS 1.1](https://github.com/melonDS-emu/melonDS/tree/1.1). Compatibility across the whole campaign remains unverified.

```sh
git clone --depth 1 --branch 1.1 https://github.com/melonDS-emu/melonDS.git build/melon-core
cmake -S renderer/play -B build/play -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DMELONDS_SOURCE="$PWD/build/melon-core"
cmake --build build/play --parallel 2
ctest --test-dir build/play --output-on-failure
build/play/g3_play --rom "$rom" --mode native
```

In `g3_play`, **native** names the stacked dual-screen layout. The melonDS core runs the game in every [display mode](renderer/play/README.md#play). To follow the 3D scene across screen changes or preview the remaster layout, choose one of these commands.

```sh
build/play/g3_play --rom "$rom" --mode main
build/play/g3_play --rom "$rom" --mode remaster
```

Both single-screen modes keep the full 4:3 image. The remaster layout shows the physical top screen. Hold **Tab** to see the other screen.

Normal play stores a `.g3.sav` file beside the ROM. Use `--fresh-save` for a temporary save. Input recordings can contain save data, so keep them private.

## Benchmark the port against melonDS

The [paired benchmark](renderer/play/README.md#benchmark-on-a-linux-gpu) feeds the same gameplay inputs to both players. After building both players, run the Ghost House benchmark from the repository root. Use `shortcut` for the secret exit or add `-run` to either route to include the preceding 19 clears.

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route haunt --runs 2
```

| Route | Measured gameplay | Updates |
| --- | --- | ---: |
| [`fire`](renderer/course/README.md#fire-flower-and-fireballs) | World 1-1 with the Fire Flower, two fireballs, underground passage and 1-Up flag | 3,040 |
| [`drain-secret`](renderer/play/README.md#world-2-3-secret-exit) | World 2-3 through the upper passage to the red flag | 4,335 |
| [`mummy`](renderer/play/README.md#world-2-castle-boss-and-key) | World 2 castle entrance through the boss fight and exit | 5,268 |
| [`mummy-run`](renderer/course/README.md#world-2-castle-boss-and-key) | World 1-1 through 15 consecutive clears | 57,170 |
| [`shore`](renderer/play/README.md#world-3-1-beach-and-underwater-opening) | Beach entrance through the first swim | 600 |
| [`shore-run`](renderer/course/README.md#world-3-1-beach-and-underwater-opening) | World 1-1 through the opening of World 3-1 | 57,770 |
| [`shoal`](renderer/play/README.md#world-3-1-beach-and-underwater-opening) | Beach entrance through the underwater checkpoint | 1,800 |
| [`shoal-run`](renderer/course/README.md#world-3-1-beach-and-underwater-opening) | World 1-1 through the World 3-1 checkpoint | 58,970 |
| [`jets`](renderer/play/README.md#world-3-1-beach-and-underwater-opening) | World 3-1 beach through the pipe currents | 3,000 |
| [`jets-run`](renderer/course/README.md#world-3-1-beach-and-underwater-opening) | World 1-1 through the World 3-1 pipe currents | 60,170 |
| [`coast`](renderer/play/README.md#world-3-1-beach-and-underwater-opening) | World 3-1 from the beach to the flagpole | 4,828 |
| [`coast-stars`](renderer/course/README.md#world-3-1-beach-and-underwater-opening) | World 3-1 · Underwater detour and three Star Coins with a reserve Mushroom | 6,558 |
| [`coast-run`](renderer/course/README.md#world-3-1-beach-and-underwater-opening) | World 1-1 through the World 3-1 flagpole | 61,998 |
| [`treetops`](renderer/play/README.md#world-3-2-rocking-mushrooms) | World 3-2 entrance to checkpoint | 740 |
| [`treetops-run`](renderer/course/README.md#world-3-2-rocking-mushrooms) | World 1-1 through the World 3-2 checkpoint | 62,738 |
| [`skyway`](renderer/play/README.md#world-3-2-rocking-mushrooms) | World 3-2 entrance through the flagpole | 2,899 |
| [`skyway-stars`](renderer/course/README.md#world-3-2-rocking-mushrooms) | World 3-2 · Pipe detour and three Star Coins as Small Mario | 3,440 |
| [`skyway-run`](renderer/course/README.md#world-3-2-rocking-mushrooms) | World 1-1 through the World 3-2 clear | 64,897 |
| [`fence`](renderer/play/README.md#world-3-tower-climbing-nets) | World 3 Tower through the first panel turn | 600 |
| [`fence-run`](renderer/course/README.md#world-3-tower-climbing-nets) | World 1-1 through the first panel turn | 65,497 |
| [`dodge`](renderer/play/README.md#world-3-tower-climbing-nets) | World 3 Tower past the red climbing Koopa | 700 |
| [`dodge-run`](renderer/course/README.md#world-3-tower-climbing-nets) | World 1-1 past the red climbing Koopa | 65,597 |
| [`doorway`](renderer/play/README.md#world-3-tower-climbing-nets) | World 3 Tower through the left door to the next net | 1,600 |
| [`doorway-run`](renderer/course/README.md#world-3-tower-climbing-nets) | World 1-1 to the second room of World 3 Tower | 66,497 |
| [`loft`](renderer/play/README.md#world-3-tower-climbing-nets) | World 3 Tower past the vertical climbers and through a second door | 2,240 |
| [`loft-run`](renderer/course/README.md#world-3-tower-climbing-nets) | World 1-1 to the third room of World 3 Tower | 67,137 |
| [`tower3`](renderer/play/README.md#world-3-tower-climbing-nets) | World 3 Tower from entrance through the boss fight | 3,957 |
| [`tower3-stars`](renderer/course/README.md#all-three-star-coins-in-world-3-tower) | World 3 Tower through the red switch room to the boss with all three Star Coins | 5,812 |
| [`tower3-run`](renderer/course/README.md#world-3-tower-climbing-nets) | World 1-1 through the World 3 Tower clear | 68,854 |
| [`reef`](renderer/play/README.md#world-3-3-underwater-entrance) | World 3-3 through the first underwater sign | 600 |
| [`reef-run`](renderer/course/README.md#world-3-3-underwater-entrance) | World 1-1 through the first swim in World 3-3 | 69,454 |
| [`coral`](renderer/course/README.md#world-3-3-underwater-entrance) | World 3-3 through the first Star Coin | 1,760 |
| [`coral-run`](renderer/play/README.md#world-3-3-underwater-entrance) | World 1-1 through the first Star Coin in World 3-3 | 70,614 |
| [`surge`](renderer/course/README.md#world-3-3-underwater-entrance) | World 3-3 through the checkpoint and into the upper currents | 2,304 |
| [`surge-run`](renderer/play/README.md#world-3-3-underwater-entrance) | World 1-1 through the upper currents in World 3-3 | 71,158 |
| [`lagoon`](renderer/course/README.md#world-3-3-underwater-entrance) | World 3-3 through the timed switch, return pipe and course clear | 4,767 |
| [`lagoon-stars`](renderer/course/README.md#world-3-3-underwater-entrance) | World 3-3 Blooper room, return through the jets and all three Star Coins | 6,875 |
| [`lagoon-run`](renderer/play/README.md#world-3-3-underwater-entrance) | World 1-1 through 19 consecutive clears | 73,621 |
| [`foyer`](renderer/course/README.md#world-3-ghost-house) | World 3 Ghost House entrance, switch and return jump | 408 |
| [`foyer-run`](renderer/play/README.md#world-3-ghost-house) | World 1-1 through 19 clears and the first Ghost House switch | 74,029 |
| [`stairs`](renderer/course/README.md#world-3-ghost-house) | World 3 Ghost House staircase, slide and first interior door | 1,047 |
| [`stairs-run`](renderer/play/README.md#world-3-ghost-house) | World 1-1 through 19 clears to the first Ghost House door | 74,668 |
| [`parlor`](renderer/course/README.md#world-3-ghost-house) | Ghost House side room, Super Mushroom and return to the hall | 2,080 |
| [`parlor-run`](renderer/play/README.md#world-3-ghost-house) | World 1-1 through 19 clears and the Ghost House round trip | 75,701 |
| [`pumpkin`](renderer/course/README.md#pumpkin-rebounds) | Both side rooms, four stomps and the first Ghost House Star Coin | 3,300 |
| [`pumpkin-run`](renderer/play/README.md#world-3-ghost-house) | World 1-1 through 19 clears and the first Ghost House Star Coin | 76,921 |
| [`gallery`](renderer/course/README.md#second-star-coin) | Both Ghost House Star Coins via the moving lift | 4,300 |
| [`gallery-run`](renderer/play/README.md#world-3-ghost-house) | World 1-1 through 19 clears and the second Ghost House Star Coin | 77,921 |
| [`stairwell`](renderer/course/README.md#timed-door) | Reveal the timed doors and enter the stairwell | 5,900 |
| [`stairwell-run`](renderer/play/README.md#world-3-ghost-house) | World 1-1 through 19 clears and the fifth Ghost House door | 79,521 |
| [`haunt`](renderer/course/README.md#ghost-house-exits) | Ghost House entrance to the normal flagpole and 1-Up | 7,426 |
| [`haunt-run`](renderer/play/README.md#world-3-ghost-house) | World 1-1 through 20 clears with the normal exit | 81,047 |
| [`shortcut`](renderer/course/README.md#ghost-house-exits) | Ghost House entrance to the red flagpole | 6,512 |
| [`shortcut-run`](renderer/play/README.md#world-3-ghost-house) | World 1-1 through 20 clears with the secret exit | 80,133 |
| [`skipper`](renderer/course/README.md#world-3-castle-cheepskipper) | World 3 Castle entrance through Cheepskipper and the key | 5,389 |
| [`skipper-run`](renderer/course/README.md#world-3-castle-cheepskipper) | World 1-1 through 21 native clears | 86,436 |
| [`swamp-ride`](renderer/course/README.md#world-4-1-dorrie) | World 4-1 with the Dorrie speed boost and all three Star Coins | 3,794 |
| [`swamp-secret`](renderer/course/README.md#world-4-1-secret-exit) | World 4-1 through the hidden vine to the red flag and World 4 Tower | 3,193 |
| [`cloud-climb`](renderer/course/README.md#world-4-2-seesaw-mushrooms) | World 4-2 with seesaw mushrooms, two vines and all three Star Coins | 3,450 |
| [`eel-crossing`](renderer/course/README.md#world-4-3-morays) | World 4-3 with giant morays, a timed current switch and all three Star Coins | 9,034 |
| [`wiggler-trail`](renderer/course/README.md#world-4-4-wigglers) | World 4-4 with Wigglers, a hidden vine and all three Star Coins | 2,944 |
| [`bomb-stars`](renderer/course/README.md#world-4-5-bob-ombs-and-drawbridges) | World 4-5 with all three Star Coins | 6,128 |
| [`bomb-passage`](renderer/course/README.md#world-4-5-bob-ombs-and-drawbridges) | World 4-5 drawbridge pipe and third Star Coin | 5,071 |
| [`bomb-bridges`](renderer/course/README.md#world-4-5-bob-ombs-and-drawbridges) | World 4-5 through the cave to the flag | 3,095 |
| [`deep-swamp`](renderer/course/README.md#world-4-6-deep-swamp) | World 4-6 through the bonus pipe with all three Star Coins | 7,014 |
| [`turntable-house`](renderer/course/README.md#world-4-ghost-house) | World 4 Ghost House, normal exit and second Star Coin | 5,488 |
| [`ghost-return`](renderer/course/README.md#world-4-ghost-house) | World 4 Ghost House, lower door round trip and normal exit | 6,244 |
| [`ghost-switch`](renderer/course/README.md#lower-door-round-trip) | World 4 Ghost House, hanging blocks, Super Star and normal exit | 6,992 |
| [`mini-haunt`](renderer/course/README.md#world-4-ghost-house-secret-exit) | World 4 Ghost House in Mini form, Star Coins 2 and 3 and the red flag to the cannon | 5,475 |
| [`ghost-stars`](renderer/course/README.md#world-4-ghost-house-three-star-coins) | World 4 Ghost House, Super Mushroom from the lower room, Mini Mushroom from reserve and all three Star Coins at the red flag | 7,560 |
| [`frame-tower`](renderer/course/README.md#world-4-tower) | World 4 Tower, first Star Coin and boss clear | 3,867 |
| [`swing-castle`](renderer/course/README.md#world-4-castle) | World 4 Castle, switch, boss and key | 5,189 |
| [`vine-wheels`](renderer/course/README.md#world-4-a-vines-and-wheels) | World 4-A swinging vines, rolling wheels and all three Star Coins | 4,159 |
| [`snow`](renderer/course/README.md#world-5-1-snow) | World 5-1 through the checkpoint and flag | 2,073 |
| [`snow-run`](renderer/course/README.md#world-5-1-snow) | World 1-1 through 22 native clears | 88,509 |
| [`tower5`](renderer/course/README.md#world-5-tower) | World 5 Tower through Bowser Jr. | 6,627 |
| [`tower5-run`](renderer/course/README.md#world-5-tower) | World 1-1 through 24 native clears | 98,231 |
| [`manor`](renderer/course/README.md#world-5-ghost-house) | World 5 Ghost House entrance to the normal flag | 4,945 |
| [`manor-secret`](renderer/course/README.md#world-5-ghost-house) | World 5 Ghost House entrance to the secret flag with Star Coin 3 | 5,727 |
| [`manor-stars`](renderer/course/README.md#world-5-ghost-house) | World 5 Ghost House with all three Star Coins and the secret flag | 7,801 |
| [`manor-run`](renderer/course/README.md#world-5-ghost-house) | World 1-1 through 26 native clears | 105,504 |
| [`caps`](renderer/course/README.md#world-5-4-moving-mushrooms) | World 5-4 entrance to flag | 8,848 |
| [`caps-run`](renderer/course/README.md#world-5-4-moving-mushrooms) | World 1-1 through 27 native clears | 114,351 |
| [`petey`](renderer/course/README.md#world-5-castle-petey-piranha) | World 5 Castle entrance through Petey Piranha and the key | 5,890 |
| [`petey-run`](renderer/course/README.md#world-5-castle-petey-piranha) | World 1-1 through 28 native clears | 120,259 |
| [`sand-stars`](renderer/course/README.md#world-6-a-sand-tornadoes) | World 6-A with both bonus rooms and all three Star Coins | 5,313 |
| [`sand-spin`](renderer/course/README.md#world-6-a-sand-tornadoes) | World 6-A with both tornado launches and the first Star Coin | 2,971 |
| [`swing-path`](renderer/course/README.md#world-6-b-swinging-rods) | World 6-B through the checkpoint and across the moving rods to the flag | 3,771 |
| [`swing-stars`](renderer/course/README.md#world-6-b-swinging-rods) | World 6-B with all three Star Coins and a second ride up the launch pipe | 4,631 |
| [`ice-shell`](renderer/course/README.md#world-5-b-ice-fields) | World 5-B rooftop route with a Blue Shell in reserve, all three Star Coins and the shortcut to World 5 Castle | 4,661 |
| [`shell-passage`](renderer/course/README.md#world-1-tower-hidden-passage) | World 1 Tower secret exit with a Blue Shell in reserve, two Star Coins and the route to the cannon | 4,754 |
| [`mini-sky`](renderer/course/README.md#world-7-4-spinning-platforms) | World 7-4 as Mini Mario, all three Star Coins and the secret exit to World 7 Castle | 4,188 |
| [`sky-spin`](renderer/course/README.md#world-7-4-spinning-platforms) | World 7-4 vertical climb with all three Star Coins and the normal flag | 4,595 |
| [`sky-bonus`](renderer/course/README.md#world-7-4-bonus-shaft) | World 7-4 as Super Mario, all three Star Coins, 207 hidden coins and two extra lives | 7,967 |
| [`bomb-battery`](renderer/course/README.md#world-7-5-bob-ombs-and-cannons) | World 7-5 cannon run and normal flag | 2,511 |
| [`mini-battery`](renderer/course/README.md#world-7-5-bob-ombs-and-cannons) | World 7-5 with a Mini Mushroom in reserve, the covered pipe and the normal flag | 3,688 |
| [`mega-battery`](renderer/course/README.md#world-7-5-bob-ombs-and-cannons) | World 7-5 with a Mini Mushroom in reserve, Mega Mario in the bonus room and all three Star Coins | 4,930 |
| [`bomb-battery-secret`](renderer/course/README.md#world-7-5-bob-ombs-and-cannons) | World 7-5 hidden pipe, coin room and secret flag | 4,145 |
| [`sky-vine`](renderer/course/README.md#world-7-6-vine-and-clouds) | World 7-6 cloud ride, pipe room and normal flag with all three Star Coins | 4,683 |
| [`sky-vine-secret`](renderer/course/README.md#world-7-6-vine-and-clouds) | World 7-6 ceiling pipe and secret flag | 3,358 |
| [`finger-house`](renderer/course/README.md#world-7-ghost-house) | World 7 Ghost House, normal exit and third Star Coin | 3,339 |
| [`finger-dip`](renderer/course/README.md#upper-door-and-dipping-floor) | World 7 Ghost House, upper door and second and third Star Coins | 4,931 |
| [`finger-stars`](renderer/course/README.md#all-five-doors-and-the-wave-floor) | World 7 Ghost House, all five hall doors and all three Star Coins | 7,333 |
| [`finger-house-secret`](renderer/course/README.md#world-7-ghost-house) | World 7 Ghost House, vine and secret exit | 2,896 |
| [`sky-pipes`](renderer/course/README.md#world-7-a-pipe-maze) | World 7-A pipe paths, vertical cannon and growing block | 4,985 |
| [`wave-ride`](renderer/course/README.md#world-7-3-giant-wiggler) | World 7-3 giant Wiggler, ceiling pipes and first two Star Coins | 6,614 |
| [`steer`](renderer/course/README.md#world-7-2-steerable-lift) | World 7-2 rising lift, checkpoint and third Star Coin | 10,170 |
| [`steer-stars`](renderer/course/README.md#world-7-2-steerable-lift) | World 7-2, Blue Shell across the screen edge and all three Star Coins | 10,361 |
| [`cloud-rails`](renderer/course/README.md#world-7-1-cloud-rails) | World 7-1 upper pipe, checkpoint and Star Coins one and three | 6,037 |
| [`cloud-rails-bonus`](renderer/course/README.md#world-7-1-cloud-rails) | World 7-1 lower pipe, swinging rods and Star Coins one and two | 5,676 |
| [`sky-rails`](renderer/course/README.md#world-7-7-rail-climb) | World 7-7 rail climb, all three Star Coins and the normal flag | 8,499 |
| [`thunder-castle`](renderer/course/README.md#world-7-castle) | World 7 Castle, all three Star Coins, boss and key | 9,514 |
| [`stone-tower`](renderer/course/README.md#world-7-tower) | World 7 tower, both climbs, all three Star Coins and the boss | 6,410 |
| [`cliff`](renderer/course/README.md#world-6-1-cliff-ledges) | World 6-1 through the rotating cannons to the flag | 2,302 |
| [`cliff-hang`](renderer/course/README.md#world-6-1-cliff-ledges) | World 6-1 with the third Star Coin below the final ledge | 2,382 |
| [`mini-cliff`](renderer/course/README.md#world-6-1-cliff-ledges) | World 6-1 through the Mini pipe room and back to the flag | 3,224 |
| [`cliff-run`](renderer/course/README.md#world-6-1-cliff-ledges) | World 1-1 through 29 native clears | 122,545 |
| [`tide`](renderer/course/README.md#world-6-2-tides-and-pipe-launchers) | World 6-2 through the flooded passages and angled launcher | 4,641 |
| [`tide-clouds`](renderer/course/README.md#world-6-2-tides-and-pipe-launchers) | World 6-2 through the cloud room with a coin and a 1-Up from flying blocks | 8,112 |
| [`tide-run`](renderer/course/README.md#world-6-2-tides-and-pipe-launchers) | World 1-1 through 30 native clears | 127,212 |
| [`tower6`](renderer/course/README.md#world-6-first-tower) | First World 6 Tower through Bowser Jr. | 4,097 |
| [`tower6-run`](renderer/course/README.md#world-6-first-tower) | World 1-1 through 31 native clears | 131,747 |
| [`forest`](renderer/course/README.md#world-6-3-rolling-logs) | World 6-3 with the second Star Coin | 4,141 |
| [`forest-run`](renderer/course/README.md#world-6-3-rolling-logs) | World 1-1 through 32 native clears | 135,394 |
| [`firebars`](renderer/course/README.md#world-6-4-firebars) | World 6-4 with the third Star Coin | 5,572 |
| [`firebars-run`](renderer/course/README.md#world-6-4-firebars) | World 1-1 through 33 native clears | 140,100 |
| [`lava-tower`](renderer/course/README.md#world-6-second-tower-and-6-5) | World 6 second tower and lava arena | 6,744 |
| [`lava-tower-run`](renderer/course/README.md#world-6-second-tower-and-6-5) | World 1-1 through 34 native clears | 147,201 |
| [`whirlpool`](renderer/course/README.md#world-6-second-tower-and-6-5) | World 6-5 with all three Star Coins | 8,357 |
| [`whirlpool-run`](renderer/course/README.md#world-6-second-tower-and-6-5) | World 1-1 through 35 native clears | 155,558 |
| [`spin-cliffs`](renderer/course/README.md#world-6-6-spin-platforms-and-pipe-cannons) | World 6-6 with all three Star Coins | 6,157 |
| [`spin-cliffs-run`](renderer/course/README.md#world-6-6-spin-platforms-and-pipe-cannons) | World 1-1 through 36 native clears | 161,715 |
| [`tank-castle`](renderer/course/README.md#world-6-castle-monty-tank) | World 6 Castle through Monty Tank and the key | 5,615 |
| [`tank-castle-run`](renderer/course/README.md#world-6-castle-monty-tank) | World 1-1 through 37 native clears | 167,330 |
| [`graveyard`](renderer/course/README.md#world-8-1-graveyard) | World 8-1 through the normal flag | 1,982 |
| [`graveyard-run`](renderer/course/README.md#world-8-1-graveyard) | World 1-1 through 38 native clears | 169,312 |
| [`graveyard-stars`](renderer/course/README.md#world-8-1-graveyard) | World 8-1 with all three Star Coins | 2,566 |
| [`graveyard-stars-run`](renderer/course/README.md#world-8-1-graveyard) | World 1-1 through 38 native clears with 32 Star Coins | 169,896 |
| [`cistern`](renderer/course/README.md#world-8-2-cistern) | World 8-2 through the normal flag | 5,492 |
| [`mini-cistern`](renderer/course/README.md#world-8-2-cistern) | World 8-2 through the Mini pipe and all eight views | 6,450 |
| [`cistern-stars`](renderer/course/README.md#world-8-2-cistern) | World 8-2 through the brick shaft with all three Star Coins | 6,747 |
| [`cistern-run`](renderer/course/README.md#world-8-2-cistern) | World 1-1 through 39 native clears | 174,804 |
| [`crusher-tower`](renderer/course/README.md#world-8-first-tower) | First World 8 Tower through the masked boss fight | 6,178 |
| [`crusher-stars`](renderer/course/README.md#world-8-first-tower) | World 8 first tower with all three Star Coins and the masked boss | 6,722 |
| [`crusher-tower-run`](renderer/course/README.md#world-8-first-tower) | World 1-1 through 40 native clears | 180,982 |
| [`moray`](renderer/course/README.md#world-8-3-moray) | World 8-3 underwater chase | 6,854 |
| [`moray-stars`](renderer/course/README.md#world-8-3-moray) | World 8-3 with a reserve Mushroom and all three Star Coins | 7,237 |
| [`moray-run`](renderer/course/README.md#world-8-3-moray) | World 1-1 through 41 native clears | 187,836 |
| [`scuttle`](renderer/course/README.md#world-8-4-scuttlebugs) | World 8-4 moving platforms and Scuttlebugs | 2,436 |
| [`mini-scuttle`](renderer/course/README.md#world-8-4-scuttlebugs) | World 8-4 with a Mini Mushroom in reserve, the pipe maze and all three Star Coins | 4,146 |
| [`scuttle-run`](renderer/course/README.md#world-8-4-scuttlebugs) | World 1-1 through 42 native clears | 190,272 |
| [`dry-castle`](renderer/course/README.md#world-8-first-castle) | World 8 first castle through the Dry Bowser bridge switch | 4,361 |
| [`dry-stars`](renderer/course/README.md#world-8-first-castle) | World 8 first castle with three Star Coins and the bridge switch | 5,468 |
| [`dry-castle-run`](renderer/course/README.md#world-8-first-castle) | World 1-1 through 43 native clears | 194,633 |
| [`balance`](renderer/course/README.md#world-8-5-balancing-platforms) | World 8-5 with all three Star Coins and the flag | 2,370 |
| [`balance-toss`](renderer/course/README.md#world-8-5-balancing-platforms) | World 8-5 with a shell throw for the second Star Coin | 2,370 |
| [`balance-run`](renderer/course/README.md#world-8-5-balancing-platforms) | World 1-1 through 44 native clears | 197,003 |
| [`volcano`](renderer/course/README.md#world-8-6-volcano) | World 8-6 with all three Star Coins and the flag | 3,798 |
| [`volcano-run`](renderer/course/README.md#world-8-6-volcano) | World 1-1 through 45 native clears | 200,801 |
| [`brigade`](renderer/course/README.md#world-8-7-brothers-and-lifts) | World 8-7 with all three Star Coins and eight red coins | 3,618 |
| [`brigade-run`](renderer/course/README.md#world-8-7-brothers-and-lifts) | World 1-1 through 46 native clears | 204,419 |
| [`eruption`](renderer/course/README.md#world-8-8-eruptions) | World 8-8 with two Star Coins | 3,360 |
| [`mini-eruption`](renderer/course/README.md#world-8-8-eruptions) | World 8-8 with a Mini Mushroom in reserve, the lower maze and all three Star Coins | 5,405 |
| [`eruption-run`](renderer/course/README.md#world-8-8-eruptions) | World 1-1 through 47 native clears | 207,779 |
| [`snake`](renderer/course/README.md#world-8-second-tower) | Second World 8 tower with all three Star Coins | 9,086 |
| [`snake-run`](renderer/course/README.md#world-8-second-tower) | World 1-1 through 48 native clears | 216,865 |
| [`maze`](renderer/course/README.md#world-8-final-castle-opening) | Final castle through the third Star Coin | 8,150 |
| [`pulse-caps-stars`](renderer/course/README.md#world-5-a-pulsing-mushrooms) | World 5-A vine bonus room and normal flag with all three Star Coins | 3,445 |
| [`pulse-caps`](renderer/course/README.md#world-5-a-pulsing-mushrooms) | World 5-A normal flag with Star Coins 1 and 3 | 1,901 |
| [`brick-run`](renderer/course/README.md#world-5-c-brick-bridge) | World 5-C cave bridge and normal flag | 5,120 |
| [`ice-fields`](renderer/course/README.md#world-5-b-ice-fields) | World 5-B normal flag with all three Star Coins | 3,678 |
| [`desert-stars`](renderer/course/README.md#world-2-1) | World 2-1 with all three Star Coins and the regular flag | 2,381 |
| [`cloud-stars`](renderer/course/README.md#world-2-2) | World 2-2 with Lakitu’s cloud, both cannons and all three Star Coins | 4,353 |
| [`spin-river`](renderer/course/README.md#world-2-a-spinning-pads) | World 2-A through the submerged passage | 2,877 |
| [`spin-river-secret`](renderer/course/README.md#world-2-a-spinning-pads) | World 2-A via the upper pipe with all three Star Coins | 2,943 |
| [`opening-vine`](renderer/course/README.md#world-1-bonus-rooms) | World 1-1 through the cloud room and underground pipe with all eight red coins and three Star Coins | 4,060 |
| [`relay-bonus`](renderer/course/README.md#world-1-bonus-rooms) | World 1-1 and the World 1-2 checkpoint pipe, ending at the red flag with six Star Coins | 7,674 |
| [`relay-stars`](renderer/course/README.md#world-1-star-coin-clears) | World 1-1 and the World 1-2 secret exit with all six Star Coins | 7,029 |
| [`castle-stars-clear`](renderer/course/README.md#world-1-star-coin-clears) | World 1 Castle through the bonus room and boss with all three Star Coins | 5,423 |
| [`sky-stars`](renderer/course/README.md#world-1-5-spring-bonus) | World 1-5 through the spring bonus room with all three Star Coins | 3,506 |
| [`shark-shell`](renderer/course/README.md#world-1-a-shark-passage) | World 1-A from Small to Blue Shell, all three Star Coins and no deaths | 6,443 |
| [`sharks`](renderer/course/README.md#world-1-a-shark-passage) | World 1-A through the island room with all three Star Coins | 5,518 |
| [`striders`](renderer/course/README.md#world-3-a-water-striders) | World 3-A through the upper pipe room to the flag | 3,656 |
| [`mini-striders`](renderer/course/README.md#world-3-a-mini-pipe) | World 3-A with a Mini Mushroom in reserve, both optional rooms and all three Star Coins | 5,504 |
| [`jumping-fish`](renderer/course/README.md#world-3-c-jumping-fish) | World 3-C through the overhead pipe with three Star Coins | 3,103 |
| [`pipe-maze`](renderer/course/README.md#world-3-b-pipe-maze) | World 3-B from the entrance to the normal flag | 1,871 |
| [`pipe-stars`](renderer/course/README.md#world-3-b-pipe-maze) | World 3-B, four pipe transfers and all three Star Coins as Small Mario | 3,475 |
| [`rescue`](renderer/course/README.md#world-8-final-bridge-and-rescue) | World 8 final castle through the bridge fight and rescue | 10,827 |
| [`castle-stairs`](renderer/course/README.md#world-8-final-bridge-and-rescue) | World 8 final castle via the right staircase, first and third Star Coins | 10,521 |
| [`rescue-run`](renderer/course/README.md#world-8-final-bridge-and-rescue) | World 1-1 through 49 native clears | 227,692 |
| [`shaft`](renderer/course/README.md#world-5-ghost-house-lifts) | World 5 Ghost House alternate lift to the secret flag | 2,786 |
| [`glide`](renderer/course/README.md#world-5-3-ice-hills) | World 5-3 through the normal flag | 2,312 |
| [`mini-glide`](renderer/course/README.md#world-5-3-ice-hills) | World 5-3 through the hidden pipe room with two Star Coins | 3,811 |
| [`glide-run`](renderer/course/README.md#world-5-3-ice-hills) | World 1-1 through 25 native clears | 100,560 |
| [`frost`](renderer/course/README.md#world-5-2-ice-cave) | World 5-2 through the normal flag | 3,095 |
| [`frost-secret`](renderer/course/README.md#world-5-2-secret-exit) | World 5-2 through the bonus room to the red flag and 5-3 | 3,926 |
| [`frost-run`](renderer/course/README.md#world-5-2-ice-cave) | World 1-1 through 23 native clears | 91,604 |

The [cannon replays](renderer/course/README.md#warp-cannons) use the native course benchmark. The five mapped rooms take 726 ticks each. The spare room takes 786.

The headless report divides the median melonDS time per gameplay tick by the native median. A value of 2× means twice the throughput for that replay. The range shows the smallest and largest ratios observed in paired runs. Negative process CPU changes mean the native player used less CPU time per tick, including software Vulkan workers. The paced window test reports actual tick rates and CPU time because the frame limiter caps throughput.

The headless reference player boots once per run. Its timer excludes startup, map travel and extra display frames at the castle drop, the beach pipes and the tower arena door. It uses melonDS software rendering for both LCDs. The port renders one Vulkan view. Record the CPU, GPU, driver, display mode, scale and power profile when comparing results. The project has yet to establish a hardware speedup or battery-life improvement over melonDS.

## How the Vulkan renderer reduces work

The CPU advances fixed-point gameplay and prepares the visible scene. The renderer keeps character meshes and textures resident on the GPU. Vulkan shades changed 8 × 8 terrain tiles, draws animated characters and composites the view. At larger window sizes, the [window shaders](renderer/course/README.md#reduce-window-shading-during-camera-movement) can limit shading to changed regions.

The renderer [excludes transparent sprite borders](renderer/course/README.md#transparent-sprite-borders) when deciding which tiles to redraw. On the underwater replay this cut actor clear area by 4.63% with retained rectangles. With the default clear mode, the Ghost House replay cleared 0.17% more area. These are Vulkan work counters measured on software rendering. Power and speed on a physical GPU remain open questions.

During [room changes](renderer/course/README.md#room-changes), the Vulkan backend skips unchanged graphics, palette, scroll and map data. Extending this optimization beyond the map cut post-warmup uploads on `parlor` from 90,056 to 36,920 bytes (59.0%) on Mesa llvmpipe. This measures transfer volume. Hardware timing and energy use remain unmeasured.

The [Ghost House staircase](renderer/course/README.md#scattered-terrain-updates) changes 98 map cells at once. Vulkan keeps every image in the terrain atlas, uploads the changed map entries in small runs and redraws only the visible parts of the stairs.

The [Vulkan backend](renderer/course/README.md#visibility-mask-uploads) keeps the upper and lower halves of its tile visibility masks in each frame slot. Updating only the halves that change reduced projection uploads by 11.4% in World 3-3 and 1.5% at the Ghost House entrance. Hardware frame time and power still need measurement.

In [World 3-3](renderer/course/README.md#world-3-3-underwater-entrance), the CPU keeps active currents running offscreen because their random choices affect enemies. The renderer can skip every bubble in a plume that lies outside the view. During the measured swim to the exit pipe, that check avoided 13,004 of 24,224 bubble projections (53.7%) and preserved all 8,815 visible positions. Linux x86-64 Callgrind counted 4.3% fewer instructions for simulation and scene preparation with the check enabled.

During loading, the native port [decodes actor meshes once per model](renderer/course/README.md#preparing-actor-meshes-once-per-model) and reuses their triangles across animation poses. Preparing models for the 19-course route used **64.4% fewer CPU instructions** on Linux x86-64. The data sent to Vulkan matched byte for byte.

The port [tracks the space occupied by moving actors](renderer/course/README.md#actor-coverage-measurements) so Vulkan can skip empty tiles. Tighter bounds for rotating wheels, enemies and moving dunes reduced occupied actor tiles by 5.35% and terrain workgroups by 1.16% on the 19-course replay.

When the camera pans sideways, the native port can reuse pixels on opaque platforms with repeating horizontal bands. Over [69,454 gameplay updates](renderer/course/README.md#terrain-work-during-horizontal-camera-movement), Vulkan dispatched 43,752 fewer terrain workgroups (0.22%). The smaller redraw regions increased tile list and header traffic by 0.32%.

The [Vulkan terrain shader](renderer/course/README.md#four-tile-runs-on-the-19-course-replay) can locate four adjacent tiles from one byte. This reduced terrain list uploads by **42.06%** on the same 19-course replay. Packing the lists takes more CPU instructions. Faster counting of actor tiles offset that cost in a separate Linux x86-64 test of the layered window path.

The renderer also [reuses Vulkan dispatch dimensions](renderer/course/README.md#reusing-terrain-dispatches). Across the 18-course `tower3-run` replay, the CPU wrote 68.8% fewer bytes to the indirect terrain commands. Both builds dispatched the same 19.49 million terrain workgroups.

With [`--actor-clears retained-rectangles`](renderer/course/README.md#measuring-actor-clears-through-world-3-tower), two moving characters can leave a stationary character between them untouched. On the same replay, the updated mode submitted 26.1% fewer clear rectangles and 3,523 fewer actor draws than its previous implementation. The default remains `bounds` pending hardware timing and power measurements.

At actor scales above 1×, Vulkan [packs the scenery snapshot](renderer/course/README.md#comparing-scenery-at-higher-actor-scales) used to skip unchanged window pixels. It needs **96 KiB per swapchain image**, down from 192 KiB. The displayed image stays at full precision. Four Linux replays from 720p to 4K halved the bytes read from these snapshots while shading the same number of window pixels.

The [incremental rendering tests](renderer/course/README.md#verify-incremental-rendering) compare each frame against a full native redraw. The [fidelity notes](renderer/README.md#fidelity-boundaries) describe differences that can remain relative to the DS.

The [actor vertex layouts](renderer/course/README.md#compare-actor-vertex-layouts) share texture coordinates and animation attributes across poses. On the 67,137-update `loft-run` replay, the same 425,701 vertices and their indices occupy 15.75 MB in the direct layout, 9.19 MB in the shared layout and 7.55 MB with `--actor-vertices compact`. The compact option preserves the original coordinate bits and uses Vulkan’s normalized color conversion. These figures measure resident data. Hardware timing and energy use remain open questions.

### Portability and iPad Metal

Linux Vulkan is the first target. The [portable core](renderer/course/README.md#portable-core) builds without Vulkan or SDL. The [iPad shader check](renderer/README.md#check-shader-portability-for-ipad) validates SPIR-V and translates shaders to Metal Shading Language. A native Metal backend, iPad app and on-device energy measurements remain future work.

## Repository map for developers and coding agents

Choose the build directory and tests for the component you change. The original DS build uses Ninja at the repository root. The Linux targets use separate CMake build directories.

| Task | Source entry points | Verification |
| --- | --- | --- |
| Load cartridge data and port gameplay | [Course loader](renderer/course/course.cpp), [controls and state](renderer/course/movement.hpp), [simulation](renderer/course/movement.cpp), [castle boss](renderer/course/sand_worm.cpp), [source adapter](renderer/course/port.py) | [Core tests](renderer/course/core_tests.cpp) and `--coverage` |
| Animate models and reduce redraws | [Models](renderer/course/models.cpp), [actor history](renderer/include/g3/actor_history.hpp), [terrain](renderer/include/g3/terrain.hpp) | [Rendering tests](renderer/course/tests.cpp) |
| Change Vulkan rendering or presentation | [Backend](renderer/src/vulkan.cpp), [shaders](renderer/shaders/), [frame layout](renderer/include/g3/geometry.hpp) | [Linux CI](.github/workflows/linux-vulkan.yml) and [window tests](renderer/course/README.md#test-the-displayed-window-without-a-rom) |
| Compare gameplay with the DS | [ROM player](renderer/play/), [paired benchmark](renderer/play/benchmark.py), [input tests](renderer/course/test_routes.py) | `ctest --test-dir build/play` and the paired replay |
| Work on the matching decompilation | [ARM9 code and overlays](src/), [headers](include/), [libraries](libs/), [USA configuration](config/usa/) | [Matching build and report](INSTALL.md) |

### Tests without a ROM or GPU

```sh
cmake -S renderer -B build/core -G Ninja -DCMAKE_BUILD_TYPE=Release -DG3_COURSE=ON -DG3_VULKAN=OFF
cmake --build build/core --parallel 2
ctest --test-dir build/core --output-on-failure
build/core/course/g3_course_core_tests --benchmark-history
```

### Tests with a USA ROM

Reproduce the course counts on the CPU. With the Vulkan build, check the castle replay at native and higher internal resolution, then verify both underwater courses.

```sh
build/core/course/g3_course_core_tests --coverage "$rom"
build/linux/course/g3_course_tests --verify-mummy "$rom" --scale 1
build/linux/course/g3_course_tests --verify-mummy "$rom" --scale 4
build/linux/course/g3_course_tests --verify-jets "$rom" --scale 4
build/linux/course/g3_course_tests --verify-lagoon "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-lagoon-run "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-foyer "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-foyer-run "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-stairs "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-stairs-run "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-pumpkin "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-pumpkin-run "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-gallery "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-gallery-run "$rom" --scale 1 --compact
build/linux/course/g3_course_tests --verify-stairwell "$rom" --scale 4 --compact
build/linux/course/g3_course_tests --verify-stairwell-run "$rom" --scale 1 --compact
```

## Nintendo DS decompilation

The matching project reconstructs the original *New Super Mario Bros.* DS program. It uses [ds-decomp](https://github.com/AetiasHax/ds-decomp), Metrowerks CodeWarrior for DS through [wibo](https://github.com/decompals/wibo), and [objdiff](https://github.com/encounter/objdiff). The source was written with AI assistance.

Follow [INSTALL.md](INSTALL.md) for the matching toolchain and ROM layout. The build checks the reconstructed USA ROM against [the expected digest](nsmb_usa.sha1).

## Progress

The generated report below tracks matching DS code and data. For playable Linux routes, see [standalone port coverage](#standalone-port-coverage).

### USA
<!-- progress:usa:start -->
![USA: function bytes by module](progress/usa/treemap.svg)

| Measure | Progress |
|---|---|
| Matched code | 100.00% (2,894,712 / 2,894,712 bytes) |
| Linked code (complete units) | 100.00% (2,894,670 bytes) |
| Overall accuracy (fuzzy) | 100.00% |
| Matched functions | 15,682 / 15,682 |
| Matched data | 100.00% (926,180 / 926,188 bytes) |
| Linked data (complete units) | 100.00% (926,180 bytes) |

_Last updated 2026-12-15. Over time: [graph](progress/usa/progress.svg), [`progress/usa/history.csv`](progress/usa/history.csv)._
<!-- progress:usa:end -->

[The progress tool](tools/progress.py) refreshes this section after a matching build with `ninja report && python3 tools/progress.py update`.

## Documentation

- [Contributing and repository conventions](CONTRIBUTING.md)
- [DS codebase, libraries and overlay map](docs/codebase.md)
- [Original compiler and build flags](docs/compiler.md)
- [Decompilation workflow](docs/decompiling.md) and [matching techniques](docs/matching.md)
- [Native course runtime](renderer/course/README.md), [DS player](renderer/play/README.md) and [Vulkan renderer](renderer/README.md)

This is an unofficial project. Nintendo owns the original game and its assets. The ROM player links [melonDS under GPL-3.0-or-later](https://github.com/melonDS-emu/melonDS/blob/1.1/LICENSE). See the [player build notes](renderer/play/README.md#build) for redistribution requirements.
