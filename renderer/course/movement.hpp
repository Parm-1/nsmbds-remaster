#pragma once
#include "course.hpp"
#include "world_cannon.hpp"
#include <bitset>

namespace native {
struct Controls {
    int direction = 0;
    bool run = false, jump = false;
    int vertical = 0;
    static Controls mushroom(unsigned tick) {
        return {tick < 140 ? 1 : 0, tick < 140, tick >= 114 && tick < 135};
    }
    // World 1-1. Pick up the mushroom, enter the underground room
    // from above, then hold Right to take its side exit back outside.
    static constexpr unsigned hillTicks = 1017, contactTicks = 1293, pipeTicks = 1932;
    static Controls pipeRoute(unsigned tick) {
        if (tick < 305) {
            return mushroom(tick);
        }
        static constexpr struct {
            unsigned start, end;
        } jumps[] = {{341, 369},   {412, 439},   {516, 541},   {573, 593},   {651, 664},
                     {725, 739},   {791, 808},   {891, 913},   {942, 966},   {1012, 1028},
                     {1032, 1061}, {1076, 1099}, {1197, 1229}, {1547, 1569}, {1619, 1641}};
        bool jump = false;
        for (auto interval : jumps) {
            if (tick < interval.end) {
                jump = tick >= interval.start;
                break;
            }
        }
        return {1, true, jump, tick >= 1235 && tick < 1250 ? 1 : 0};
    }
    // Skip the third jump to take the hit and reach the pipe as Small.
    static Controls damageRoute(unsigned tick) {
        auto input = pipeRoute(tick);
        if (tick >= 1012 && tick < 1028) {
            input.jump = false;
        }
        return input;
    }
    // Continue the underground route across the last gap, up the
    // staircase and onto the top of the pole using only controller inputs.
    static constexpr unsigned finishTicks = 2725;
    static Controls finishRoute(unsigned tick) {
        if (tick < pipeTicks) {
            return pipeRoute(tick);
        }
        bool jump = (tick >= 1980 && tick < 2034) || (tick >= 2054 && tick < 2074) || (tick >= 2117 && tick < 2148) ||
                    (tick >= 2156 && tick < 2186) || (tick >= 2199 && tick < 2240);
        return {1, true, jump};
    }
    // Stop below the flower brick, then turn back over the pipe
    // to land on it. Fire twice before rejoining the underground route.
    static constexpr unsigned fireTicks = finishTicks + 315;
    static Controls fireRoute(unsigned tick) {
        if (tick < 940) {
            return pipeRoute(tick);
        }
        if (tick < 1114) {
            bool jump = (tick >= 992 && tick < 1009) || (tick >= 1030 && tick < 1062) ||
                        (tick >= 1072 && tick < 1110);
            return {tick < 964 ? -1 : tick < 1009 ? 0 : tick < 1048 ? -1 : 1, true, jump};
        }
        if (tick < 1250) {
            return {0, tick == 1215 || tick == 1240};
        }
        return finishRoute(tick - (fireTicks - finishTicks));
    }
    // Take the high jump in the cave, turn back toward the buried coin
    // after exiting the pipe and break the bricks from above. Resume the
    // finish route on the far side of the pipe.
    static constexpr unsigned detourTicks = 391, starTicks = finishTicks + detourTicks;
    static Controls starRoute(unsigned tick) {
        if (tick < 1602) {
            return pipeRoute(tick);
        }
        if (tick >= pipeTicks + detourTicks) {
            // The detour approaches the green Koopa at full speed.
            auto t = tick - detourTicks;
            if (t < 2054) {
                return {1, true, (t >= 1958 && t < 1986) || (t >= 1988 && t < 2034)};
            }
            return finishRoute(t);
        }
        if (tick >= 2107 && tick < 2167) {
            return {0, true, false, 1};
        }
        bool left = (tick >= 1662 && tick < 1678) || (tick >= 1951 && tick < 2107);
        bool jump = (tick >= 1610 && tick < 1633) || (tick >= 1657 && tick < 1692) || (tick >= 2021 && tick < 2051) ||
                    (tick >= 2086 && tick < 2093) || (tick >= 2167 && tick < 2208) || (tick >= 2225 && tick < 2229) ||
                    (tick >= 2302 && tick < 2312);
        return {left ? -1 : 1, true, jump};
    }
    // Play both courses with real controls. The native handoff replaces
    // the world map between the last starRoute tick and the shaft drop.
    static constexpr unsigned relayTicks = starTicks + 2956;
    static Controls relay(unsigned tick) {
        if (tick < starTicks) {
            return starRoute(tick);
        }
        unsigned t = tick - starTicks;
        static constexpr struct {
            unsigned start, end;
        } jumps[] = {{95, 130},    {193, 225},   {294, 324},   {346, 353},   {405, 430},   {473, 477},
                     {776, 787},   {891, 895},   {1113, 1134}, {1160, 1169}, {1434, 1463}, {1481, 1521},
                     {1566, 1595}, {1611, 1639}, {1753, 1772}, {1803, 1815}, {1848, 1862}, {1957, 1968},
                     {2333, 2360}, {2396, 2423}, {2437, 2466}, {2477, 2510}};
        bool jump = false;
        for (auto interval : jumps) {
            if (t < interval.end) {
                jump = t >= interval.start;
                break;
            }
        }
        bool neutral = t < 110 || (t >= 1553 && t < 1563);
        return {neutral ? 0 : t >= 641 && t < 711 ? -1 : 1, true, jump};
    }
    // Carry through both normal exits, then follow the rocking
    // platforms to the World 1-3 castle with the same run button held.
    static constexpr unsigned canopyTicks = relayTicks + 1801;
    static Controls canopy(unsigned tick) {
        if (tick < relayTicks) {
            return relay(tick);
        }
        unsigned t = tick - relayTicks;
        static constexpr struct {
            unsigned start, end;
        } jumps[] = {{42, 60},     {106, 134},   {155, 183},   {235, 272},   {285, 330},  {437, 473}, {486, 521},
                     {548, 584},   {642, 680},   {696, 726},   {777, 813},   {847, 869},  {906, 941}, {969, 1001},
                     {1052, 1087}, {1115, 1133}, {1171, 1203}, {1233, 1264}, {1286, 1321}};
        for (auto interval : jumps) {
            if (t < interval.end) {
                return {1, true, t >= interval.start};
            }
        }
        return {1, true};
    }
    // Same first two courses as canopy. Chain two spin launches and
    // dive onto the spring cap to collect the high Star Coin in 1-3.
    static constexpr unsigned summitTicks = relayTicks + 2373;
    static Controls summit(unsigned tick) {
        if (tick < relayTicks) {
            return relay(tick);
        }
        unsigned t = tick - relayTicks;
        bool down = (t >= 409 && t < 418) || (t >= 526 && t < 540) || (t >= 1105 && t < 1141);
        bool neutral = down || (t >= 418 && t < 445) || (t >= 540 && t < 624);
        static constexpr struct {
            unsigned start, end;
        } jumps[] = {{42, 60},     {106, 134},   {211, 250},   {262, 308},   {429, 464},   {1168, 1201},
                     {1255, 1291}, {1325, 1347}, {1378, 1419}, {1467, 1499}, {1529, 1564}, {1612, 1630},
                     {1668, 1700}, {1740, 1771}, {1795, 1830}, {1859, 1894}};
        for (auto interval : jumps) {
            if (t < interval.end) {
                return {neutral ? 0 : 1, true, t >= interval.start, int(down)};
            }
        }
        return {1, true};
    }
    struct Run {
        unsigned length;
        int direction;
        bool jump = false;
        int vertical = 0;
        bool running = true;
    };
    // Build the run index at compile time. Random access and sequential
    // playback both cost one byte per tick and no scan of preceding runs.
    template <auto &inputs> static Controls sprint(unsigned tick) {
        static_assert(std::size(inputs) <= 256);
        static constexpr auto index = [] {
            constexpr auto length = [] {
                unsigned n = 0;
                for (auto part : inputs) {
                    n += part.length;
                }
                return n;
            }();
            std::array<std::uint8_t, length> table{};
            auto it = table.begin();
            for (unsigned i = 0; i < std::size(inputs); ++i) {
                it = std::fill_n(it, inputs[i].length, std::uint8_t(i));
            }
            return table;
        }();
        if (tick >= index.size()) {
            return {};
        }
        const auto &part = inputs[index[tick]];
        return {part.direction, part.running, part.jump, part.vertical};
    }
    // Reach the first Star Coin in the tower after three normal exits.
    // Each run keeps the sprint key held, including waits on the lifts.
    static constexpr unsigned towerTicks = summitTicks + 1731;
    static Controls tower(unsigned tick) {
        if (tick < summitTicks) {
            return summit(tick);
        }
        static constexpr Run inputs[] = {
            {249, 0},       {32, 0, true}, {8, 0},         {32, 0, true},  {8, 0},        {21, 0, true},
            {11, -1, true}, {8, -1},       {23, -1, true}, {9, 1, true},   {11, 1},       {32, 1, true},
            {9, 1},         {32, 1, true}, {16, 0},        {44, -1},       {14, 1, true}, {50, 0},
            {31, -1, true}, {1, -1},       {16, 1},        {160, 0},       {23, 1},       {32, 0},
            {32, -1, true}, {81, -1},      {6, 0, true},   {26, 1, true},  {11, 1},       {20, -1},
            {16, -1, true}, {16, 1},       {12, 0},        {27, -1},       {18, 1, true}, {14, 0, true},
            {14, 0},        {4, 1, true},  {6, 0, true},   {26, 0},        {76, 1},       {34, 1, true},
            {14, 1},        {78, 0},       {92, -1},       {14, -1, true}, {23, 0},       {15, 0, true},
            {29, 0},        {110, 1},      {14, 0, true},  {31, 0}};
        return sprint<inputs>(tick - summitTicks);
    }
    // Backtrack from the first Star Coin. Climb the moving staircase,
    // wait for the walls to retract and take the high Star Coin.
    static constexpr unsigned ascentTicks = towerTicks + 1050;
    static Controls ascent(unsigned tick) {
        if (tick < towerTicks) {
            return tower(tick);
        }
        static constexpr Run inputs[] = {
            {27, 0},       {102, -1},      {32, 0, true}, {12, 0},        {32, 0, true},  {36, 0},       {44, 1},
            {10, 1, true}, {22, -1, true}, {11, -1},      {3, 1},         {26, 1, true},  {6, -1, true}, {12, -1},
            {8, 1, true},  {24, 0, true},  {11, 0},       {6, -1},        {30, -1, true}, {2, 1, true},  {7, 1},
            {12, 0},       {28, 1},        {20, 0, true}, {12, -1, true}, {6, -1},        {195, 0},      {68, 1},
            {32, 0, true}, {7, 0},         {20, 1},       {32, 0, true},  {11, 0},        {32, 0, true}, {27, 0},
            {4, 1, true},  {28, 0, true},  {7, 0},        {7, -1},        {26, -1, true}, {6, 1, true},  {7, 1}};
        return sprint<inputs>(tick - towerTicks);
    }
    // Branch before the moving staircase. Shoot up the shaft, slide
    // down the left wall and return through both doors with Star Coin 2.
    static constexpr unsigned vaultTicks = summitTicks + 3121;
    static Controls vault(unsigned tick) {
        constexpr unsigned branch = summitTicks + 2194;
        if (tick < branch) {
            return ascent(tick);
        }
        static constexpr Run inputs[] = {{12, 0},
                                         {64, -1},
                                         {26, -1, true},
                                         {44, 0},
                                         {214, 0, false, 1},
                                         {66, -1},
                                         {22, 1},
                                         {201, 0, false, -1},
                                         {26, 1},
                                         {32, 1, true},
                                         {28, 0},
                                         {172, 0, false, -1},
                                         {20, 0}};
        return sprint<inputs>(tick - branch);
    }
    // Return to the moving staircase for the third Star Coin, climb
    // the closing stones and ride the second launch to the boss door.
    static constexpr unsigned spireTicks = summitTicks + 4540;
    static Controls spire(unsigned tick) {
        if (tick < vaultTicks) {
            return vault(tick);
        }
        static constexpr Run inputs[] = {
            {28, -1},       {6, -1, true},  {26, 1, true}, {12, 1},        {12, 1, true},  {20, 0, true},
            {20, 0},        {6, 1, true},   {26, 0, true}, {13, 0},        {6, 1, true},   {26, 0, true},
            {36, 0},        {4, 1, true},   {28, 0, true}, {7, 0},         {7, -1},        {22, -1, true},
            {10, 1, true},  {7, 1},         {180, 0},      {32, 0, true},  {82, 0},        {32, 0, true},
            {48, 0},        {32, 0, true},  {48, 0},       {32, 0, true},  {16, 0},        {3, -1},
            {32, 0, true},  {7, 0},         {28, 1},       {14, 1, true},  {18, -1, true}, {22, -1},
            {24, -1, true}, {8, 1, true},   {7, 1},        {3, 0},         {28, 1, true},  {4, -1, true},
            {7, -1},        {32, -1, true}, {20, -1},      {32, -1, true}, {7, -1},        {195, 0, false, 1},
            {44, 0},        {44, -1},       {12, 1},       {4, 0}};
        return sprint<inputs>(tick - vaultTicks);
    }
    // Replay the climb from the default tower entrance with fresh counters.
    static constexpr unsigned wallsTicks = spireTicks - summitTicks;
    static Controls walls(unsigned tick) {
        return tick < wallsTicks ? spire(summitTicks + tick) : Controls{};
    }
    static constexpr unsigned duelTicks = spireTicks + 1532;
    static Controls duel(unsigned tick) {
        if (tick < spireTicks) {
            return spire(tick);
        }
        static constexpr Run inputs[] = {{12, 0, false, -1}, {456, 0}, {32, 0, true}, {180, 0}, {13, 1, true},
                                         {19, 0, true},      {174, 0}, {32, 0, true}, {614, 0}};
        return sprint<inputs>(tick - spireTicks);
    }
    // After the tower, stomp the hopping Koopa, break through the
    // brick column and take the high path to the top of the flagpole.
    static constexpr unsigned ridgeTicks = duelTicks + 2036;
    static Controls ridge(unsigned tick) {
        if (tick < duelTicks) {
            return duel(tick);
        }
        static constexpr Run inputs[] = {
            {38, 1},       {32, 1, true},  {95, 1},       {32, 1, true}, {36, 1},       {32, 1, true}, {20, 1},
            {32, 1, true}, {127, 1},       {32, 1, true}, {184, 1},      {32, 1, true}, {33, 1},       {32, 1, true},
            {3, 1},        {23, -1, true}, {19, 0, true}, {4, 0},        {46, 0, true}, {1, 1},        {33, 1, true},
            {17, 1},       {32, 1, true},  {42, 1},       {33, 1, true}, {160, 1},      {32, 1, true}, {47, 1},
            {32, 1, true}, {103, 1},       {32, 1, true}, {15, 1},       {23, -1},      {36, 1, true}, {18, 1},
            {32, 1, true}, {496, 1}};
        return sprint<inputs>(tick - duelTicks);
    }
    // Boost off the joined springs for the first Star Coin. Use the
    // pulleys to reach the second, then clear the red ring and flagpole.
    static constexpr unsigned skyTicks = ridgeTicks + 2608;
    static Controls sky(unsigned tick) {
        if (tick < ridgeTicks) {
            return ridge(tick);
        }
        static constexpr Run inputs[] = {{208, 1}, {8, 1, true},  {112, 1}, {32, 1, true}, {432, 1}, {32, 1, true},
                                         {19, 1},  {2, 1, true},  {15, 1},  {24, 1, true}, {31, 1},  {9, 1, true},
                                         {49, 1},  {32, 1, true}, {22, 1},  {32, 1, true}, {56, 1},  {32, 1, true},
                                         {27, 1},  {32, 1, true}, {422, 1}, {8, 1, true},  {109, 1}, {8, 1, true},
                                         {176, 1}, {22, 1, true}, {657, 1}};
        return sprint<inputs>(tick - ridgeTicks);
    }
    // Cross the castle ropes, stomp Dry Bones and reach the red
    // door. The bridge replay continues from this position.
    static constexpr unsigned hallTicks = 1988;
    static Controls hall(unsigned tick) {
        static constexpr Run inputs[] = {
            {24, 1},  {15, 1, true}, {33, 1}, {5, 1, true},  {99, 1}, {38, 1, true}, {90, 1},  {32, 1, true},
            {39, 1},  {32, 1, true}, {35, 1}, {28, 1, true}, {50, 1}, {6, 1, true},  {30, 1},  {32, 1, true},
            {525, 1}, {27, 1, true}, {37, 1}, {3, 1, true},  {62, 1}, {4, 1, true},  {101, 1}, {35, 1, true},
            {50, 1},  {32, 1, true}, {48, 1}, {28, 1, true}, {46, 1}, {34, 1, true}, {158, 1}, {34, 1, true},
            {56, 1},  {32, 1, true}, {8, 1},  {27, -1},      {53, 0}};
        return sprint<inputs>(tick);
    }
    // Run the hall from its entrance with all three Star Coins. Brake
    // in the gap between presses and kick off the smooth right wall.
    static constexpr unsigned castleStarTicks = 3189;
    static Controls castleStars(unsigned tick) {
        if (tick < 1177) {
            return hall(tick);
        }
        if (tick < 1730) {
            static constexpr Run gap[] = {{24, 1}, {179, 0}, {20, 0, true}, {6, 1, true}, {3, 1},       {21, -1, true},
                                          {37, 0}, {7, -1},  {166, 0},      {14, 1},      {5, 1, true}, {71, 1}};
            return sprint<gap>(tick - 1177);
        }
        if (tick < 2072) {
            return hall(tick - 488);
        }
        // Jump from the loaded rope into the overhead pipe. Collect
        // the third coin, return through the pipe and cross the last gap.
        static constexpr Run finish[] = {
            {34, 1, true}, {69, 1},  {7, 0},  {56, 0, true, -1},  {268, 1}, {4, 1, true},  {50, 1}, {100, -1},
            {4, -1, true}, {15, -1}, {30, 0}, {120, 0, false, 1}, {137, 1}, {40, 1, true}, {55, 1}, {32, 1, true},
            {24, 1},       {27, -1}, {45, 0}};
        return sprint<finish>(tick - 2072);
    }
    // Start at the hall, take the red door, jump over the boss
    // and make a second, shorter jump onto the bridge switch.
    static constexpr unsigned bridgeTicks = hallTicks + 2235;
    static Controls bridge(unsigned tick) {
        if (tick < hallTicks) {
            return hall(tick);
        }
        tick -= hallTicks;
        if (tick < 60) {
            return {0, false, false, -1};
        }
        static constexpr Run inputs[] = {{385, 1}, {30, 1, true}, {615, 1}, {38, 1, true},
                                         {19, 1},  {9, 1, true},  {1079, 0}};
        return sprint<inputs>(tick - 60);
    }
    static constexpr unsigned castleTicks = skyTicks + hallTicks;
    static Controls castle(unsigned tick) {
        return tick < skyTicks ? sky(tick) : hall(tick - skyTicks);
    }
    static constexpr unsigned castleClearTicks = skyTicks + bridgeTicks;
    static Controls castleClear(unsigned tick) {
        return tick < skyTicks ? sky(tick) : bridge(tick - skyTicks);
    }
    // World 2-1. Run right, jump between the lift lines, wall kick
    // onto the upper ledge, then take the horizontal exit to the pole.
    static constexpr unsigned desertTicks = 2357;
    static Controls desert(unsigned tick) {
        static constexpr unsigned edges[] = {
            59,   94,   105,  126,  180,  187,  214,  249,  326,  361,  392,  427,  448,  464,  498,  516,  549,
            576,  642,  649,  682,  711,  741,  776,  859,  865,  891,  926,  964,  993,  1025, 1063, 1094, 1112,
            1142, 1177, 1210, 1245, 1274, 1313, 1345, 1385, 1390, 1413, 1760, 1785, 1802, 1836, 1883, 1905};
        auto first = std::begin(edges);
        return {1, true, bool((std::upper_bound(first, std::end(edges), tick) - first) & 1)};
    }
    static constexpr unsigned dunesTicks = castleClearTicks + desertTicks;
    static Controls dunes(unsigned tick) {
        return tick < castleClearTicks ? castleClear(tick) : desert(tick - castleClearTicks);
    }
    // The first castle replay includes a final held frame after the
    // clear. Keep that input in the castle, even when 2-1 is resident.
    static constexpr bool startsNextCourse(unsigned tick) {
        return tick == starTicks || tick == relayTicks || tick == summitTicks || tick == duelTicks ||
               tick == ridgeTicks || tick == skyTicks || tick == castleClearTicks || tick == dunesTicks ||
               tick == cloudRunTicks || tick == drainRunTicks || tick == oasisRunTicks || tick == wheelsRunTicks ||
               tick == blocksRunTicks || tick == driftRunTicks || tick == mummyRunTicks || tick == coastRunTicks ||
               tick == skywayRunTicks || tick == tower3RunTicks || tick == lagoonRunTicks || tick == hauntRunTicks ||
               tick == skipperRunTicks || tick == snowRunTicks || tick == frostRunTicks || tick == tower5RunTicks ||
               tick == glideRunTicks || tick == manorRunTicks || tick == capsRunTicks || tick == peteyRunTicks ||
               tick == cliffRunTicks || tick == tideRunTicks || tick == tower6RunTicks || tick == forestRunTicks ||
               tick == firebarsRunTicks || tick == lavaTowerRunTicks || tick == whirlpoolRunTicks ||
               tick == spinCliffsRunTicks || tick == tankRunTicks || tick == graveyardRunTicks ||
               tick == cisternRunTicks || tick == crusherTowerRunTicks || tick == morayRunTicks ||
               tick == scuttleRunTicks || tick == dryCastleRunTicks || tick == balanceRunTicks ||
               tick == volcanoRunTicks || tick == brigadeRunTicks || tick == eruptionRunTicks || tick == snakeRunTicks;
    }
    // World 2-2. Stomp the cloud rider, then cross the cannon and both
    // rocking mushrooms. Release the controls on the pole.
    static constexpr unsigned cloudTicks = 1896;
    static Controls cloud(unsigned tick) {
        if (tick >= 1450) {
            return {};
        }
        static constexpr unsigned edges[] = {158,  182,  289,  323,  372,  395,  457,  493,  533,  553,
                                             674,  707,  772,  806,  923,  932,  970,  1001, 1029, 1049,
                                             1082, 1109, 1141, 1178, 1212, 1249, 1310, 1347, 1382, 1419};
        auto first = std::begin(edges);
        return {1, true, bool((std::upper_bound(first, std::end(edges), tick) - first) & 1)};
    }
    static constexpr unsigned cloudRunTicks = dunesTicks + cloudTicks;
    static Controls cloudRun(unsigned tick) {
        return tick < dunesTicks ? dunes(tick) : cloud(tick - dunesTicks);
    }
    // World 2-3 through the first one-way gate. The slide is automatic.
    static constexpr unsigned chuteTicks = 1007;
    static Controls chute(unsigned tick) {
        if (tick < 109) {
            return {tick < 100, tick < 100, tick >= 49 && tick < 79, tick >= 98};
        }
        if (tick < 567) {
            return {};
        }
        if (tick < 807) {
            return {1, true};
        }
        if (tick < 909) {
            return {0, false, tick < 817, tick >= 817};
        }
        return {-1, true};
    }
    static constexpr unsigned chuteRunTicks = cloudRunTicks + chuteTicks;
    static Controls chuteRun(unsigned tick) {
        return tick < cloudRunTicks ? cloudRun(tick) : chute(tick - cloudRunTicks);
    }
    // World 2-3 to the checkpoint. Take the high route above the plant.
    static constexpr unsigned sewerTicks = 2110, sewerRunTicks = cloudRunTicks + sewerTicks;
    static constexpr unsigned floodTicks = 3424, floodRunTicks = cloudRunTicks + floodTicks;
    static Controls sewer(unsigned tick) {
        if (tick < chuteTicks) {
            return chute(tick);
        }
        if (tick < 1138) {
            return {-1, true, (tick >= 1033 && tick < 1042) || (tick >= 1071 && tick < 1120)};
        }
        if (tick < 1340) {
            return {0, false, tick >= 1162 && tick < 1173, tick >= 1173};
        }
        if (tick < 1667) {
            return {1, true, tick >= 1625 && tick < 1652};
        }
        if (tick < 1721) {
            return {-1, true, tick >= 1681 && tick < 1711};
        }
        if (tick < 1854) {
            return {1, true, tick < 1756};
        }
        // A short reversal lines up both downward flaps.
        if (tick < 1906) {
            return tick < 1863 ? Controls{-1, true} : Controls{};
        }
        return {1, true};
    }
    static Controls sewerRun(unsigned tick) {
        return tick < cloudRunTicks ? cloudRun(tick) : sewer(tick - cloudRunTicks);
    }
    static Controls flood(unsigned tick) {
        if (tick < 2265) {
            return sewer(tick);
        }
        // Backtrack to the shaft, double back below the overhang,
        // then jump through the ledge and tap Jump to step on the switch.
        if (tick < 2634) {
            return {tick < 2411 ? -1 : 1, true};
        }
        if (tick < 2735) {
            return {-1, true, (tick >= 2637 && tick < 2679) || (tick >= 2714 && tick < 2718)};
        }
        return {1, true, tick >= 2830 && (tick - 2830) % 26 < 8};
    }
    static Controls floodRun(unsigned tick) {
        return tick < cloudRunTicks ? cloudRun(tick) : flood(tick - cloudRunTicks);
    }
    static constexpr unsigned drainTicks = 5305, drainRunTicks = cloudRunTicks + drainTicks;
    static Controls drain(unsigned tick) {
        if (tick < floodTicks) {
            return flood(tick);
        }
        // Clear the giant plant, climb to the switch, then take the
        // lower loop back to the one-way gate and cross the red blocks.
        static constexpr unsigned edges[] = {3538, 3600, 3655, 3690, 3724, 3757, 3812, 3844, 3863, 3895, 3914,
                                             3946, 3986, 4020, 4068, 4100, 4309, 4342, 4359, 4391, 4829, 4874};
        auto first = std::begin(edges);
        return {tick >= 4100 && tick < 4355 ? -1 : 1, true,
                bool((std::upper_bound(first, std::end(edges), tick) - first) & 1)};
    }
    static Controls drainRun(unsigned tick) {
        return tick < cloudRunTicks ? cloudRun(tick) : drain(tick - cloudRunTicks);
    }
    static constexpr unsigned oasisTicks = 3382, oasisRunTicks = drainRunTicks + oasisTicks;
    static Controls oasis(unsigned tick) {
        // World 2-4. Swim through the canyon, hit the hidden switch
        // block, wall jump back to the ledge and cross both raised dunes.
        static constexpr unsigned edges[] = {
            132,  177,  213,  258,  266,  311,  318,  349,  381,  415,  458,  497,  502,  520,  925,  934,  955,  964,
            985,  994,  1015, 1024, 1045, 1054, 1075, 1084, 1105, 1114, 1135, 1144, 1177, 1186, 1207, 1216, 1236, 1270,
            1292, 1326, 1354, 1389, 1413, 1448, 1476, 1511, 1534, 1569, 1590, 1616, 1637, 1648, 1685, 1715, 1772, 1805,
            1920, 1930, 1951, 1977, 1979, 2011, 2042, 2051, 2253, 2286, 2300, 2313, 2373, 2391, 2407, 2443, 2476, 2508,
            2541, 2573, 2606, 2638, 2664, 2696, 2719, 2751, 2780, 2812, 2838, 2870, 2914, 2944};
        bool left = (tick >= 415 && tick < 457) || (tick >= 560 && tick < 590) || (tick >= 1856 && tick < 1937) ||
                    (tick >= 2080 && tick < 2109);
        bool wait = (tick >= 725 && tick < 795) || (tick >= 2109 && tick < 2233);
        auto first = std::begin(edges);
        return {left ? -1 : wait ? 0 : 1, true, bool((std::upper_bound(first, std::end(edges), tick) - first) & 1)};
    }
    static Controls oasisRun(unsigned tick) {
        return tick < drainRunTicks ? drainRun(tick) : oasis(tick - drainRunTicks);
    }
    static constexpr unsigned wheelsTicks = 4575, wheelsRunTicks = oasisRunTicks + wheelsTicks;
    static Controls wheels(unsigned tick) {
        // World 2 tower. Ride the five wheels, drop from the bars, boost
        // off the jump board and activate both groups of square lifts.
        // Finish the arena with a stomp followed by a ground pound.
        static constexpr Run inputs[] = {
            {26, 1},
            {36, 1, true},
            {12, 1},
            {29, 1, true},
            {51, 1},
            {41, 1, true},
            {9, 1},
            {27, -1},
            {272, 0},
            {18, 0, true},
            {13, -1, true},
            {41, 0},
            {35, 0, true},
            {310, 0},
            {60, -1},
            {11, 1, true},
            {35, -1},
            {36, -1, true},
            {173, -1},
            {8, 0, false, 1},
            {35, -1},
            {35, -1, true},
            {18, -1},
            {35, -1, true},
            {29, -1},
            {37, 1, true},
            {8, 1},
            {34, 1, true},
            {20, 1},
            {26, 0},
            {35, 0, true},
            {205, 0},
            {8, 1},
            {39, 1, true},
            {10, 1},
            {32, 1, true},
            {141, 1},
            {1, 1, false, 1},
            {46, 1},
            {34, 1, true},
            {25, 1},
            {34, 1, true},
            {12, 1},
            {16, 1, true, -1},
            {82, 0, true, -1},
            {98, 1},
            {32, 1, true},
            {7, 1},
            {18, 1, true},
            {18, 1},
            {32, 1, true},
            {27, 1},
            {33, 1, true},
            {10, 1},
            {34, -1, true},
            {15, -1},
            {34, -1, true},
            {25, -1},
            {20, -1, true},
            {31, -1},
            {27, -1, true},
            {5, 1, true},
            {20, 1},
            {34, 1, true},
            {46, 1},
            {37, 1, true},
            {22, 1},
            {32, 1, true},
            {8, 1},
            {17, -1, true},
            {5, 0, false, 1},
            {53, 0},
            {5, -1},
            {33, -1, true},
            {24, -1},
            {6, -1, true},
            {8, -1},
            {23, 1},
            {9, 1, true, -1},
            {52, 0, true, -1},
            {159, 1},
            {141, 0, false, -1},
            {336, 0},
            {15, 0, true},
            {194, 0},
            {18, 0, true},
            {6, 0, false, 1},
            {566, 0},
        };
        return sprint<inputs>(tick);
    }
    static Controls wheelsRun(unsigned tick) {
        return tick < oasisRunTicks ? oasisRun(tick) : wheels(tick - oasisRunTicks);
    }
    static constexpr unsigned blocksTicks = 2247, blocksRunTicks = wheelsRunTicks + blocksTicks;
    static Controls blocks(unsigned tick) {
        // Cross the stacks, brake on the rising lift, jump past the
        // second throw and take the ceiling pipe to the flag.
        static constexpr Run inputs[] = {
            {1, 1},
            {4, 1, true},
            {25, 1},
            {34, 1, true},
            {22, 1},
            {4, 1, true},
            {26, 1},
            {4, 1, true},
            {18, 1},
            {6, 1, true},
            {3, 1},
            {21, 1, true},
            {8, 1},
            {32, 1, true},
            {40, 1},
            {20, 1, true},
            {24, 1},
            {16, 1, true},
            {4, 1},
            {24, 1, true},
            {5, 1},
            {16, 1, true},
            {3, 1},
            {4, 1, true},
            {35, 1},
            {9, 1, true},
            {1, 1},
            {16, 1, true},
            {16, 1},
            {15, 1, true},
            {1, 1},
            {4, 1, true},
            {23, 1},
            {16, 1, true},
            {4, 1},
            {24, 1, true},
            {9, 1},
            {31, 1, true},
            {24, 1},
            {24, 1, true},
            {46, 1},
            {9, 1, true},
            {1, 1},
            {16, 1, true},
            {45, 1},
            {9, 1, true},
            {4, 1},
            {22, 1, true},
            {1, 1},
            {27, 1, true},
            {29, 1},
            {15, 1, true},
            {2, 1},
            {22, 1, true},
            {22, 1},
            {18, 1, true},
            {18, 1},
            {14, 1, true},
            {1, 1},
            {23, 1, true},
            {2, 1},
            {16, 1, true},
            {40, 1},
            {14, 1, true},
            {2, 1},
            {22, 1, true},
            {25, 1},
            {16, 1, true},
            {10, -1},
            {117, 0},
            {18, 1},
            {40, 1, true},
            {28, 1},
            {36, 1, true},
            {14, 1},
            {24, 1, true},
            {31, 1, false, -1},
            {11, 1, true, -1},
            {305, 1},
            {32, 1, true},
            {484, 1},
        };
        return sprint<inputs>(tick);
    }
    static Controls blocksRun(unsigned tick) {
        return tick < wheelsRunTicks ? wheelsRun(tick) : blocks(tick - wheelsRunTicks);
    }
    static constexpr unsigned driftTicks = 8756, driftRunTicks = blocksRunTicks + driftTicks;
    static Controls drift(unsigned tick) {
        // Ride the first platform, step onto the descending lifts,
        // work the bellows and jump from the return pipe to the pole.
        static constexpr Run inputs[] = {
            {1, 0, false, 0, false},
            {24, 1},
            {27, 1, true},
            {70, 1},
            {13, 1, true},
            {23, 1, true, -1},
            {155, 1, false, -1},
            {59, 1},
            {2528, 0, false, 0, false},
            {5, 1, true},
            {25, 0, true, 0, false},
            {1172, 0, false, 0, false},
            {22, 1},
            {1721, 0, false, 0, false},
            {35, -1, false, 0, false},
            {82, 0, false, 0, false},
            {20, 1},
            {17, 1, true},
            {12, 0, true, 0, false},
            {161, 0, false, 0, false},
            {10, 1},
            {28, 1, true},
            {102, 0, false, 0, false},
            {6, 1},
            {25, 1, true},
            {6, 0, true, 0, false},
            {156, 0, false, 0, false},
            {6, 1},
            {13, 1, true},
            {378, 0, false, 0, false},
            {6, 1},
            {30, 1, true},
            {274, 0, false, 0, false},
            {145, 1},
            {25, 0, false, 0, false},
            {24, 0, true, 0, false},
            {66, 0, false, 1, false},
            {10, 0, false, 0, false},
            {24, 0, true, 0, false},
            {62, 0, false, 1, false},
            {14, 0, false, 0, false},
            {24, 0, true, 0, false},
            {62, 0, false, 1, false},
            {14, 0, false, 0, false},
            {24, 0, true, 0, false},
            {62, 0, false, 1, false},
            {14, 0, false, 0, false},
            {32, 1, true},
            {25, 1},
            {29, 1, true},
            {7, 1},
            {168, 0, false, 1, false},
            {151, 1},
            {27, 1, true},
            {29, 1},
            {27, 1, true},
            {479, 1},
        };
        return sprint<inputs>(tick);
    }
    static Controls driftRun(unsigned tick) {
        return tick < blocksRunTicks ? blocksRun(tick) : drift(tick - blocksRunTicks);
    }
    // World 2 castle. Cross the staircase, swing over the large
    // ball, brake at the low passages and enter the checkpoint room.
    static constexpr unsigned ironTicks = 1601, ironRunTicks = driftRunTicks + ironTicks;
    static Controls iron(unsigned tick) {
        static constexpr Run inputs[] = {{80, 1},
                                         {26, 1, true},
                                         {33, 1},
                                         {26, 1, true},
                                         {38, 1},
                                         {26, 1, true},
                                         {44, 1},
                                         {26, 1, true},
                                         {37, 1},
                                         {26, 1, true},
                                         {80, 1},
                                         {26, 1, true},
                                         {25, 1},
                                         {9, 1, true},
                                         {50, 1},
                                         {26, 1, true},
                                         {30, 1},
                                         {26, 1, true},
                                         {60, 1},
                                         {6, 1, true},
                                         {27, 1},
                                         {16, -1},
                                         {58, 0},
                                         {27, 1},
                                         {26, 1, true},
                                         {12, 1},
                                         {16, -1},
                                         {46, 0},
                                         {31, 1},
                                         {26, 1, true},
                                         {21, 1},
                                         {8, -1},
                                         {14, 0},
                                         {9, 1},
                                         {26, 1, true},
                                         {161, 1},
                                         {12, -1},
                                         {14, 0},
                                         {11, 1},
                                         {5, 1, true},
                                         {16, 1},
                                         {26, 1, true},
                                         {29, 1},
                                         {20, 0, false, -1},
                                         {205, 0, false, 0, false},
                                         {39, 1}};
        return sprint<inputs>(tick);
    }
    static Controls ironRun(unsigned tick) {
        return tick < driftRunTicks ? driftRun(tick) : iron(tick - driftRunTicks);
    }
    // Continue past the checkpoint. Stomp the shot above the stairs,
    // lower the sand and jump back over the last cannon into the trough.
    static constexpr unsigned barrageTicks = 2279, barrageRunTicks = driftRunTicks + barrageTicks;
    static Controls barrage(unsigned tick) {
        if (tick < ironTicks) {
            return iron(tick);
        }
        static constexpr Run inputs[] = {{54, 1},       {26, 1, true},  {104, 1},      {26, 1, true}, {43, 1},
                                         {26, 1, true}, {35, 1},        {26, 1, true}, {71, 1},       {26, 1, true},
                                         {42, 1},       {26, 1, true},  {34, 1},       {26, 1, true}, {29, 1},
                                         {19, -1},      {26, -1, true}, {38, -1},      {1, 1}};
        return sprint<inputs>(tick - ironTicks);
    }
    static Controls barrageRun(unsigned tick) {
        return tick < driftRunTicks ? driftRun(tick) : barrage(tick - driftRunTicks);
    }
    // Wait for the ball to turn, clear the short chain and climb
    // the stairs. Lower the second trough, then return to the big
    // door. Stop at the end of the corridor before the boss intro.
    static constexpr unsigned tombTicks = 3638, tombRunTicks = driftRunTicks + tombTicks;
    static Controls tomb(unsigned tick) {
        if (tick < barrageTicks) {
            return barrage(tick);
        }
        static constexpr Run inputs[] = {{26, 1},
                                         {130, 0},
                                         {57, 1},
                                         {26, 1, true},
                                         {83, 1},
                                         {11, 1, true},
                                         {38, 1},
                                         {26, 1, true},
                                         {100, 1},
                                         {26, 1, true},
                                         {19, 1},
                                         {26, 1, true},
                                         {25, 1},
                                         {11, 1, true},
                                         {31, 1},
                                         {26, 1, true},
                                         {55, 1},
                                         {12, 1, true},
                                         {61, 1},
                                         {31, -1},
                                         {11, -1, true},
                                         {33, -1},
                                         {317, 0, false, -1},
                                         {178, 1}};
        return sprint<inputs>(tick - barrageTicks);
    }
    static Controls tombRun(unsigned tick) {
        return tick < driftRunTicks ? driftRun(tick) : tomb(tick - driftRunTicks);
    }
    // Keep the running approach, stomp the head, then turn at the
    // wall and ground pound the shorter rise. Collect the key on foot.
    static constexpr unsigned mummyTicks = 5268, mummyRunTicks = driftRunTicks + mummyTicks;
    static Controls mummy(unsigned tick) {
        if (tick < tombTicks) {
            return tomb(tick);
        }
        static constexpr Run inputs[] = {
            {462, 1}, {26, 1, true}, {115, 1}, {23, -1}, {20, -1, true}, {39, 0, false, 1}, {296, 0, false, 0, false},
            {649, 1}};
        return sprint<inputs>(tick - tombTicks);
    }
    static Controls mummyRun(unsigned tick) {
        return tick < driftRunTicks ? driftRun(tick) : mummy(tick - driftRunTicks);
    }
    // World 3-1 opening. Jump onto the beach pipe, dive beneath
    // the first pair and resume stroking past the question blocks.
    static constexpr unsigned shoreTicks = 600, shoreRunTicks = mummyRunTicks + shoreTicks;
    static Controls shore(unsigned tick) {
        if (tick < 78) {
            return {1, true, tick >= 30 && tick < 49};
        }
        if (tick < 323) {
            return {0, false, false, 1};
        }
        bool stroke = (tick >= 420 && tick < 434) || (tick >= 438 && tick < 450) || (tick >= 550 && tick < 564) ||
                      (tick >= 570 && tick < 580) || (tick >= 592 && tick < shoreTicks);
        return {1, false, stroke};
    }
    static Controls shoreRun(unsigned tick) {
        return tick < mummyRunTicks ? mummyRun(tick) : shore(tick - mummyRunTicks);
    }
    // Stay below the first school, then climb over the second one
    // and cross the underwater checkpoint without touching the ceiling.
    static constexpr unsigned shoalTicks = 1800, shoalRunTicks = mummyRunTicks + shoalTicks;
    static Controls shoal(unsigned tick) {
        if (tick < shoreTicks) {
            return shore(tick);
        }
        static constexpr struct {
            unsigned start, end;
        } strokes[] = {{600, 606},   {614, 624},   {635, 649},   {657, 682},   {690, 710},   {1470, 1481},
                       {1495, 1506}, {1514, 1524}, {1536, 1547}, {1556, 1567}, {1605, 1617}, {1630, 1640},
                       {1670, 1683}, {1705, 1717}, {1744, 1754}, {1775, 1785}};
        for (auto interval : strokes) {
            if (tick < interval.end) {
                return {1, false, tick >= interval.start};
            }
        }
        return {1};
    }
    static Controls shoalRun(unsigned tick) {
        return tick < mummyRunTicks ? mummyRun(tick) : shoal(tick - mummyRunTicks);
    }
    // Walk along the bottom after the checkpoint, then swim over the
    // pipe mouths. A slower stroke carries the player below the last jets.
    static constexpr unsigned jetsTicks = 3000, jetsRunTicks = mummyRunTicks + jetsTicks;
    static Controls jets(unsigned tick) {
        if (tick < shoalTicks) {
            return shoal(tick);
        }
        bool stroke = (tick >= 1960 && tick < 2024 && (tick - 1960) % 26 < 12) ||
                      (tick >= 2050 && tick < 2512 && (tick - 2050) % 30 < 12) ||
                      (tick >= 2560 && tick < jetsTicks && (tick - 2560) % 36 < 13);
        return {1, false, stroke};
    }
    static Controls jetsRun(unsigned tick) {
        return tick < mummyRunTicks ? mummyRun(tick) : jets(tick - mummyRunTicks);
    }
    // Take a lower line past the blocks, then shorten the last strokes
    // to reach the overhead exit without landing on the seabed.
    static constexpr unsigned coastTicks = 4828, coastRunTicks = mummyRunTicks + coastTicks;
    static Controls coast(unsigned tick) {
        if (tick < jetsTicks) {
            return jets(tick);
        }
        if (tick < 4115) {
            bool stroke = (tick >= 3010 && tick < 3020) || (tick >= 3040 && tick < 3900 && (tick - 3040) % 37 < 10) ||
                          (tick >= 3921 && tick < 4049 && (tick - 3921) % 32 < 10);
            return {1, false, stroke, tick >= 4000 ? -1 : 0};
        }
        if (tick < 4264) {
            return {};
        }
        return {1, true, (tick >= 4304 && tick < 4346) || (tick >= 4364 && tick < 4406)};
    }
    static Controls coastRun(unsigned tick) {
        return tick < mummyRunTicks ? mummyRun(tick) : coast(tick - mummyRunTicks);
    }
    // World 3-2. The first frame accepts input before the timer starts.
    // Bounce from a jumping Goomba, hop under the bricks and reach the flag.
    static constexpr unsigned treetopsTicks = 740, treetopsRunTicks = coastRunTicks + treetopsTicks;
    static Controls treetops(unsigned tick) {
        if (!tick) {
            return {};
        }
        auto jump = [tick](unsigned start) { return tick - start < 40; };
        return {1, true,
                jump(35) || jump(121) || jump(199) || jump(298) || jump(351) || jump(445) ||
                    (tick >= 520 && tick < 524) || jump(551) || jump(675)};
    }
    // Continue over both traveling caps to the flag. The releases
    // let each cap carry the player across its gap.
    static constexpr unsigned skywayTicks = 2899, skywayRunTicks = coastRunTicks + skywayTicks;
    static Controls skyway(unsigned tick) {
        if (tick < treetopsTicks) {
            return treetops(tick);
        }
        if ((tick >= 1092 && tick < 1421) || (tick >= 1725 && tick < 2291)) {
            return {};
        }
        if (tick >= 1717 && tick < 1725) {
            return {-1};
        }
        auto jump = [tick](unsigned start) { return tick - start < 40; };
        return {1, true,
                jump(740) || jump(824) || jump(875) || jump(951) || jump(1009) || jump(1451) || jump(1521) ||
                    jump(1581) || jump(1669) || jump(2311) || jump(2426)};
    }
    // World 3 Tower. Jump to the centre pipe, catch three nets and
    // turn the wide panel. Hold Up and Run to climb behind the sparks.
    // On a fresh boot the first accepted input moves the player
    // before the first course-clock decrement.
    static constexpr unsigned fenceTicks = 600, fenceRunTicks = skywayRunTicks + fenceTicks;
    static Controls fence(unsigned tick) {
        if (tick < 89) {
            return {1, true, tick >= 35 && tick < 75};
        }
        if (tick < 213) {
            return {0, false, false, 1};
        }
        return {0, tick >= 446, (tick >= 324 && tick < 359) || (tick >= 401 && tick < 431), -1};
    }
    static Controls fenceRun(unsigned tick) {
        return tick < skywayRunTicks ? skywayRun(tick) : fence(tick - skywayRunTicks);
    }
    // Leap behind the net, steer past the red climber and grab the
    // mesh above it. Continuing straight up makes contact instead.
    static constexpr unsigned dodgeTicks = 700, dodgeRunTicks = skywayRunTicks + dodgeTicks;
    static Controls dodge(unsigned tick) {
        if (tick < fenceTicks) {
            return fence(tick);
        }
        tick -= fenceTicks;
        return {int(tick >= 28 && tick < 46), true, tick < 28, -1};
    }
    static Controls dodgeRun(unsigned tick) {
        return tick < skywayRunTicks ? skywayRun(tick) : dodge(tick - skywayRunTicks);
    }
    // Descend to the narrow ledge, thread the gap and cross the upper
    // door. The tower clock stops during the two door animations.
    static constexpr unsigned doorwayTicks = 1600, doorwayRunTicks = skywayRunTicks + doorwayTicks;
    static Controls doorway(unsigned tick) {
        if (tick < dodgeTicks) {
            return dodge(tick);
        }
        static constexpr Run inputs[] = {
            // Cross to the centre net and jump through the one-tile gap.
            {45, -1, false, 1},
            {30, -1},
            {45, 0, true, -1},
            {24, 1, false, -1},
            {1, 0, false, -1},
            {16, 0, true, -1},
            {28, -1, true, -1},
            {32, -1, false, -1},
            // Climb behind the Star Coin and the two green Koopas.
            {32, -1, true, -1},
            {36, 0, false, -1},
            {37, 1, false, -1},
            {2, 0, false, -1},
            {9, 0, true, -1},
            {28, -1, true, -1},
            {60, 0, false, -1},
            // Jump onto the brick, then left to the door.
            {10, -1},
            {1, 0, false, -1},
            {17, 0, true, -1},
            {26, 1, true, -1},
            {14, -1},
            {35, -1, true},
            {20, -1},
            // Let the exit finish, then catch the next panel.
            {2, 0, false, -1, false},
            {240, 0, false, 0, false},
            {10, 1},
            {24, 1, true},
            {76, 0, false, -1},
        };
        return sprint<inputs>(tick - dodgeTicks);
    }
    static Controls doorwayRun(unsigned tick) {
        return tick < skywayRunTicks ? skywayRun(tick) : doorway(tick - skywayRunTicks);
    }
    static constexpr unsigned loftTicks = 2240, loftRunTicks = skywayRunTicks + loftTicks;
    static Controls loft(unsigned tick) {
        if (tick < doorwayTicks) {
            return doorway(tick);
        }
        static constexpr Run inputs[] = {
            // Sidestep the descending climber, then jump across the gap.
            {45, 0, true, -1},
            {62, 0, false, -1},
            {13, -1, false, -1},
            {13, 0, false, -1},
            {38, 0, true, -1},
            {27, 0, false, -1},
            // Launch right, brake on the ledge and take the door to the third shaft.
            {17, 1, true, -1},
            {20, 0, true, -1},
            {74, 0, false, -1},
            {45, 1, false, -1},
            {34, 1, true},
            {15, -1},
            {18, 0, false, 0, false},
            {3, 0, false, -1, false},
            {216, 0, false, 0, false},
        };
        return sprint<inputs>(tick - doorwayTicks);
    }
    static Controls loftRun(unsigned tick) {
        return tick < skywayRunTicks ? skywayRun(tick) : loft(tick - skywayRunTicks);
    }
    static constexpr unsigned tower3Ticks = 3957, tower3RunTicks = skywayRunTicks + tower3Ticks;
    static Controls tower3(unsigned tick) {
        if (tick < loftTicks) {
            return loft(tick);
        }
        static constexpr Run inputs[] = {
            // Cross the lower corridor and use the narrow left ledge
            // for a second jump up to the large door.
            {108, 1},
            {12, 1, true},
            {45, -1},
            {23, -1, true},
            {28, -1},
            {22, -1, true},
            {78, -1},
            {15, 1},
            {16, 0, false, 0, false},
            {4, 0, false, -1, false},
            // Rebound toward the middle of the platform, then pound
            // the faster second approach before the turn finishes.
            {505, 0, false, 0, false},
            {15, 0, true},
            {194, 0},
            {18, 0, true},
            {6, 0, false, 1},
            {628, 0},
        };
        return sprint<inputs>(tick - loftTicks);
    }
    static Controls tower3Run(unsigned tick) {
        return tick < skywayRunTicks ? skywayRun(tick) : tower3(tick - skywayRunTicks);
    }
    static constexpr unsigned reefTicks = 600, reefRunTicks = tower3RunTicks + reefTicks;
    static Controls reef(unsigned tick) {
        // Jump over the pool, land beside the green pipe and jump
        // again. Down stays held through the transfer and first swim.
        static constexpr Run surface[] = {
            {20, 1},
            {16, 1, true},
            {56, 1},
            {28, 1, true},
            {12, 1, false, 0, false},
            {268, 0, false, 1, false},
            {31, 1, false, 0, false},
        };
        if (tick >= reefTicks) {
            return {};
        }
        if (tick < 431) {
            return sprint<surface>(tick);
        }
        // Swim beneath the first Blooper and collect a drifting coin.
        return {1, false, (tick - 431) % 33 < 4};
    }
    static Controls reefRun(unsigned tick) {
        return tick < tower3RunTicks ? tower3Run(tick) : reef(tick - tower3RunTicks);
    }
    static constexpr unsigned coralTicks = 1760, coralRunTicks = tower3RunTicks + coralTicks;
    static Controls coral(unsigned tick) {
        if (tick < reefTicks) {
            return reef(tick);
        }
        if (tick >= coralTicks) {
            return {};
        }
        // Swim over the fish, coast into the shaft, then turn for
        // the Star Coin in the alcove below the left wall.
        if (tick < 1510) {
            return {1, false, tick >= 613 && tick < 1340 && (tick - 613) % 30 < 18};
        }
        return {-1, false, (tick >= 1670 && tick < 1678) || (tick >= 1700 && tick < 1708)};
    }
    static Controls coralRun(unsigned tick) {
        return tick < tower3RunTicks ? tower3Run(tick) : coral(tick - tower3RunTicks);
    }
    static constexpr unsigned surgeTicks = 2304, surgeRunTicks = tower3RunTicks + surgeTicks;
    static Controls surge(unsigned tick) {
        if (tick < coralTicks) {
            return coral(tick);
        }
        if (tick == coralTicks || tick >= surgeTicks) {
            return {};
        }
        // Walk out of the alcove, then stroke past the checkpoint
        // and into the opposing jets above the return shaft.
        return {1, false, tick >= 1870 && (tick - 1870) % 22 < 4};
    }
    static Controls surgeRun(unsigned tick) {
        return tick < tower3RunTicks ? tower3Run(tick) : surge(tick - tower3RunTicks);
    }
    static constexpr unsigned lagoonTicks = 4767, lagoonRunTicks = tower3RunTicks + lagoonTicks;
    static Controls lagoon(unsigned tick) {
        if (tick < surgeTicks) {
            return surge(tick);
        }
        if (tick >= lagoonTicks) {
            return {};
        }
        // Retreat down the shaft, press the switch, then swim through
        // the lower passage while the jets are disabled.
        if (tick < 2384) {
            return {-1};
        }
        if (tick < 2394) {
            return {};
        }
        if (tick < 2640) {
            return {1};
        }
        if (tick < 2665) {
            return {-1};
        }
        if (tick < 2720) {
            return {1};
        }
        if (tick < 3000) {
            return {1, false, (tick - 2720) % 22 < 4};
        }
        if (tick < 3265) {
            return {1};
        }
        if (tick < 3312) {
            return {1, false, (tick - 3265) % 17 < 4};
        }
        if (tick < 3340) {
            return {1};
        }
        if (tick < 3440) {
            return {1, false, (tick - 3340) % 33 < 4};
        }
        if (tick < 3640) {
            return {1, false, (tick - 3440) % 20 < 4};
        }
        if (tick < 3937) {
            return {1, false, (tick - 3640) % 33 < 4};
        }
        // Enter the ceiling pipe and jump across the beach to the flag.
        if (tick < 3970) {
            return {1, false, (tick - 3937) % 18 < 4, -1};
        }
        if (tick < 4196) {
            return {0, false, false, -1};
        }
        return {1, true, (tick >= 4212 && tick < 4238) || (tick >= 4253 && tick < 4293)};
    }
    static Controls lagoonRun(unsigned tick) {
        return tick < tower3RunTicks ? tower3Run(tick) : lagoon(tick - tower3RunTicks);
    }
    // World 3 Ghost House. Take the lower passage, press the timed
    // switch, reverse and land on the ledge below the stairs.
    static constexpr unsigned foyerTicks = 408, foyerRunTicks = lagoonRunTicks + foyerTicks;
    static Controls foyer(unsigned tick) {
        if (tick < 240) {
            return {tick < 200 ? 1 : -1, true, tick >= 184 && tick < 214};
        }
        if (tick < 256 || tick >= foyerTicks) {
            return {};
        }
        return {tick < 343 ? -1 : 1, true, tick >= 348 && tick < 378};
    }
    static Controls foyerRun(unsigned tick) {
        return tick < lagoonRunTicks ? lagoonRun(tick) : foyer(tick - lagoonRunTicks);
    }
    // Climb the timed staircase, slide down the far side after
    // expiry and jump the pit on the way to the first interior door.
    static constexpr unsigned stairsTicks = 1047, stairsRunTicks = lagoonRunTicks + stairsTicks;
    static Controls stairs(unsigned tick) {
        if (tick < foyerTicks) {
            return foyer(tick);
        }
        if (tick >= stairsTicks) {
            return {};
        }
        bool climb = tick >= 451 && tick < 451 + 8 * 33 && (tick - 451) % 33 < 10;
        return {1, true, tick < 438 || climb || (tick >= 875 && tick < 906) || (tick >= 953 && tick < 973)};
    }
    static Controls stairsRun(unsigned tick) {
        return tick < lagoonRunTicks ? lagoonRun(tick) : stairs(tick - lagoonRunTicks);
    }
    // Enter the first side room, hit the swinging block, catch its
    // mushroom, and take the return door back into the lower hall.
    static constexpr unsigned parlorTicks = 2080, parlorRunTicks = lagoonRunTicks + parlorTicks;
    static Controls parlor(unsigned tick) {
        if (tick < stairsTicks) {
            return stairs(tick);
        }
        if (tick < 1061 || (tick >= 1613 && tick < 1629)) {
            return {0, false, false, -1};
        }
        if (tick < 1397) {
            return {-1, true};
        }
        if (tick >= 1447 && tick < 1521) {
            return {1, true};
        }
        if (tick >= 1629 && tick < parlorTicks) {
            return {1, true};
        }
        return {0, false, tick >= 1420 && tick < 1445};
    }
    static Controls parlorRun(unsigned tick) {
        return tick < lagoonRunTicks ? lagoonRun(tick) : parlor(tick - lagoonRunTicks);
    }
    // Bounce off the two outside pumpkins, hold Jump through the
    // Star Coin, then cross back to break both and leave by the door.
    static constexpr unsigned pumpkinTicks = 3300, pumpkinRunTicks = lagoonRunTicks + pumpkinTicks;
    static Controls pumpkin(unsigned tick) {
        if (tick < parlorTicks) {
            return parlor(tick);
        }
        if (tick < 2305) {
            bool right = tick < 2095 || tick >= 2245;
            return {int(right), right, tick >= 2086 && tick < 2095};
        }
        if (tick < 2609) {
            return {0, false, false, -int(tick < 2390)};
        }
        if (tick < 2770) {
            return {1, true, tick >= 2617 && tick < 2732};
        }
        if (tick < 2950) {
            return {-1, true, tick >= 2803 && tick < 2893};
        }
        return {0, false, false, -int(tick < 3035)};
    }
    static Controls pumpkinRun(unsigned tick) {
        return tick < lagoonRunTicks ? lagoonRun(tick) : pumpkin(tick - lagoonRunTicks);
    }
    // Return to the floor switch, use the brick to board the lift,
    // then turn back across the upper stairs for the second Star Coin.
    static constexpr unsigned galleryTicks = 4300, galleryRunTicks = lagoonRunTicks + galleryTicks;
    static Controls gallery(unsigned tick) {
        if (tick < pumpkinTicks) {
            return pumpkin(tick);
        }
        unsigned t = tick - pumpkinTicks;
        if (t < 251) {
            return {-int(t < 5)};
        }
        if (t < 451) {
            bool left = t < 321 || t >= 366;
            return {-int(left), left, (t >= 313 && t < 319) || (t >= 407 && t < 439)};
        }
        if (t < 728) {
            bool right = t < 471 || t >= 508;
            bool climb = t >= 578 && (t - 578) % 31 < 10;
            return {int(right), right, (t >= 453 && t < 508) || (t >= 529 && t < 557) || climb};
        }
        return {-1, true, (t >= 764 && t < 802) || (t >= 819 && t < 857) || (t >= 866 && t < 885)};
    }
    static Controls galleryRun(unsigned tick) {
        return tick < lagoonRunTicks ? lagoonRun(tick) : gallery(tick - lagoonRunTicks);
    }
    static constexpr unsigned stairwellTicks = 5900, stairwellRunTicks = lagoonRunTicks + stairwellTicks;
    static Controls stairwell(unsigned tick) {
        if (tick < galleryTicks) {
            return gallery(tick);
        }
        unsigned t = tick - galleryTicks;
        if (t < 416) {
            return {1, true, t < 26 || (t >= 48 && t < 79) || (t >= 97 && t < 121) || (t >= 196 && t < 230)};
        }
        if (t < 545) {
            return {-1, true, t >= 492 && t < 497};
        }
        if (t < 620) {
            return {0, false, t < 560};
        }
        if (t < 654) {
            return {1, true, t >= 634 && t < 640};
        }
        if (t < 746) {
            return {-1, true, t >= 671 && t < 705};
        }
        if (t < 858) {
            return {1, true};
        }
        if (t < 1194) {
            bool climb = t >= 919 && t < 1164 && (t - 919) % 49 < 26;
            return {-1, true, (t >= 870 && t < 905) || climb};
        }
        if (t < 1237) {
            return {1, true};
        }
        return {0, false, false, t < 1296 ? -1 : 0};
    }
    static Controls stairwellRun(unsigned tick) {
        return tick < lagoonRunTicks ? lagoonRun(tick) : stairwell(tick - lagoonRunTicks);
    }
    // Jump the gap, land on the switch and climb until the top step.
    // Go through the normal exit and jump from both blocks to the pole.
    static constexpr unsigned hauntTicks = 7426, hauntRunTicks = lagoonRunTicks + hauntTicks;
    static Controls haunt(unsigned tick) {
        if (tick < stairwellTicks) {
            return stairwell(tick);
        }
        unsigned t = tick - stairwellTicks;
        if (t < 541) {
            bool climb = t >= 181 && t < 525 && (t - 181) % 43 < 26;
            return {1, true, (t >= 80 && t < 122) || (t >= 134 && t < 140) || climb};
        }
        if (t < 850) {
            return {0, false, false, -int(t < 595)};
        }
        return {1, true, (t >= 902 && t < 951) || (t >= 952 && t < 999) || (t >= 1000 && t < 1051)};
    }
    static Controls hauntRun(unsigned tick) {
        return tick < lagoonRunTicks ? lagoonRun(tick) : haunt(tick - lagoonRunTicks);
    }
    // World 3-Castle. Wait for the opening stroke, brake on the
    // ledge between the third and fourth skewers, then clear the pool.
    static constexpr unsigned skewerTicks = 960, skewerRunTicks = hauntRunTicks + skewerTicks;
    static Controls skewers(unsigned t) {
        if (t < 188) {
            return {};
        }
        int direction = t < 423 || t >= 671 ? 1 : t < 452 ? -1 : 0;
        bool jump = (t >= 215 && t < 223) || (t >= 298 && t < 313) || (t >= 417 && t < 437) || (t >= 695 && t < 719) ||
                    (t >= 787 && t < 794) || (t >= 880 && t < 910);
        return {direction, true, jump};
    }
    static Controls skewerRun(unsigned t) {
        return t < hauntRunTicks ? hauntRun(t) : skewers(t - hauntRunTicks);
    }
    // Carry running speed through the falling Whomps. Chain the
    // third jump to reach the high ledge beyond the last one.
    static constexpr unsigned whompsTicks = 1129, whompsRunTicks = hauntRunTicks + whompsTicks;
    static Controls whomps(unsigned t) {
        if (t < skewerTicks) {
            return skewers(t);
        }
        return {1, true, t < 967 || (t >= 1001 && t < 1031) || (t >= 1069 && t < 1099)};
    }
    static Controls whompsRun(unsigned t) {
        return t < hauntRunTicks ? hauntRun(t) : whomps(t - hauntRunTicks);
    }
    // Cross the one-way platforms, catch the rider-driven rope, then
    // release above the charging Whomp. Brake before the ceiling
    // skewers and run through the gap as they retract together.
    static constexpr unsigned castleGateTicks = 2085, castleGateRunTicks = hauntRunTicks + castleGateTicks;
    static Controls castleGate(unsigned t) {
        if (t < whompsTicks) {
            return whomps(t);
        }
        int direction = t >= 2051 ? 0 : t >= 2025 ? -1 : t >= 1700 ? 1 : t >= 1473 ? 0 : t >= 1434 ? -1 : 1;
        auto hold = [t](unsigned start, unsigned end) { return t >= start && t < end; };
        bool jump = hold(1183, 1207) || hold(1226, 1246) || hold(1280, 1305) || hold(1347, 1377) || hold(1424, 1432) ||
                    hold(1804, 1808) || hold(1853, 1856) || hold(1906, 1935);
        return {direction, true, jump};
    }
    static Controls castleGateRun(unsigned t) {
        return t < hauntRunTicks ? hauntRun(t) : castleGate(t - hauntRunTicks);
    }
    // Cross the water, stomp Cheepskipper three times, dodge two
    // SurfaceJumpers and follow the key to the exit.
    static constexpr unsigned skipperTicks = 5389, skipperRunTicks = hauntRunTicks + skipperTicks;
    static Controls skipper(unsigned t) {
        if (t < castleGateTicks) {
            return castleGate(t);
        }
        if (t == castleGateTicks) {
            return {0, false, false, -1};
        }
        auto hold = [t](unsigned start, unsigned end) { return t >= start && t < end; };
        bool jump = hold(2376, 2422) || hold(2436, 2455) || hold(2960, 2993) || hold(3932, 3965) || hold(4226, 4252) ||
                    hold(4372, 4400) || hold(4500, 4533);
        return {int(t < 2530 || t >= 4700), true, jump};
    }
    static Controls skipperRun(unsigned t) {
        return t < hauntRunTicks ? hauntRun(t) : skipper(t - hauntRunTicks);
    }

    // Cross the drifts and jump from the growing block to the ledge in 5-1.
    static constexpr unsigned snowTicks = 2073, snowRunTicks = skipperRunTicks + snowTicks;
    static Controls snow(unsigned t) {
        auto hold = [t](unsigned start, unsigned end) { return t >= start && t < end; };
        bool jump = hold(54, 70) || hold(145, 172) || hold(340, 355) || hold(408, 417) || hold(438, 444) ||
                    hold(516, 540) || hold(634, 661) || hold(771, 777) || hold(790, 814) || hold(895, 919) ||
                    hold(997, 1018) || hold(1064, 1088) || hold(1160, 1182) || hold(1217, 1235) || hold(1354, 1360) ||
                    hold(1413, 1431) || hold(1487, 1508) || hold(1551, 1578);
        return {1, true, jump};
    }
    static Controls snowRun(unsigned t) {
        return t < skipperRunTicks ? skipperRun(t) : snow(t - skipperRunTicks);
    }
    // Follow the normal route through 5-2. Wait for both sizes to
    // finish each pipe transfer before accelerating away from the exit.
    static constexpr unsigned frostTicks = 3095, frostRunTicks = snowRunTicks + frostTicks;
    static Controls frost(unsigned t) {
        auto hold = [t](unsigned first, unsigned end) { return t >= first && t < end; };
        if (hold(115, 344) || hold(2228, 2500)) {
            return {};
        }
        // Coast under the brick ledge and the beetle on the ice.
        if (hold(1886, 1938)) {
            return {0, true, false, 1};
        }
        bool jump = hold(559, 569) || hold(598, 613) || hold(659, 674) || hold(703, 708) || hold(806, 816) ||
                    hold(830, 840) || hold(885, 890) || hold(952, 962) || hold(1021, 1026) || hold(1125, 1130) ||
                    hold(1170, 1175) || hold(1335, 1345) || hold(1597, 1612) || hold(1698, 1718) || hold(1780, 1790) ||
                    hold(1975, 1990) || hold(2027, 2047) || hold(2077, 2102) || hold(2124, 2129) || hold(2199, 2220) ||
                    hold(2543, 2573) || hold(2578, 2598);
        return {1, true, jump, hold(2188, 2228) ? -1 : 0};
    }
    static Controls frostRun(unsigned t) {
        return t < snowRunTicks ? snowRun(t) : frost(t - snowRunTicks);
    }

    // Slide through the opening pack, jump for the first Star Coin
    // and duck under the ice before the Snailicorns. The standing
    // probes hit the tunnel roof earlier in Super form. Adjust the
    // final jumps for the speed carried out of the tunnel.
    static constexpr unsigned tower5Ticks = 6627, tower5RunTicks = frostRunTicks + tower5Ticks;
    static constexpr unsigned glideTicks = 2312, glideRunTicks = tower5RunTicks + 2329;
    static Controls iceHills(unsigned t, bool powered) {
        auto hold = [t](unsigned first, unsigned end) { return t >= first && t < end; };
        bool jump = hold(503, 528) || hold(620, 645) || hold(715, 775) || hold(776, 821) || hold(872, 882) ||
                    hold(930, 935) || hold(1004, 1034) || hold(1140, 1144) || hold(1170, 1188) || hold(1278, 1288) ||
                    hold(1369, 1377);
        jump |= powered ? hold(1411, 1421) || hold(1508, 1528) || hold(1626, 1651) || hold(1683, 1713)
                        : hold(1407, 1417) || hold(1492, 1497) || hold(1597, 1622) || hold(1680, 1710);
        // Release Run for one tick to kick the resting shell.
        bool run = t != (powered ? 1584u : 1524u);
        return {hold(1318, 1362) ? -1 : 1, run, jump, hold(94, 400) || hold(1049, 1128) ? 1 : 0};
    }
    static Controls glide(unsigned t) {
        return iceHills(t, false);
    }
    static Controls glideRun(unsigned t) {
        return t < tower5RunTicks ? tower5Run(t) : iceHills(t - tower5RunTicks, true);
    }
    static Controls tower5(unsigned tick) {
        static constexpr Run inputs[] = {
            // Ride the central lift, jumping across incoming iron balls.
            {427, 0},
            {9, 1, true},
            {3, 1},
            {324, 0},
            {25, 1, true},
            {24, 1},
            {293, 0},
            {25, 0, true},
            {387, 0},
            {36, 0, true},
            {187, 0},
            {25, 1, true},
            {9, 1},
            {221, 0},
            {25, 1, true},
            {24, 1},
            {132, 0},
            // Cross for the middle Star Coin as the lift passes it.
            {9, -1, true},
            {40, -1},
            {95, 0},
            {9, 1, true},
            {40, 1},
            {296, 0},
            {16, -1, true},
            {14, 0},
            {19, -1},
            {16, 0},
            {12, 1, true},
            {13, 0, true},
            {97, 0},
            {58, -1},
            // Use the narrow left platforms to get above the large ball.
            {130, 0},
            {25, 1, true},
            {75, 0},
            {27, -1, true},
            {5, 0},
            {16, 0, true},
            {359, 0},
            {25, 0, true},
            {55, 0},
            {25, -1, true},
            {14, -1},
            // Cross under the divider before the lift reaches it.
            {184, 0},
            {8, 1, true},
            {24, 1},
            {16, 1, true},
            {24, 0},
            {8, 1, true},
            {16, -1, true},
            {8, 1, true},
            {659, 0},
            {25, -1, true},
            {24, -1},
            {118, 0},
            {25, 1, true},
            {14, 1},
            // Wait for the top stop and jump back toward the arena door.
            {341, 0},
            {33, -1, true},
            {67, 0},
            {26, 0, true},
            {124, 0, false, -1},
            // Stomp the first approach and pound the second.
            {376, 0},
            {15, 0, true},
            {194, 0},
            {18, 0, true},
            {6, 0, false, 1},
            {608, 0},
        };
        return sprint<inputs>(tick);
    }
    static Controls tower5Run(unsigned tick) {
        return tick < frostRunTicks ? frostRun(tick) : tower5(tick - frostRunTicks);
    }
    // Double back to the lower timed door before the gallery closes.
    // Its outdoor view has the red flagpole.
    static constexpr unsigned shortcutTicks = 6512, shortcutRunTicks = lagoonRunTicks + shortcutTicks;
    static Controls shortcut(unsigned tick) {
        if (tick < galleryTicks + 819) {
            return stairwell(tick);
        }
        unsigned t = tick - galleryTicks;
        if (t < 1138) {
            bool climb = t >= 871 && t < 1006 && (t - 871) % 45 < 26;
            return {-1, true, (t >= 827 && t < 849) || climb || (t >= 1015 && t < 1053) || (t >= 1066 && t < 1101)};
        }
        if (t < 1154) {
            return {};
        }
        if (t < 1236) {
            return {1, true};
        }
        if (t < 1620) {
            return {0, false, false, -int(t < 1284)};
        }
        return {1, true, t >= 1750 && t < 1800};
    }
    static Controls shortcutRun(unsigned tick) {
        return tick < lagoonRunTicks ? lagoonRun(tick) : shortcut(tick - lagoonRunTicks);
    }
    static Controls skywayRun(unsigned tick) {
        return tick < coastRunTicks ? coastRun(tick) : skyway(tick - coastRunTicks);
    }
    static Controls treetopsRun(unsigned tick) {
        return tick < coastRunTicks ? coastRun(tick) : treetops(tick - coastRunTicks);
    }
    // Hit a submerged brick, then keep swimming until Cheep Chomp
    // catches the player. Inputs during the grab should have no effect.
    static constexpr unsigned chompTicks = 3501;
    static Controls chomp(unsigned tick) {
        if (tick < jetsTicks) {
            return jets(tick);
        }
        bool stroke = tick >= 3001 && (tick < 3041 ? (tick - 3001) % 20 < 9 : (tick - 3041) % 38 < 13);
        return {1, false, stroke};
    }
    // Extend the last stroke pattern through a fish hit, then wait
    // for the native checkpoint retry in the same room.
    static constexpr unsigned swimHitTicks = 3142;
    static Controls swimHit(unsigned tick) {
        if (tick < jetsTicks) {
            return jets(tick);
        }
        return tick <= 3032 ? Controls{1, false, (tick - 2560) % 36 < 13} : Controls{};
    }
    // World 5 Ghost House. Both starts use the original entrance.
    // The taller player needs different timing under the stairwell bricks.
    static constexpr unsigned manorTicks = 4945, manorRunTicks = glideRunTicks + 4944;
    static Controls manorClimb(unsigned t, bool powered) {
        // Jump the first patrol and wait for a two-row opening.
        static constexpr Run entry[] = {
            {24, 1}, {60, 1, true}, {76, 1},  {24, -1}, {12, 0, true}, {24, -1},      {36, -1, true},
            {12, 0}, {12, 0, true}, {24, -1}, {36, 1},  {84, 1, true}, {96, 0, true},
        };
        if (t < 520) {
            return sprint<entry>(t);
        }
        static constexpr Run small[] = {
            {12, -1},
            {24, 1},
            {12, -1},
            {24, 1, true},
            {12, 1},
            {12, -1, true},
            {12, 1},
            {24, -1, true},
            {12, -1},
            {12, 0, true},
            {36, -1},
            {48, 1, true},
            {24, 0, true},
            {12, -1, true},
            {60, 1},
            {36, 1, true},
            {36, -1, true},
            {12, 1, true},
            {12, 0, true},
            {24, -1},
            // Cross the broken wall and climb back to the right.
            {36, -1, true},
            {12, -1},
            {24, -1, true},
            {24, 1},
            {36, 0, true},
            {12, 0},
            {12, 1, true},
            {24, 1},
            {12, -1, true},
            {24, 1, true},
            {12, 0},
            {24, 1, true},
            {12, 1},
            {12, 1, true},
            {36, -1, true},
            {12, 0},
            {12, -1},
            {12, 0},
            {12, -1},
            {12, 1, true},
            {12, 1},
            {12, -1, true},
            {12, 0},
            {12, -1, true},
            {12, 0},
            {36, 1, true},
            {60, 0, true},
            // Switch sides between the two ledges below the lift.
            {24, 0},
            {48, -1, true},
            {12, 1},
            {48, 1, true},
            {36, -1, true},
            {24, 1, true},
            {12, -1},
            {60, 0, true},
            {12, 0},
        };
        static constexpr Run super[] = {
            {24, -1},
            {36, 1},
            {24, 1, true},
            {12, 0},
            {24, -1, true},
            {24, 0, true},
            {12, -1},
            {36, -1, true},
            {12, -1},
            {48, 1, true},
            {12, 0, true},
            {96, 1, true},
            {24, -1, true},
            {36, 1},
            {36, -1},
            // Cross the broken wall and climb back to the right.
            {12, 0, true},
            {36, -1, true},
            {12, -1},
            {12, -1, true},
            {72, 0},
            {12, -1},
            {12, 0},
            {24, 1},
            {12, -1, true},
            {60, 1, true},
            {12, 1},
            {24, 1, true},
            {36, 0, true},
            {12, -1},
            {12, 0, true},
            {12, 1},
            {12, -1},
            {24, -1, true},
            {12, -1},
            {48, 1, true},
            {12, 0},
            {12, -1, true},
            {12, -1},
            {24, 1, true},
            // Switch sides between the two ledges below the lift.
            {24, -1},
            {36, 0, true},
            {12, -1, true},
            {12, -1},
            {24, 1},
            {48, 1, true},
            {12, 0, true},
            {12, -1},
            {36, 0},
            {12, -1, true},
            {24, 0},
            {12, 1},
            {6, -1},
            {6, 0},
        };
        if (t < 1780) {
            return powered ? sprint<super>(t - 520) : sprint<small>(t - 520);
        }
        // Keep facing the Boo through the drop.
        static constexpr Run lift[] = {
            {1780, 0},
            {12, 1},
            // Jump around the overhang and face away to draw the Boo up.
            {60, -1, true},
            {12, -1},
            {16, 1},
            {160, 0},
            {70, -1, true},
            {250, 0, false, -1},
            // Outside, scale the steps before jumping onto the pole.
            {97, 1},
            {48, 1, true},
            {12, 1},
            {24, 0, true},
            {12, 1},
            {48, 1, true},
            {24, -1, true},
            {12, 1, true},
            {3, 1},
            {525, 1, true},
        };
        return sprint<lift>(t - 1780);
    }
    static Controls manor(unsigned t) {
        return manorClimb(t, false);
    }
    static Controls manorRun(unsigned t) {
        return t < glideRunTicks ? glideRun(t) : manorClimb(t - glideRunTicks, true);
    }
    // World 5-4. One input stream works from both the direct small
    // start and the Super transition from the house. The linked timer
    // finishes converting one tick earlier.
    static constexpr unsigned capsTicks = 8848, capsRunTicks = manorRunTicks + capsTicks - 1;
    static Controls caps(unsigned t) {
        static constexpr Run ride[] = {
            {40, 1},
            {20, 1, true},
            {300, 0},
            {320, 1},
            {60, 1, true},
            {20, -1},
            {80, 1, true},
            {230, 0},
            // Clear the second targeted shot before it reaches the cap.
            {30, 1, true},
            {220, 0},
            {60, 1, true},
            {330, 0},
            {80, 1, true},
            {40, -1},
            {260, 0},
            {50, 1, true},
            {130, 0},
            {40, 1, true},
            {230, 0},
            {50, 1, true},
            {380, 0},
            // Enter the last firing zone and bounce off the shot.
            {60, 1},
            {10, 1, true},
            {40, -1, true},
            {23, 0},
            {2, 0, false, 0, false},
            {275, 0},
            {90, 1, true},
            {30, -1, true},
            {260, 0, true},
            {60, 1, true},
            // Pass under the low ceiling and cross the checkpoint.
            {380, 1},
            {80, 1, true},
            {280, -1, true},
            {240, 1, true},
            {100, 0, true},
            {40, 1},
            {460, 0, true},
            {540, 1},
            {100, 1, true},
            {160, 0},
            {60, 1},
            {340, 0},
            // Jump through the last Star Coin and climb to the flag.
            {100, 1, true},
            {380, 0},
            {40, 1, true},
            {20, 0},
            {100, 0, true},
            {40, 1},
            {240, 0, true},
            {40, 1},
            {20, -1, true},
            {520, 0, true},
            {60, 1},
            {20, -1, true},
            {140, 0},
            {40, 1},
            {20, 1, true},
            {20, 1},
        };
        return t < 8400 ? sprint<ride>(t) : Controls{0, true};
    }
    static Controls capsRun(unsigned t) {
        return t < manorRunTicks ? manorRun(t) : caps(t - manorRunTicks);
    }
    static constexpr unsigned peteyTicks = 5890, peteyRunTicks = capsRunTicks + peteyTicks + 18;
    static Controls petey(unsigned t);
    static Controls peteyRun(unsigned t);
    // World 6-1. The linked run retains Super form, so it needs
    // different wall-jump inputs and reaches the pole 16 ticks earlier.
    static constexpr unsigned cliffTicks = 2302, cliffRunTicks = peteyRunTicks + 2286;
    static Controls cliff(unsigned t) {
        static constexpr Run path[] = {
            {10, 1},        {50, 1, true}, {50, 1},        {60, 1, true},  {10, 0},       {20, 1, true},  {40, 1},
            {90, 1, true},  {10, 1},       {70, 1, true},  {10, 1},        {10, 1, true}, {20, 1},        {20, -1},
            {20, 0, true},  {190, 1},      {20, 1, true},  {6, -1},        {18, 1},       {18, 1, true},  {12, -1},
            {18, 1, true},  {12, 1},       {24, 1, true},  {6, -1},        {12, 1, true}, {12, 1},        {12, 1, true},
            {46, 1},        {8, 1, true},  {48, 1},        {112, 1, true}, {8, 0},        {24, 1, true},  {16, -1},
            {16, -1, true}, {16, 1, true}, {8, 1},         {8, 1, true},   {48, 1},       {104, 1, true}, {25, 1},
            {5, 1, true},   {20, 0},       {35, -1},       {30, 1},        {24, 0, true}, {6, -1},        {36, 1, true},
            {6, 1},         {6, 1, true},  {24, 1},        {12, 1, true},  {24, 1},       {72, 1, true},  {6, 1},
            {12, 1, true},  {24, 1},       {132, 1, true}, {6, 1},         {12, 1, true}, {30, 1}};
        return sprint<path>(t);
    }
    static Controls cliffRun(unsigned t) {
        static constexpr Run path[] = {
            {30, 1},       {20, 1, true}, {60, 1},        {60, 1, true},  {10, 0},        {10, 1, true}, {50, 1},
            {90, 1, true}, {10, 1},       {70, 1, true},  {10, 0},        {20, 1, true},  {30, 0},       {190, 1, true},
            {10, 0},       {30, 0, true}, {6, -1},        {18, -1, true}, {18, 1},        {30, 1, true}, {12, -1},
            {6, 1, true},  {18, 1},       {24, -1, true}, {6, -1},        {82, 1, true},  {8, 0},        {128, 1, true},
            {8, 0},        {8, 0, true},  {8, 1},         {32, 1, true},  {8, 1},         {8, 1, true},  {64, 1},
            {88, 1, true}, {25, 1},       {5, 1, true},   {5, 0},         {10, 1, true},  {40, -1},      {30, 1},
            {30, 0, true}, {6, -1},       {30, 1, true},  {6, 1},         {84, 1, true},  {72, 1},       {18, 1, true},
            {42, 1},       {6, -1, true}, {6, 1, true},   {18, 1},        {108, 1, true}, {6, 1},        {12, 1, true}};
        return t < peteyRunTicks ? peteyRun(t) : sprint<path>(t - peteyRunTicks);
    }
    // World 6-2. The two approaches to the angled launcher differ
    // because the linked run arrives in Super form.
    static constexpr unsigned tideTicks = 4641, tideRunTicks = cliffRunTicks + 4667;
    static Controls tide(unsigned t) {
        static constexpr Run path[] = {
            {88, 1},        {8, 1, true},   {24, 1},          {16, 1, true}, {40, 1},       {64, 1, true},
            {8, -1},        {56, 1, true},  {8, 1},           {64, 1, true}, {8, 1},        {8, 1, true},
            {288, 1},       {40, 1, true},  {10, 1},          {80, 1, true}, {10, 1},       {140, 1, true},
            {30, 0},        {10, 1, true},  {10, 1},          {90, 1, true}, {30, 0},       {10, 1, true},
            {10, 1},        {50, 1, true},  {20, 1},          {30, 1, true}, {10, 0, true}, {10, 1},
            {40, 1, true},  {10, 1},        {66, 1, true},    {6, 1},        {60, 1, true}, {42, -1},
            {12, 0, true},  {6, 1},         {18, 1, true},    {12, 0, true}, {18, 1},       {12, 1, true},
            {24, 1},        {6, 1, true},   {6, 1},           {6, 1, true},  {6, 1},        {6, 1, true},
            {6, 1},         {12, 1, true},  {6, 1},           {18, 1, true}, {6, 1},        {42, 1, true},
            {24, -1},       {6, 1, true},   {6, 1},           {12, 1, true}, {6, 0},        {24, 1},
            {6, 1, true},   {18, 1},        {6, 1, false, 1}, {216, 1},      {8, -1},       {8, 0},
            {32, 1},        {8, 1, true},   {24, 1},          {8, 1, true},  {48, 1},       {8, 1, true},
            {8, 1},         {32, 1, true},  {5, -1},          {30, 1, true}, {15, -1},      {10, 1, true},
            {10, 1},        {15, -1, true}, {10, 1},          {10, -1},      {5, 1, true},  {15, 1},
            {15, -1, true}, {5, 1},         {5, 0, true},     {5, -1},       {10, 1, true}, {4, 1},
            {4, 1, true},   {12, -1},       {8, 0},           {4, -1},       {28, 1, true}, {16, -1},
            {80, 1},        {16, 1, true},  {8, 1},           {16, 1, true}, {8, 1},        {24, 1, true},
            {8, 1},         {16, 1, true},  {8, 1},           {16, 1, true}, {8, 1},        {8, 1, true},
            {8, 1},         {48, 1, true},  {8, 1},           {8, 0, true},  {32, 1},       {144, 1, true},
            {8, 1},         {40, 1, true},  {8, 1},           {8, 1, true},  {8, 1},        {8, -1},
            {16, 1, true},  {40, 1},        {208, 1, true},   {48, -1},      {64, 1},       {88, 1, true},
            {8, 1},         {8, 1, true},   {8, 1},           {56, 1, true}, {8, 1},        {64, 1, true},
            {8, 0},         {40, 1, true},  {8, 1},           {56, 1, true}, {313, 1},      {16, 1, true},
            {24, 1},        {8, 1, true},   {56, 1},          {40, 1, true}};
        return sprint<path>(t);
    }
    static Controls tideRun(unsigned t) {
        static constexpr Run path[] = {
            {96, 1},          {88, 1, true},  {8, 1},        {24, 1, true},  {40, 1},        {64, 1, true},
            {8, 0},           {72, 1, true},  {8, 1},        {16, 1, true},  {326, 1},       {100, 1, true},
            {10, 1},          {120, 1, true}, {10, 1},       {70, 1, true},  {10, 0},        {10, 1, true},
            {10, -1},         {10, 1, true},  {10, 1},       {30, 1, true},  {10, 1},        {60, 1, true},
            {10, 1},          {60, 1, true},  {10, 1},       {80, 1, true},  {16, -1},       {8, 0},
            {64, 1, true},    {24, -1},       {8, 1, true},  {8, -1},        {16, -1, true}, {8, 1},
            {16, -1, true},   {32, 0},        {8, -1, true}, {48, 0},        {8, -1, true},  {8, 1},
            {8, 1, true},     {8, 1},         {8, 1, true},  {8, -1},        {8, 0, true},   {8, 0},
            {8, 0, true},     {8, 1},         {48, 1, true}, {8, 1},         {8, 1, true},   {16, 1},
            {8, 1, false, 1}, {216, 1},       {8, -1},       {8, 0},         {32, 1},        {8, 1, true},
            {24, 1},          {8, 1, true},   {40, 1},       {16, 1, true},  {8, 1},         {32, 1, true},
            {5, 1},           {25, 1, true},  {5, -1},       {15, 1, true},  {10, 1},        {15, -1, true},
            {10, 1},          {10, -1},       {10, 1, true}, {4, 1},         {4, 1, true},   {16, -1, true},
            {8, 0},           {20, 1, true},  {8, 1},        {16, -1, true}, {24, 0},        {40, 1},
            {16, 1, true},    {8, 1},         {8, 1, true},  {8, 1},         {16, 1, true},  {8, 1},
            {16, 1, true},    {8, 1},         {40, 1, true}, {8, 1},         {8, 1, true},   {32, 1},
            {56, 1, true},    {6, -1, true},  {6, 0, true},  {54, -1},       {6, 1},         {24, 0},
            {8, 0, true},     {88, 1},        {24, 1, true}, {16, -1, true}, {32, 0, true},  {8, 1},
            {24, 1, true},    {8, 1},         {8, 1, true},  {16, 0, true},  {8, -1},        {64, 1, true},
            {8, 1},           {196, 1, true}, {60, -1},      {72, 1},        {88, 1, true},  {8, 1},
            {8, -1, true},    {8, 1},         {24, 1, true}, {8, 1},         {8, 1, true},   {24, 1},
            {64, 1, true},    {8, 0},         {48, 1, true}, {8, 1},         {56, 1, true},  {289, 1},
            {16, 0, true},    {24, 1},        {72, 1, true}, {8, 1},         {48, 1, true}};
        return t < cliffRunTicks ? cliffRun(t) : sprint<path>(t - cliffRunTicks);
    }
    // World 6, first tower. Small and Super use different lines between
    // the pillars, then share the three-stomp fight on the tilting deck.
    static constexpr unsigned tower6Ticks = 4097, tower6RunTicks = tideRunTicks + 4535;
    static Controls tiltFight(unsigned t) {
        static constexpr Run path[] = {{391, 0},     {40, 1, true},  {5, -1},       {5, 1, true},  {20, 1},
                                       {6, 0, true}, {30, -1},       {12, 0, true}, {30, 0},       {12, 0, true},
                                       {30, 1},      {12, -1, true}, {6, 0},        {60, 1},       {12, 0, true},
                                       {30, -1},     {12, 1, true},  {30, 0},       {12, 0, true}, {6, -1},
                                       {24, 0},      {6, 1, true},   {18, -1}};
        return sprint<path>(t);
    }
    static Controls tower6(unsigned t) {
        static constexpr Run path[] = {{6, 1},
                                       {18, 0, true},
                                       {30, 1},
                                       {36, 0, true},
                                       {12, 1},
                                       {12, 1, true},
                                       {12, 1},
                                       {6, 1, true},
                                       {18, 1},
                                       {6, 0},
                                       {24, 1, true},
                                       {12, 0, true},
                                       {12, -1},
                                       {42, -1, true},
                                       {6, 0},
                                       {24, 1, true},
                                       {8, 0},
                                       {16, 1},
                                       {4, 0, true},
                                       {36, 1, true},
                                       {4, 1},
                                       {41, 1, true},
                                       {35, -1, true},
                                       {30, 1, true},
                                       {15, -1, true},
                                       {5, 0, true},
                                       {15, -1},
                                       {50, -1, true},
                                       {5, -1},
                                       {10, 1, true},
                                       {25, 0},
                                       {30, -1, true},
                                       {20, 1},
                                       {20, 0, true},
                                       {15, -1, true},
                                       {5, 0},
                                       {30, -1, true},
                                       {5, -1},
                                       {40, 1, true},
                                       {5, -1},
                                       {15, -1, true},
                                       {20, -1},
                                       {35, 1, true},
                                       {15, 0},
                                       {5, 1, true},
                                       {30, 1},
                                       {35, 1, true},
                                       {5, 1},
                                       {15, -1, true},
                                       {70, 1},
                                       {15, 1, true},
                                       {20, 1},
                                       {40, 1, true},
                                       {5, 0},
                                       {42, -1, true},
                                       {4, -1},
                                       {32, 1, true},
                                       {12, -1},
                                       {40, -1, true},
                                       {24, 1, true},
                                       {16, -1},
                                       {24, 0, true},
                                       {24, -1},
                                       {40, 1, true},
                                       {8, -1},
                                       {24, 0, true},
                                       {20, 1},
                                       {20, -1, true},
                                       {20, -1},
                                       {32, 1, true},
                                       {12, -1},
                                       {76, 0, true},
                                       {24, 1},
                                       {28, 0, true},
                                       {4, 1},
                                       {12, 1, true},
                                       {8, 1},
                                       {12, 0},
                                       {20, 1, true},
                                       {16, -1, true},
                                       {16, 1, true},
                                       {4, 1},
                                       {28, 1, true},
                                       {4, 1},
                                       {32, -1, true},
                                       {4, 1},
                                       {12, 1, true},
                                       {15, 1, true, -1},
                                       {5, 1, false, -1},
                                       {5, 1, true, -1},
                                       {5, 1, false, -1},
                                       {5, 0, false, -1},
                                       {20, -1, false, -1},
                                       {5, -1, true, -1},
                                       {35, 0, false, -1},
                                       {171, 0},
                                       {20, 1, true},
                                       {30, 0},
                                       {20, 0, true},
                                       {10, -1},
                                       {25, 1},
                                       {35, -1, true},
                                       {5, -1},
                                       {40, 0, true},
                                       {10, 1},
                                       {30, 1, true},
                                       {5, 1},
                                       {20, 1, true},
                                       {20, -1, true},
                                       {5, 0},
                                       {20, -1, true},
                                       {10, -1},
                                       {15, -1, true},
                                       {24, 1, false, -1},
                                       {32, 1, true, -1},
                                       {4, 1, false, -1},
                                       {4, 1, true, -1},
                                       {20, 1, false, -1},
                                       {4, 0, false, -1},
                                       {154, 0},
                                       {10, -1, false, -1},
                                       {15, 0, true, -1},
                                       {15, -1, false, -1},
                                       {15, 0, false, -1},
                                       {10, -1, true, -1},
                                       {25, -1, false, -1},
                                       {5, 0, false, -1}};
        return t < 2687 ? sprint<path>(t) : tiltFight(t - 2687);
    }
    static Controls tower6Run(unsigned t) {
        if (t < tideRunTicks) {
            return tideRun(t);
        }
        t -= tideRunTicks;
        static constexpr Run path[] = {{12, 1},
                                       {36, 0, true},
                                       {12, -1},
                                       {36, 0, true},
                                       {6, -1},
                                       {36, 1, true},
                                       {6, 1},
                                       {24, 1, true},
                                       {18, 0},
                                       {36, -1, true},
                                       {6, 1},
                                       {30, -1, true},
                                       {6, -1},
                                       {42, -1, true},
                                       {6, -1},
                                       {200, 1, true},
                                       {4, 1},
                                       {52, 1, true},
                                       {4, 1},
                                       {16, 1, true},
                                       {12, -1},
                                       {8, -1, true},
                                       {20, -1},
                                       {30, 1},
                                       {20, -1},
                                       {85, 0},
                                       {25, -1},
                                       {39, -1, true},
                                       {4, -1},
                                       {4, -1, true},
                                       {28, -1},
                                       {20, 1, true},
                                       {12, -1},
                                       {16, 1, true},
                                       {8, 1},
                                       {24, 1, true},
                                       {12, 0},
                                       {36, 1, true},
                                       {8, 0},
                                       {16, 0, true},
                                       {24, 0},
                                       {40, 1},
                                       {52, -1},
                                       {56, 1},
                                       {80, -1},
                                       {8, 1, true},
                                       {68, 1},
                                       {32, 1, true},
                                       {5, 1},
                                       {15, -1, true},
                                       {10, 1},
                                       {10, 1, true},
                                       {30, 1},
                                       {35, 1, true},
                                       {20, -1},
                                       {25, -1, true},
                                       {90, 0},
                                       {40, -1, true},
                                       {5, -1},
                                       {45, 1, true},
                                       {5, 1},
                                       {10, -1, true},
                                       {30, 1, true},
                                       {5, 0},
                                       {30, 0, true},
                                       {5, 1},
                                       {5, 1, true},
                                       {20, 1},
                                       {44, 1, true},
                                       {4, 1},
                                       {28, 0, true},
                                       {4, 1},
                                       {12, 1, true},
                                       {32, 1},
                                       {32, 0, true},
                                       {20, 1},
                                       {36, 0, true},
                                       {20, -1},
                                       {40, 1, true},
                                       {4, 1},
                                       {8, 1, true},
                                       {12, 1},
                                       {36, 1, true},
                                       {4, 1},
                                       {24, 0, true},
                                       {30, -1, false, -1},
                                       {10, -1, true, -1},
                                       {30, -1, false, -1},
                                       {35, -1, true, -1},
                                       {5, 0, false, -1},
                                       {156, 0},
                                       {48, 1, true},
                                       {6, 1},
                                       {12, 0, true},
                                       {42, 0},
                                       {30, -1},
                                       {20, -1, false, -1},
                                       {28, 0, true, -1},
                                       {20, 1, false, -1},
                                       {28, 1, true, -1},
                                       {4, 1, false, -1},
                                       {24, 1, true, -1},
                                       {12, -1, true, -1},
                                       {4, -1, false, -1},
                                       {40, -1, true, -1},
                                       {4, -1, false, -1},
                                       {24, 1, true, -1},
                                       {24, -1, false, -1},
                                       {40, 1, true, -1},
                                       {4, 1, false, -1},
                                       {4, 1, true, -1},
                                       {16, 1, false, -1},
                                       {8, 0, false, -1},
                                       {154, 0},
                                       {8, 1, false, -1},
                                       {8, 0, false, -1},
                                       {12, -1, true, -1},
                                       {28, -1, false, -1},
                                       {12, 0, true, -1},
                                       {20, -1, false, -1},
                                       {4, 0, false, -1}};
        return t < 3129 ? sprint<path>(t) : tiltFight(t - 3129);
    }
    // World 6-3. Both paths cross the two poison chambers. Small
    // takes the Star Coin detour through the middle group of pipes.
    static constexpr unsigned forestTicks = 4141, forestRunTicks = tower6RunTicks + 3647;
    static Controls forest(unsigned t) {
        static constexpr Run path[] = {{30, 1},
                                       {20, 1, true},
                                       {10, 1},
                                       {10, 0},
                                       {10, -1},
                                       {10, -1, true},
                                       {10, 0, true},
                                       {70, 1, true},
                                       {10, 1},
                                       {50, 1, true},
                                       {10, 1},
                                       {40, -1, true},
                                       {40, 0, true},
                                       {10, 1, false, 1},
                                       {250, 0},
                                       {40, 1},
                                       {60, 1, true},
                                       {10, 1},
                                       {80, 1, true},
                                       {10, 1},
                                       {90, 1, true},
                                       {10, 0},
                                       {50, 1, true},
                                       {10, -1},
                                       {10, 1, true},
                                       {10, -1, false, -1},
                                       {230, 0},
                                       {90, 1},
                                       {10, 1, true},
                                       {10, 1},
                                       {20, 1, false, 1},
                                       {240, 0},
                                       {40, -1},
                                       {10, 1},
                                       {10, 0, true},
                                       {20, 1},
                                       {10, 0, true, -1},
                                       {240, 0},
                                       {20, 1},
                                       {40, 1, true},
                                       {10, 0, true},
                                       {10, -1, true},
                                       {10, 1},
                                       {20, 0},
                                       {10, 1, false, 1},
                                       {250, 0},
                                       {50, 1},
                                       {10, 0, true},
                                       {90, 1},
                                       {20, -1, true},
                                       {10, -1},
                                       {30, 0},
                                       {50, 1},
                                       {70, 1, true},
                                       {20, -1},
                                       {60, 1},
                                       {10, 0, true},
                                       {10, 1},
                                       {20, 0},
                                       {10, 0, true},
                                       {10, 1},
                                       {10, 1, true, -1},
                                       {250, 0},
                                       {140, 1, true},
                                       {10, 1},
                                       {50, 1, true},
                                       {10, 1},
                                       {70, 1, true},
                                       {10, 1},
                                       {50, 1, true},
                                       {10, 1},
                                       {92, 1, true},
                                       {6, 0},
                                       {12, 0, true},
                                       {54, 1},
                                       {12, 1, true},
                                       {24, 1},
                                       {30, 1, true},
                                       {6, 1},
                                       {6, 1, true},
                                       {72, 1},
                                       {6, -1},
                                       {36, 1, true}};
        return sprint<path>(t);
    }
    static Controls forestRun(unsigned t) {
        if (t < tower6RunTicks) {
            return tower6Run(t);
        }
        static constexpr Run path[] = {{30, 1},
                                       {20, 1, true},
                                       {20, 0},
                                       {10, -1},
                                       {10, 0, true},
                                       {50, 1, true},
                                       {30, 0},
                                       {20, 0, true},
                                       {30, 1},
                                       {10, 1, true},
                                       {40, 1},
                                       {30, 1, true},
                                       {20, -1, false, 1},
                                       {290, 0},
                                       {40, 1},
                                       {70, 1, true},
                                       {10, 1},
                                       {80, 1, true},
                                       {10, 1},
                                       {20, 1, true},
                                       {90, 1},
                                       {10, 1, true},
                                       {30, 1},
                                       {10, 1, true},
                                       {10, 1, true, -1},
                                       {290, 0},
                                       {20, 1, true},
                                       {30, 0},
                                       {50, 1, true},
                                       {10, -1},
                                       {10, 1, true},
                                       {40, 1},
                                       {10, -1, true},
                                       {10, -1, false, 1},
                                       {260, 0},
                                       {50, 1},
                                       {40, 1, true},
                                       {10, 0},
                                       {30, 0, true},
                                       {60, 1},
                                       {10, 1, true},
                                       {10, -1},
                                       {30, 1},
                                       {50, 1, true},
                                       {10, 0},
                                       {80, 1},
                                       {40, 1, true},
                                       {20, -1, true},
                                       {20, -1, true, -1},
                                       {10, 1, false, -1},
                                       {20, -1, true, -1},
                                       {280, 0},
                                       {140, 1, true},
                                       {10, 1},
                                       {50, 1, true},
                                       {10, 1},
                                       {70, 1, true},
                                       {10, 0},
                                       {20, 0, true},
                                       {40, 1},
                                       {60, 1, true},
                                       {10, 1},
                                       {90, 1, true},
                                       {10, 1},
                                       {20, 1, true},
                                       {10, 1},
                                       {30, 1, true},
                                       {10, 0},
                                       {100, 1, true},
                                       {10, 1},
                                       {10, 1, true}};
        return sprint<path>(t - tower6RunTicks);
    }
    // World 6-4. Cross the firebars, climb past the red switch
    // and take the ceiling pipe to the flagpole.
    static constexpr unsigned firebarsTicks = 5572, firebarsRunTicks = forestRunTicks + 4706;
    static Controls firebars(unsigned t) {
        static constexpr Run path[] = {{20, 1},
                                       {100, 1, true},
                                       {10, 0},
                                       {50, 1, true},
                                       {20, -1},
                                       {10, 1, true},
                                       {10, 1},
                                       {80, 1, true},
                                       {10, 1},
                                       {10, 1, true},
                                       {360, 1},
                                       {392, 1, true},
                                       {6, 1},
                                       {30, 1, true},
                                       {42, -1},
                                       {42, 0, true},
                                       {80, 1},
                                       {8, 0, true},
                                       {64, 1},
                                       {16, 0},
                                       {24, 1, true},
                                       {36, -1},
                                       {12, 1, true},
                                       {28, 0, true},
                                       {12, -1},
                                       {28, 1, true},
                                       {16, -1},
                                       {94, 1, true},
                                       {6, 1},
                                       {6, 1, true},
                                       {114, -1},
                                       {48, -1, true},
                                       {6, 1},
                                       {35, -1, true},
                                       {5, 0},
                                       {15, 1, true},
                                       {106, 1},
                                       {7, 0, true},
                                       {21, 1},
                                       {56, 0},
                                       {42, 1},
                                       {90, 0, true},
                                       {15, -1},
                                       {24, 1, true},
                                       {6, 1},
                                       {6, 1, true},
                                       {12, 1},
                                       {60, 1, true},
                                       {12, -1},
                                       {6, 1, true},
                                       {42, 1},
                                       {12, -1, true},
                                       {18, 1},
                                       {18, -1},
                                       {24, 1, true},
                                       {6, 1},
                                       {12, 1, true},
                                       {48, 1},
                                       {120, 1, true},
                                       {382, 1},
                                       {16, 1, true},
                                       {24, 1},
                                       {56, 1, true},
                                       {8, 0},
                                       {64, 1, true},
                                       {8, -1, true},
                                       {16, 1, false, -1},
                                       {20, 1, true},
                                       {12, 0},
                                       {15, 1},
                                       {40, 1, true},
                                       {5, 1},
                                       {5, 1, true},
                                       {35, -1},
                                       {30, 0, true},
                                       {10, 1},
                                       {35, -1, true},
                                       {25, 1},
                                       {45, 1, true},
                                       {5, 1},
                                       {110, 1, true},
                                       {261, 1},
                                       {7, 1, true},
                                       {56, 1},
                                       {14, 1, false, -1},
                                       {70, 1},
                                       {77, 1, true},
                                       {7, 1},
                                       {42, 1, true},
                                       {28, 0, false, -1},
                                       {14, -1, true},
                                       {10, 0},
                                       {112, -1},
                                       {14, 0, true},
                                       {203, -1},
                                       {257, -1},
                                       {5, -1, true},
                                       {5, 1, true, -1},
                                       {341, 1},
                                       {45, 1, true}};
        return sprint<path>(t);
    }
    static Controls firebarsRun(unsigned t) {
        if (t < forestRunTicks) {
            return forestRun(t);
        }
        static constexpr Run path[] = {{42, 1},
                                       {84, 1, true},
                                       {6, 0},
                                       {36, 1, true},
                                       {30, 0},
                                       {42, 1, true},
                                       {6, 1},
                                       {10, 1, true},
                                       {10, 1},
                                       {10, 1, true},
                                       {30, 1},
                                       {35, 0, true},
                                       {5, 1, true},
                                       {4, -1},
                                       {30, 1},
                                       {10, 1, true},
                                       {410, 1},
                                       {390, 1, true},
                                       {10, 1},
                                       {12, 1, true},
                                       {134, 0},
                                       {64, 1},
                                       {8, 1, true},
                                       {88, 1},
                                       {64, 1, true},
                                       {32, -1},
                                       {24, 1},
                                       {40, 1, true},
                                       {8, -1},
                                       {32, 1, true},
                                       {4, -1},
                                       {60, 1},
                                       {24, 1, true},
                                       {30, -1},
                                       {11, -1, true},
                                       {20, 1},
                                       {72, -1, true},
                                       {6, 0},
                                       {6, -1},
                                       {24, -1, true},
                                       {18, 1},
                                       {24, -1, true},
                                       {6, 0},
                                       {6, -1},
                                       {6, 1, true},
                                       {66, 1},
                                       {12, 1, true},
                                       {18, 1},
                                       {12, 0},
                                       {36, -1, true},
                                       {23, 0},
                                       {6, -1},
                                       {240, 1},
                                       {72, 1, true},
                                       {6, 1},
                                       {18, 1, true},
                                       {18, 1},
                                       {24, 1, true},
                                       {12, -1},
                                       {40, 1, true},
                                       {4, -1},
                                       {44, 0, true},
                                       {4, -1},
                                       {40, 1, true},
                                       {4, 1},
                                       {8, 1, true},
                                       {12, 1},
                                       {12, -1, true},
                                       {12, 0},
                                       {44, 0, true},
                                       {4, 1},
                                       {8, 0, true},
                                       {32, 1, true},
                                       {45, -1, true},
                                       {30, 1},
                                       {120, 1, true},
                                       {382, 1},
                                       {16, 1, true},
                                       {24, 1},
                                       {56, 1, true},
                                       {8, 0},
                                       {200, 1, true},
                                       {8, -1, false, -1},
                                       {8, 0},
                                       {50, 1},
                                       {20, 1, true},
                                       {70, 1},
                                       {5, 1, true},
                                       {5, 1, false, -1},
                                       {341, 1},
                                       {46, 1, true}};
        return sprint<path>(t - forestRunTicks);
    }
    // World 6, second tower. The linked run enters as Super and
    // rejoins the same climb and tilt-platform fight at the first landing.
    static constexpr unsigned lavaTowerTicks = 6744, // The arena clears three ticks sooner on the linked entry.
        lavaTowerRunTicks = firebarsRunTicks + 7101;
    static Controls lavaClimb(unsigned t) {
        static constexpr Run path[] = {{3, -1, true},
                                       {42, -1},
                                       {12, -1, true},
                                       {3, 1, true},
                                       {3, 1},
                                       {12, 1, true},
                                       {84, 0, true},
                                       {5, 0},
                                       {5, 0, true},
                                       {25, -1},
                                       {5, 0, true},
                                       {65, 0},
                                       {112, 1, true},
                                       {5, 1},
                                       {30, 1, true},
                                       {15, 0},
                                       {10, 0, true},
                                       {20, 1},
                                       {65, -1},
                                       {8, 1, true},
                                       {32, 1},
                                       {8, 1, true},
                                       {32, 1},
                                       {36, -1},
                                       {4, 0, true},
                                       {32, -1},
                                       {4, 1, true},
                                       {28, -1},
                                       {5, 1},
                                       {12, -1},
                                       {4, 0, true},
                                       {52, 1, true},
                                       {4, 1},
                                       {24, -1, true},
                                       {16, 0, true},
                                       {16, -1},
                                       {8, 1, true},
                                       {4, -1, true},
                                       {40, 1, true},
                                       {4, 1},
                                       {12, -1, true},
                                       {20, 0, true},
                                       {12, 1},
                                       {36, -1, true},
                                       {4, -1},
                                       {8, 0, true},
                                       {40, -1, true},
                                       {4, 1},
                                       {40, 0, true},
                                       {16, -1, true},
                                       {5, 1},
                                       {30, 1, true},
                                       {5, 0},
                                       {20, 1, true},
                                       {20, 0},
                                       {5, -1, true},
                                       {15, 1, true},
                                       {44, -1, true},
                                       {32, -1},
                                       {16, 1, true},
                                       {4, 1},
                                       {64, 0},
                                       {12, -1},
                                       {25, 0, true},
                                       {5, -1},
                                       {10, 1, true},
                                       {41, 1},
                                       {48, 1, true},
                                       {6, 1},
                                       {6, 1, true},
                                       {101, 0},
                                       {25, 0, true},
                                       {30, -1},
                                       {35, 0, true},
                                       {5, -1},
                                       {5, 1},
                                       {55, 0, true},
                                       {5, 1},
                                       {10, 1, true},
                                       {25, -1, true},
                                       {20, 1},
                                       {10, 1, true},
                                       {15, -1, true},
                                       {40, 1},
                                       {55, -1, true},
                                       {5, -1},
                                       {55, 1, true},
                                       {5, 1},
                                       {30, 0, true},
                                       {15, 1},
                                       {20, -1, true},
                                       {10, -1},
                                       {20, -1, true},
                                       {17, 0},
                                       {32, -1},
                                       {16, 1},
                                       {20, 0},
                                       {20, 1, true},
                                       {10, 1},
                                       {5, -1, true},
                                       {130, 0, true},
                                       {23, 1},
                                       {44, 0},
                                       {7, 0, false, 1},
                                       {198, 0},
                                       {50, -1},
                                       {5, 1, true},
                                       {20, 1},
                                       {15, 1, true},
                                       {20, 1},
                                       {5, 0},
                                       {5, -1, true},
                                       {40, -1},
                                       {20, 1},
                                       {35, 0},
                                       {75, 1},
                                       {30, 1, true},
                                       {2, 1},
                                       {52, -1, true},
                                       {1, -1},
                                       {8, -1, true},
                                       {24, 0, true},
                                       {8, -1},
                                       {24, 1, true},
                                       {64, -1},
                                       {8, 1, true},
                                       {16, -1, true},
                                       {12, 0},
                                       {32, -1, true},
                                       {4, 0},
                                       {12, 0, true},
                                       {12, -1},
                                       {4, 0},
                                       {8, 0, true},
                                       {20, -1},
                                       {8, -1, true},
                                       {208, -1},
                                       {36, -1, true},
                                       {8, 1},
                                       {80, 0},
                                       {4, -1, true},
                                       {20, -1},
                                       {16, 1, true},
                                       {88, 0},
                                       {7, 0, false, 1},
                                       {205, 0},
                                       {68, 1, true, -1},
                                       {4, 0, false, -1},
                                       {418, 0},
                                       {36, 1, true},
                                       {12, -1},
                                       {6, 1, true},
                                       {24, 0},
                                       {12, 1, true},
                                       {30, 0},
                                       {12, 0, true},
                                       {30, 0},
                                       {12, 0, true},
                                       {30, 0},
                                       {12, 0, true},
                                       {30, 0},
                                       {12, 0, true},
                                       {30, 0},
                                       {12, 0, true},
                                       {30, 0},
                                       {6, 1},
                                       {24, 0, true},
                                       {18, -1},
                                       {12, 0},
                                       {12, 1, true},
                                       {24, 0},
                                       {6, -1},
                                       {12, -1, true},
                                       {24, 1},
                                       {6, 0},
                                       {12, 0, true},
                                       {30, -1},
                                       {12, 1, true},
                                       {18, 1},
                                       {18, -1},
                                       {12, 0, true},
                                       {30, 0},
                                       {12, 1, true},
                                       {42, 1},
                                       {12, 0},
                                       {12, -1, true},
                                       {30, 0},
                                       {12, 0, true},
                                       {30, 0},
                                       {12, 1, true},
                                       {6, -1},
                                       {24, 0},
                                       {12, 1, true},
                                       {30, -1},
                                       {12, 1, true},
                                       {18, 1},
                                       {18, -1},
                                       {6, 1, true},
                                       {12, 0, true},
                                       {12, -1},
                                       {18, 1},
                                       {12, -1, true},
                                       {36, 0},
                                       {12, 1, true},
                                       {12, -1},
                                       {24, 0},
                                       {47, 0, true},
                                       {5, -1},
                                       {15, 1, true},
                                       {20, -1, true},
                                       {20, 1},
                                       {10, 0, true},
                                       {25, -1, true},
                                       {20, 1},
                                       {20, 0, true},
                                       {20, -1, true},
                                       {15, 1},
                                       {20, 0, true},
                                       {15, -1},
                                       {15, 0},
                                       {25, 1, true},
                                       {20, -1, true},
                                       {10, 1},
                                       {15, 1, true},
                                       {35, -1, true},
                                       {6, 1},
                                       {6, 0},
                                       {6, 0, true},
                                       {12, 1, true},
                                       {18, 1},
                                       {596, 0}};
        return sprint<path>(t);
    }
    static Controls lavaTower(unsigned t) {
        static constexpr Run start[] = {{6, 1},        {36, 1, true},  {6, 1},        {24, 1, true}, {12, -1},
                                        {36, 1, true}, {6, 1},         {48, 1, true}, {1, -1, true}, {16, 1},
                                        {4, -1},       {16, -1, true}, {16, 1},       {51, 0}};
        return t < 278 ? sprint<start>(t) : lavaClimb(t - 278);
    }
    static Controls lavaTowerRun(unsigned t) {
        if (t < firebarsRunTicks) {
            return firebarsRun(t);
        }
        t -= firebarsRunTicks;
        static constexpr Run start[] = {{5, 0},         {30, 1, true},  {25, -1},       {10, 0, true}, {20, 1, true},
                                        {5, 1},         {30, 1, true},  {25, -1},       {60, 1, true}, {25, -1, true},
                                        {91, 1},        {8, -1},        {16, -1, true}, {28, 0},       {12, -1, true},
                                        {52, 1, true},  {24, -1, true}, {12, 0},        {8, 1},        {48, 1, true},
                                        {100, 0, true}, {4, 0}};
        return t < 638 ? sprint<start>(t) : lavaClimb(t - 638);
    }
    // World 6-5. Collect all three Star Coins, visiting the upper
    // chamber and riding the whirlpool down into the lower chamber.
    static constexpr unsigned whirlpoolTicks = 8357, whirlpoolRunTicks = lavaTowerRunTicks + whirlpoolTicks;
    static Controls whirlpool(unsigned t) {
        if (t < 4586) {
            static constexpr Run entrance[] = {
                {78, 1},        {6, 1, true},    {18, -1},       {6, 1, false, 1}, {302, 1},       {12, 1, true},
                {12, 1},        {12, 1, true},   {12, 1},        {12, 1, true},    {12, 1},        {12, 1, true},
                {12, 1},        {48, 1, true},   {60, 1},        {96, 1, true},    {12, 1},        {12, 1, true},
                {12, 1},        {24, 1, true},   {12, 1},        {12, 0, true},    {12, 1},        {12, 1, true},
                {12, 1},        {12, 1, true},   {12, 1},        {48, 1, true},    {12, 1},        {12, 1, true},
                {12, 1},        {197, 1, true},  {9, 1},         {9, 1, true},     {9, 1},         {27, 1, true},
                {9, 1},         {9, 1, true},    {9, 1},         {18, 1, true},    {9, 1},         {117, 1, true},
                {9, 1},         {9, -1, true},   {9, 0},         {9, 1, true},     {9, -1},        {18, 0, true},
                {9, -1},        {54, -1, true},  {9, 1},         {9, -1, true},    {14, 1},        {196, 1, true},
                {56, 1},        {14, 1, true},   {14, 1},        {14, 1, true},    {14, -1},       {14, 1, true},
                {14, 0},        {14, -1, true},  {14, -1},       {28, -1, true},   {14, 0},        {14, -1, true},
                {14, 1},        {14, -1, true},  {28, 0},        {14, 0, true},    {14, 0},        {28, 0, true},
                {14, 0},        {70, 0, true},   {196, 1, true}, {28, 0},          {70, 1, true},  {28, 0},
                {14, 1, true},  {14, 1},         {154, 1, true}, {14, 1},          {14, 1, true},  {14, 1},
                {14, 1, true},  {14, 1},         {14, 1, true},  {14, 1},          {14, 1, true},  {14, 0},
                {14, 1, true},  {14, 1},         {98, 1, true},  {14, 1},          {14, 1, true},  {14, 1},
                {14, 1, true},  {14, 0},         {14, 1, true},  {14, 0},          {14, 1, true},  {14, 1},
                {14, 1, true},  {14, 1},         {14, 1, true},  {14, 1},          {42, 1, true},  {56, 1},
                {14, 1, true},  {14, 1},         {14, 1, true},  {14, 0},          {154, 1, true}, {28, 0},
                {70, 1, true},  {28, 0},         {70, 1, true},  {42, 0},          {14, 1, true},  {14, 1},
                {14, 1, true},  {14, 1},         {14, 0, true},  {14, -1},         {14, -1, true}, {14, 1},
                {14, -1, true}, {28, 0},         {14, 0, true},  {28, -1},         {14, 0, true},  {14, -1},
                {14, 1, true},  {14, -1},        {14, 0, true},  {14, 1},          {14, -1, true}, {40, 1, true},
                {10, 0},        {150, 1, true},  {10, 1},        {20, 1, true},    {10, 1},        {30, 1, true},
                {10, -1},       {10, -1, true},  {10, -1},       {20, -1, true},   {10, -1},       {40, 0, true},
                {20, -1},       {8, 1, true},    {8, 1},         {8, 1, true},     {8, 1},         {8, 1, true},
                {8, 1},         {16, -1, true},  {40, 0},        {16, -1, true},   {24, 1},        {8, 1, true},
                {12, 0},        {18, -1},        {12, -1, true}, {6, -1},          {48, -1, true}, {6, 0},
                {24, -1, true}, {6, 1, true, -1}};
            return sprint<entrance>(t);
        }
        static constexpr Run finish[] = {{229, 1},
                                         {7, 1, true},
                                         {7, 1},
                                         {7, 1, true},
                                         {7, 0},
                                         {14, -1, true},
                                         {7, 0},
                                         {7, 0, true},
                                         {7, 0},
                                         {14, 1, true},
                                         {56, 0, true},
                                         {21, 0},
                                         {14, -1},
                                         {55, -1, true},
                                         {60, -1},
                                         {6, 1, false, 1},
                                         {329, 1},
                                         {40, -1, true},
                                         {8, -1},
                                         {48, 0, true},
                                         {32, -1},
                                         {40, 1, true},
                                         {8, 1},
                                         {68, 1, true},
                                         {12, 1},
                                         {12, 1, true},
                                         {12, 1},
                                         {12, 1, true},
                                         {12, 1},
                                         {12, 1, true},
                                         {12, 1},
                                         {36, 1, true},
                                         {48, -1, true},
                                         {12, -1},
                                         {12, -1, true},
                                         {12, -1},
                                         {12, 1, true},
                                         {12, 0},
                                         {12, 1, true},
                                         {24, 0},
                                         {12, 0, true},
                                         {12, 0},
                                         {48, 0, true},
                                         {13, 1},
                                         {13, 1, true},
                                         {13, 1},
                                         {143, 1, true},
                                         {26, 1},
                                         {39, 1, true},
                                         {13, 1},
                                         {13, 1, true},
                                         {13, 1},
                                         {13, 1, true},
                                         {13, 1},
                                         {13, 1, true},
                                         {13, 1},
                                         {52, 1, true},
                                         {13, 1},
                                         {26, 1, true},
                                         {13, 1},
                                         {13, 1, true},
                                         {13, 1},
                                         {26, 1, true},
                                         {6, 1},
                                         {6, -1, true},
                                         {6, 1},
                                         {6, -1, true},
                                         {6, 0},
                                         {12, -1, true},
                                         {6, 0},
                                         {12, 1, true},
                                         {84, -1},
                                         {60, 1},
                                         {283, 1},
                                         {32, 1, true},
                                         {8, 1},
                                         {24, 1, true},
                                         {8, -1},
                                         {8, 0, true},
                                         {8, -1},
                                         {8, 1, true, -1},
                                         {8, 1, false, -1},
                                         {8, -1, true, -1},
                                         {8, -1, false, -1},
                                         {24, 1, true, -1},
                                         {224, 1},
                                         {18, 1, true},
                                         {9, 1},
                                         {18, 1, true},
                                         {9, 1},
                                         {99, 1, true},
                                         {18, 1},
                                         {9, -1, true},
                                         {9, 1, false, -1},
                                         {313, 1},
                                         {44, 1, true},
                                         {449, 1}};
        return sprint<finish>(t - 4586);
    }
    static Controls whirlpoolRun(unsigned t) {
        return t < lavaTowerRunTicks ? lavaTowerRun(t) : whirlpool(t - lavaTowerRunTicks);
    }
    // World 6-6. Ground-pound the blue switch block for the first
    // Star Coin, take the high pipe, then chain the cannon launches.
    static constexpr unsigned spinCliffsTicks = 6157, spinCliffsRunTicks = whirlpoolRunTicks + spinCliffsTicks;
    static Controls spinCliffs(unsigned t) {
        if (t < 3210) {
            static constexpr Run cliffs[] = {{6, 1},
                                             {12, 1, true},
                                             {24, 1},
                                             {6, 1, true},
                                             {30, 1},
                                             {6, -1, true},
                                             {24, 1},
                                             {2, 1, true},
                                             {16, -1},
                                             {220, 1, true},
                                             {4, 0, true},
                                             {8, -1},
                                             {108, 0, true},
                                             {29, 1, true},
                                             {3, 1},
                                             {24, 1, true},
                                             {12, -1},
                                             {18, -1, true},
                                             {21, 1, true},
                                             {12, -1},
                                             {18, -1, true},
                                             {24, 0, true},
                                             {3, 0},
                                             {3, 1, true},
                                             {214, -1, true},
                                             {8, 1},
                                             {12, -1, true},
                                             {26, 0},
                                             {56, -1, true},
                                             {96, 0},
                                             {56, 0, false, 1},
                                             {14, -1},
                                             {20, -1, true},
                                             {4, 0, false, 1},
                                             {6, -1, false, 1},
                                             {2, 1, true},
                                             {4, 1, false, 1},
                                             {33, 0, false, 1},
                                             {4, -1, true},
                                             {4, -1},
                                             {4, 0},
                                             {40, 1},
                                             {17, -1},
                                             {36, -1, true},
                                             {4, 0},
                                             {8, 0, true},
                                             {16, 0},
                                             {4, -1},
                                             {4, 1, true},
                                             {44, 1},
                                             {4, 1, true},
                                             {30, -1},
                                             {70, 1, true},
                                             {30, -1, true},
                                             {177, 1},
                                             {12, -1},
                                             {9, 1},
                                             {12, 1, true},
                                             {15, 1},
                                             {30, -1},
                                             {90, -1, true},
                                             {40, 1},
                                             {20, -1},
                                             {40, -1, true},
                                             {18, 1},
                                             {4, -1},
                                             {12, -1, true},
                                             {32, 1},
                                             {8, 1, true},
                                             {28, 1},
                                             {8, 1, true},
                                             {20, 0},
                                             {32, 1},
                                             {40, -1, true},
                                             {90, 1, true},
                                             {48, -1, true},
                                             {16, 0, true},
                                             {48, 1},
                                             {24, -1, true},
                                             {20, 1},
                                             {12, 0, true},
                                             {4, -1},
                                             {4, 1, true},
                                             {50, -1},
                                             {5, 0, true},
                                             {40, 0},
                                             {20, 1, true},
                                             {19, 0},
                                             {4, -1},
                                             {28, 0, true},
                                             {28, 1},
                                             {16, 1, true},
                                             {16, 1},
                                             {8, -1},
                                             {16, 1, true},
                                             {36, 1},
                                             {8, 1, true},
                                             {16, -1},
                                             {8, 1},
                                             {4, 0, true},
                                             {4, -1},
                                             {4, 0, true},
                                             {24, 1},
                                             {12, 1, true},
                                             {18, 1},
                                             {12, 1, true},
                                             {6, 1},
                                             {6, -1, true},
                                             {9, 1},
                                             {15, 1, true},
                                             {3, 1},
                                             {12, 1, true},
                                             {6, 1},
                                             {6, -1},
                                             {47, 1},
                                             {20, -1, true},
                                             {12, 1, true},
                                             {23, 1},
                                             {129, 0},
                                             {80, 0},
                                             {24, 0}};
            return sprint<cliffs>(t);
        }
        if (t < 4000) {
            static constexpr Run shaft[] = {
                {4, 1},         {12, 1, true}, {4, 1},        {20, 0, true}, {8, 1, true},       {3, 0},
                {99, -1, true}, {23, 1},       {44, 1, true}, {2, 0},        {6, -1, true},      {26, -1},
                {52, 0, true},  {16, 1, true}, {12, -1},      {198, 0},      {24, -1, false, 1}, {237, 0}};
            return sprint<shaft>(t - 3210);
        }
        static constexpr Run cannons[] = {
            {60, 1, false, 1}, {5, -1, true},    {50, 1},           {20, 1, true}, {30, 1, false, 1}, {196, -1},
            {16, -1, true},    {24, 1},          {20, 1, false, 1}, {235, -1},     {12, 1, false, 1}, {228, -1},
            {15, 1, false, 1}, {223, -1},        {18, 1, false, 1}, {200, 1},      {16, -1, true},    {4, -1},
            {16, 0},           {4, 1, true},     {28, 1},           {12, -1},      {7, 1, true},      {12, 1, false, 1},
            {33, -1},          {6, 1, false, 1}, {667, 0}};
        return sprint<cannons>(t - 4000);
    }
    static Controls spinCliffsRun(unsigned t) {
        return t < whirlpoolRunTicks ? whirlpoolRun(t) : spinCliffs(t - whirlpoolRunTicks);
    }
    // World 6 Castle. Cross the lava, climb the moving ledges, then
    // bounce up the three-deck volley to hit the pilot and take the key.
    static constexpr unsigned tankTicks = 5615, tankRunTicks = spinCliffsRunTicks + tankTicks;
    static Controls tank(unsigned tick);
    static Controls tankRun(unsigned t) {
        return t < spinCliffsRunTicks ? spinCliffsRun(t) : tank(t - spinCliffsRunTicks);
    }
    // Cross the graveyard, take the two outdoor Star Coins and
    // wall jump out of the gap beside the Banzai Bill launcher.
    static constexpr unsigned graveyardTicks = 1982, graveyardRunTicks = tankRunTicks + graveyardTicks;
    static Controls graveyard(unsigned tick) {
        static constexpr Run path[] = {
            {72, 1},       {48, 1, true}, {12, 1},        {84, 1, true}, {12, 1},       {12, 1, true},  {24, 1},
            {12, 1, true}, {24, 1},       {216, 1, true}, {12, 1},       {60, 1, true}, {12, 1},        {120, 1, true},
            {12, 0},       {48, 0, true}, {12, 1},        {48, 0, true}, {60, 1},       {204, 1, true}, {24, -1, true},
            {72, 1, true}, {72, 1},       {6, 1, true},   {12, 1},       {6, 0},        {18, 1, true},  {12, -1, true},
            {6, 0},        {60, 1, true}, {36, 1},        {12, 1, true}, {24, -1},      {18, 1},        {500, 1, true}};
        return sprint<path>(tick);
    }
    // Hit the block over the pit and carry its springboard right.
    // Release Run over the two blocks and bounce through the upper exit.
    static constexpr unsigned graveyardStarsTicks = 2566;
    static constexpr unsigned graveyardStarsRunTicks = tankRunTicks + graveyardStarsTicks;
    static Controls graveyardStars(unsigned tick) {
        if (tick < 600) {
            return graveyard(tick);
        }
        static constexpr Run path[] = {{16, -1, true}, {32, 1},        {8, -1, true},
                                       {16, 1},        {16, 1, true},  {16, -1},
                                       {24, 1, true},  {32, 0},        {8, -1, false, 0, false},
                                       {36, -1, true}, {316, 1, true}, {30, 1},
                                       {18, 0, true},  {72, 1},        {42, 1, true},
                                       {6, 1},         {96, 1, true},  {18, -1, true},
                                       {6, 1},         {72, 1, true},  {6, 1},
                                       {18, 1, true},  {66, -1, true}, {42, 1},
                                       {6, 1, true},   {24, 1},        {6, 1, true},
                                       {18, 1},        {90, 1, true},  {6, 1},
                                       {6, 1, true},   {36, 1},        {6, -1, true},
                                       {30, 1},        {24, -1, true}, {12, 1},
                                       {54, 1, true},  {12, 0},        {24, 1, true},
                                       {12, -1},       {66, 1, true},  {6, 1},
                                       {516, 1, true}};
        return sprint<path>(tick - 600);
    }
    static Controls graveyardStarsRun(unsigned tick) {
        return tick < tankRunTicks ? tankRun(tick) : graveyardStars(tick - tankRunTicks);
    }
    // Water switches and sinking barrels. Split at the checkpoint
    // pipe to keep the constant-time input index at one byte per tick.
    static constexpr unsigned cisternTicks = 5492, cisternRunTicks = graveyardRunTicks + cisternTicks;
    static Controls cistern(unsigned tick) {
        static constexpr Run descent[] = {{70, 1, true},  {55, 1},        {205, 0, false, 1},
                                          {24, 1},        {16, 1, true},  {8, 1},
                                          {8, 1, true},   {8, 0},         {8, 1, true},
                                          {8, 1},         {40, 0, true},  {8, 1},
                                          {8, 0, true},   {67, -1},       {6, 0, true},
                                          {6, 0},         {6, -1, true},  {6, -1},
                                          {6, -1, true},  {6, -1},        {6, -1, true},
                                          {6, -1},        {6, -1, true},  {6, -1},
                                          {6, -1, true},  {6, 0},         {6, 0, true},
                                          {6, 1},         {6, 1, true},   {6, 0},
                                          {6, -1, true},  {6, 1},         {6, 1, true},
                                          {6, 1},         {6, 1, true},   {6, 1},
                                          {6, 1, true},   {6, 1},         {6, 1, true},
                                          {6, 0},         {6, 1, true},   {6, 1},
                                          {6, 1, true},   {6, 1},         {6, 1, true},
                                          {6, 1},         {6, 0, true},   {6, 0},
                                          {6, 0, true},   {6, -1},        {6, -1, true},
                                          {6, -1},        {6, -1, true},  {6, 0},
                                          {6, 0, true},   {6, 0},         {6, 0, true},
                                          {6, 0},         {6, 0, true},   {6, 0},
                                          {6, 0, true},   {6, 0},         {6, 0, true},
                                          {6, 0},         {6, 0, true},   {6, 0},
                                          {6, 0, true},   {6, 0},         {6, 0, true},
                                          {6, 0},         {6, 0, true},   {6, 0},
                                          {6, 0, true},   {6, 0},         {6, 0, true},
                                          {6, 0},         {6, 0, true},   {6, 0},
                                          {6, 0, true},   {6, 0},         {6, 0, true},
                                          {6, 0},         {6, 0, true},   {6, 0},
                                          {6, 0, true},   {6, 0},         {12, 0, true},
                                          {6, 0},         {12, 0, true},  {337, -1},
                                          {10, -1, true}, {10, 0},        {10, 0, true},
                                          {50, -1},       {10, -1, true}, {30, 0},
                                          {10, -1, true}, {40, 0},        {10, 0, true},
                                          {30, -1},       {10, 0, true},  {30, 0},
                                          {10, 1},        {40, 1, true},  {10, 1},
                                          {10, 1, true},  {10, 1},        {10, 1, true},
                                          {10, 1},        {10, 1, true},  {10, 1},
                                          {50, 1, true},  {10, 1},        {10, 1, true},
                                          {10, 1},        {50, 1, true},  {10, 1},
                                          {10, 1, true},  {10, 1},        {50, 1, true},
                                          {10, 1},        {10, 1, true},  {10, 1},
                                          {50, 1, true},  {4, 1},         {176, 1, true},
                                          {145, 1},       {66, -1},       {6, 1},
                                          {18, -1},       {54, 0},        {6, 1, true},
                                          {12, 0},        {12, 1, true},  {18, 1},
                                          {18, -1},       {12, 1, true},  {24, -1, true},
                                          {66, 1, true},  {126, 0},       {6, 1, true},
                                          {108, -1},      {18, 0, true},  {8, 0},
                                          {4, -1, true},  {4, 1, true},   {4, 0, true},
                                          {4, -1, true},  {4, -1},        {4, -1, true},
                                          {4, 1, true},   {12, -1, true}, {4, 1, true},
                                          {4, 1},         {4, 1, true},   {4, 1},
                                          {8, 1, true},   {4, 1},         {16, 1, true},
                                          {20, -1, true}, {4, 0, true},   {4, 0},
                                          {4, 1},         {4, 1, true},   {36, -1},
                                          {12, 0},        {24, 1, true}};
        static constexpr Run ascent[] = {
            {223, 1},         {6, 1, true},  {6, 1},        {6, 1, true},  {6, 1},        {48, 1, true}, {6, 1},
            {42, 1, true},    {12, 1},       {6, 1, true},  {6, 1},        {6, 1, true},  {80, -1},      {6, -1, true},
            {6, 1},           {6, 1, true},  {6, 1},        {6, 1, true},  {6, 1},        {6, 1, true},  {6, 1},
            {6, 1, true},     {6, 1},        {6, 1, true},  {6, 1},        {6, 1, true},  {6, 1},        {6, 1, true},
            {6, 1},           {6, 1, true},  {6, 0},        {6, 0, true},  {6, 0},        {12, 0, true}, {6, 0},
            {54, -1, true},   {18, 1, true}, {12, 1},       {18, 1, true}, {12, 0},       {6, -1, true}, {12, 1},
            {42, 1, true},    {238, 1},      {6, 1, true},  {6, 1},        {6, -1, true}, {6, 0},        {6, 1, true},
            {6, -1},          {6, 0, true},  {6, 1},        {6, 0, true},  {6, 0},        {30, 1, true}, {24, 0},
            {18, 1},          {6, -1, true}, {6, 0},        {6, 0, true},  {70, -1},      {6, -1, true}, {6, -1},
            {6, -1, true},    {6, 0},        {6, 1, true},  {6, -1},       {6, 0, true},  {6, -1},       {6, 0, true},
            {6, 0},           {6, 1, true},  {6, 0},        {6, 1, true},  {6, 1},        {6, 1, true},  {6, 1},
            {6, 1, true},     {6, 1},        {6, 1, true},  {6, 1},        {6, 1, true},  {6, 1},        {6, 1, true},
            {6, 1},           {6, 0, true},  {6, -1},       {6, -1, true}, {6, -1},       {6, 0, true},  {6, 1},
            {6, 0, true},     {6, 0},        {6, 0, true},  {6, 0},        {30, 0, true}, {6, 1},        {120, 0},
            {8, 1, true, -1}, {249, 1},      {35, 1, true}, {4, -1},       {2, 0},        {6, -1},       {4, 0},
            {514, 1, true}};
        return tick < 3087 ? sprint<descent>(tick) : sprint<ascent>(tick - 3087);
    }
    // Crushers and a masked tower fight. Split at the upper
    // door to keep the constant-time input index at one byte per tick.
    static constexpr unsigned crusherTowerTicks = 6178, crusherTowerRunTicks = cisternRunTicks + crusherTowerTicks;
    static Controls crusherTower(unsigned tick) {
        static constexpr Run hall[] = {
            {146, 0},       {35, 1},        {32, 1, true},  {6, -1},        {12, 1},        {24, 1, true},
            {12, -1, true}, {6, 1},         {12, 1, true},  {6, 1},         {6, -1},        {12, 1, true},
            {6, 1},         {36, -1},       {12, -1, true}, {12, 1, true},  {54, -1, true}, {6, 0},
            {6, 1, true},   {12, -1},       {30, 0, true},  {6, -1, true},  {241, 0},       {50, -1, true},
            {5, -1},        {20, 0, true},  {16, -1, true}, {24, 1},        {6, 0},         {36, -1, true},
            {6, -1},        {24, -1, true}, {6, 1, true},   {12, -1},       {42, 0, true},  {42, 1, true},
            {42, 0, true},  {38, -1, true}, {10, 1, true},  {15, 0, true},  {120, 0},       {40, 1},
            {32, 1, true},  {30, -1},       {6, 1, true},   {6, 0, true},   {6, 1},         {90, 0, true},
            {62, 0},        {60, -1, true}, {12, 1},        {12, 0},        {6, 0, true},   {12, -1, true},
            {6, 0},         {18, -1, true}, {18, 1},        {36, -1, true}, {22, -1},       {35, 1, true},
            {127, 0},       {6, 1},         {6, -1},        {18, -1, true}, {6, -1},        {6, 0, true},
            {72, -1},       {24, 1, true},  {6, 1},         {18, 1, true},  {6, 1},         {6, -1},
            {18, 1, true},  {6, 1},         {12, -1, true}, {12, 1},        {36, 1, true},  {6, 1},
            {12, -1, true}, {12, 0},        {6, -1, true},  {12, 0},        {12, 1, true},  {42, 0},
            {26, 1, true},  {5, 1},         {15, 1, true},  {5, 1},         {20, -1},       {15, -1, true},
            {5, 1},         {20, 0},        {20, -1, true}, {5, 0},         {95, 1, true},  {6, 0, true},
            {18, -1},       {24, 1, true},  {6, 1},         {24, 1, true},  {5, 0},         {10, -1, true},
            {5, 0, true},   {5, -1},        {30, -1, true}, {5, 1},         {5, -1},        {5, 0, true},
            {5, -1},        {10, -1, true}, {10, 0},        {10, 1, true},  {5, 1},         {10, -1, true},
            {8, 1},         {8, 0},         {4, -1, true},  {4, 1, true},   {24, 0, true},  {4, 0},
            {24, 0, true},  {20, 1},        {20, -1, true}, {24, 1, true},  {4, -1},        {16, 1, true},
            {15, 1},        {5, -1},        {5, 1, true},   {5, 1},         {25, 1, true},  {5, 1},
            {10, 1, true},  {15, -1},       {10, -1, true}, {15, -1},       {25, 0, true},  {20, -1},
            {18, 1, true},  {6, 0, true},   {24, 1, true},  {6, 1},         {12, 1, true},  {6, 1},
            {18, 0},        {6, -1, true},  {30, -1},       {6, 0, true},   {24, 1},        {6, 0},
            {6, 1, true},   {30, 0},        {6, 0, true},   {36, -1, true}, {6, 0},         {24, 1, true},
            {6, 1},         {12, 1, true},  {6, -1},        {6, 0},         {18, 1, true},  {18, 0, true},
            {12, -1},       {6, -1, true},  {24, 1},        {18, -1},       {6, -1, true},  {30, -1},
            {12, 1, true},  {18, 1},        {6, 1, true},   {30, 1},        {6, 1, true},   {30, -1, true},
            {5, -1},        {40, 1, true},  {5, -1},        {5, 1, true},   {20, -1, true}, {5, 1},
            {5, 0},         {25, 1},        {40, 1, true},  {5, 1},         {5, -1, true},  {5, 0},
            {30, -1},       {17, 1, true},  {24, 0},        {18, -1, true}, {12, 1},        {6, 0, true},
            {18, -1, true}, {24, 1, true},  {6, 1},         {12, 0, true},  {12, 1, true},  {12, 1},
            {18, 1, true},  {12, 1},        {12, 0},        {6, 1, true},   {12, 1},        {50, -1},
            {5, 0, true},   {45, -1},       {10, 1, true},  {40, 1},        {20, 1, true},  {81, 0},
            {6, -1, true},  {36, -1},       {72, 0},        {30, -1},       {24, 0}};
        static constexpr Run arena[] = {{366, 0, false, -1},
                                        {68, 0},
                                        {8, 1, true},
                                        {243, 0},
                                        {15, 1, true},
                                        {30, -1},
                                        {5, 1, true},
                                        {10, 1},
                                        {15, 0},
                                        {5, 0, true},
                                        {10, 0},
                                        {15, -1},
                                        {5, 0, true},
                                        {5, -1},
                                        {158, 0},
                                        {4, 0, true},
                                        {4, -1, true},
                                        {24, -1},
                                        {4, 0},
                                        {4, 1, true},
                                        {4, 1},
                                        {4, 1, true},
                                        {4, -1},
                                        {186, 0},
                                        {16, 1, true},
                                        {12, 0, true},
                                        {8, -1, true},
                                        {593, 0}};
        return tick < 4353 ? sprint<hall>(tick) : sprint<arena>(tick - 4353);
    }
    // Swim up the shaft, then outrun the giant moray. Split the input
    // table so sprint can index each segment with a single byte.
    static constexpr unsigned morayTicks = 6854, morayRunTicks = crusherTowerRunTicks + morayTicks;
    static Controls moray(unsigned tick) {
        static constexpr Run shaft[] = {
            {310, 1},       {10, 0, true},  {10, 0},        {10, 0, true},  {10, 0},        {20, 0, true},
            {10, 1},        {20, 0, true},  {10, -1},       {10, 1, true},  {10, -1},       {40, -1, true},
            {20, 1},        {50, 1, true},  {20, 0},        {10, 0, true},  {10, -1},       {10, -1, true},
            {10, -1},       {20, -1, true}, {10, -1},       {10, -1, true}, {10, 1},        {10, 0, true},
            {10, -1},       {20, 1, true},  {10, 0},        {10, 0, true},  {20, -1},       {50, 1, true},
            {50, -1, true}, {20, 0},        {10, -1, true}, {10, -1},       {10, 0, true},  {10, 1},
            {10, -1, true}, {10, 0},        {20, 1, true},  {10, 1},        {20, 0, true},  {10, -1},
            {10, 0, true},  {10, -1},       {30, -1, true}, {20, 1},        {80, 1, true},  {20, -1},
            {10, 0, true},  {10, 0},        {10, -1, true}, {10, 1},        {10, 1, true},  {10, -1},
            {10, -1, true}, {10, 0},        {10, 1, true},  {10, 0},        {30, 1, true},  {10, -1},
            {20, -1, true}, {10, -1},       {20, -1, true}, {20, 1},        {10, -1, true}, {10, 0},
            {10, -1, true}, {10, 0},        {10, 1, true},  {10, 1},        {10, 0, true},  {10, 0},
            {10, 0, true},  {20, 1},        {10, 0, true},  {10, -1},       {20, -1, true}, {10, 0},
            {10, 0, true},  {10, 0},        {10, 0, true},  {10, 1},        {20, -1, true}, {10, 0},
            {10, -1, true}, {10, 1},        {30, 0, true},  {10, -1},       {10, 0, true},  {10, 0},
            {10, 1, true},  {10, 0},        {10, 0, true},  {10, 0},        {10, 0, true},  {10, 0},
            {20, 0, true},  {10, 0},        {10, -1, true}, {10, 0},        {20, 1, true},  {10, 0},
            {10, 1, true},  {10, 0},        {20, 0, true},  {10, -1},       {10, 0, true},  {10, -1},
            {20, -1, true}, {10, -1},       {10, -1, true}, {30, 1},        {10, 1, true},  {10, 1},
            {190, 1, true}, {10, 0},        {10, 1, true},  {10, 1},        {30, 1, true},  {10, 1},
            {110, 1, true}, {10, 1},        {10, 1, true},  {10, 1},        {30, 1, true},  {10, 1},
            {110, 1, true}, {60, 0},        {10, 1, true},  {10, 1},        {50, 0, true},  {10, 0},
            {120, 0, true}, {10, 1},        {20, 1, true},  {10, 0},        {30, 0, true},  {10, 1},
            {110, 0, true}, {40, 0},        {10, 0, true},  {10, 0},        {10, 0, true},  {10, 0},
            {150, 0, true}, {10, 1},        {10, 1, true},  {10, 1},        {20, 1, true},  {10, 1},
            {10, 1, true},  {10, 1},        {150, 1, true}, {30, 0},        {30, 1, true},  {10, -1},
            {30, 1, true},  {10, -1},       {10, 0, true},  {10, 1},        {10, 1, true},  {10, 1},
            {100, 0, true}, {20, 1, true},  {10, 0},        {10, 0, true},  {20, 1},        {50, -1},
            {10, -1, true}, {10, 1},        {10, 0, true},  {20, 1},        {10, 1, true},  {10, 1},
            {20, 1, true},  {10, 1},        {80, 1, true},  {10, 1},        {10, 1, true},  {10, 1},
            {10, 1, true},  {10, 1},        {40, 1, true},  {10, 1},        {190, 1, true}, {10, 1},
            {10, 1, true},  {10, 1},        {10, 1, true},  {10, 1},        {30, 1, true},  {10, 1},
            {40, 1, true},  {10, 1},        {60, 1, true},  {10, 0},        {80, 1, true},  {10, 1},
            {100, 1, true}, {20, 0},        {30, 1, true},  {10, 1},        {20, 1, true},  {10, 1},
            {20, 1, true},  {10, 1},        {40, 1, true},  {20, 1}};
        if (tick < 4830) {
            return sprint<shaft>(tick);
        }
        static constexpr Run reef[] = {{70, 1, true},     {10, 1},
                                       {90, 1, true},     {10, 1},
                                       {10, 1, true},     {10, 1},
                                       {20, 1, true},     {10, 1},
                                       {10, 1, true},     {10, 1},
                                       {40, 1, true},     {10, 1},
                                       {50, 1, true},     {100, 0},
                                       {30, 1, true},     {100, 0, true},
                                       {10, 0},           {70, 0, true},
                                       {10, 0},           {40, 0, true},
                                       {60, 1, true},     {50, -1},
                                       {40, -1, true},    {10, 0},
                                       {30, 1, true},     {40, 1},
                                       {10, 1, true},     {10, 0},
                                       {10, 0, true},     {10, 0},
                                       {10, 0, true},     {10, 0},
                                       {10, 0, true},     {10, 0},
                                       {30, 0, true},     {10, 0},
                                       {30, 0, true},     {10, 1, false, -1},
                                       {20, 0, true, -1}, {10, 0, false, -1},
                                       {30, 0, true, -1}, {20, 1, false, -1},
                                       {340, 1},          {100, 1, true},
                                       {404, 1}};
        return sprint<reef>(tick - 4830);
    }
    // Use the hanging Scuttlebugs to reach the first Star Coin, then
    // wait for the narrow lift under the second coin to rise.
    static constexpr unsigned scuttleTicks = 2436, scuttleRunTicks = morayRunTicks + scuttleTicks;
    static Controls scuttle(unsigned tick) {
        static constexpr Run inputs[] = {
            {60, 1},       {70, 1, true}, {10, 1},       {36, 1, true}, {6, 1},         {78, 1, true},  {12, -1},
            {24, 1, true}, {12, -1},      {12, 1},       {36, 1, true}, {6, 1},         {66, 1, true},  {6, 1},
            {78, 1, true}, {8, 0},        {48, 1, true}, {32, 1},       {8, -1, true},  {32, 1, true},  {72, 1},
            {64, 0},       {8, -1, true}, {64, 1, true}, {72, 1},       {64, 1, true},  {8, 1},         {64, 1, true},
            {8, 1},        {64, 1, true}, {8, 1},        {8, 1, true},  {56, -1, true}, {20, 0},        {76, 0, true},
            {5, 0},        {36, 0, true}, {24, 1},       {16, 1, true}, {24, 1},        {8, -1},        {8, 1},
            {8, 1, true},  {24, 1},       {16, 1, true}, {32, 1},       {58, 1, true},  {25, -1, true}, {50, 0, true},
            {18, 1},       {36, 1, true}, {6, -1},       {54, 1, true}, {6, -1, true},  {12, 1},        {24, 1, true},
            {66, 1},       {12, 1, true}, {45, 1},       {55, 1, true}, {5, 1},         {190, -1, true}};
        return sprint<inputs>(tick);
    }
    static Controls scuttleRun(unsigned tick) {
        return tick < morayRunTicks ? morayRun(tick) : scuttle(tick - morayRunTicks);
    }
    // World 8-Castle. Switch tracks over the lava, climb past the
    // rotating lifts and cross the bridge to the clear switch.
    static constexpr unsigned dryCastleTicks = 4361, dryCastleRunTicks = scuttleRunTicks + dryCastleTicks;
    static Controls dryCastle(unsigned tick) {
        static constexpr Run inputs[] = {
            {35, 1},       {50, 1, true},  {5, 1},        {45, 1, true},  {15, -1},      {20, -1, true},
            {25, 0},       {16, 1},        {48, 1, true}, {8, 1},         {56, 1, true}, {32, -1},
            {96, 1, true}, {8, 0},         {48, 1, true}, {8, 1},         {24, 1, true}, {40, 1},
            {40, 1, true}, {48, -1},       {8, -1, true}, {90, 1},        {60, 1, true}, {10, 1},
            {10, 1, true}, {40, 1},        {40, 1, true}, {15, 1},        {59, 1, true}, {6, 1},
            {36, 1, true}, {42, -1, true}, {60, 0, true}, {48, 1},        {8, 0, true},  {40, 1},
            {72, 1, true}, {24, -1},       {46, 1, true}, {6, 1},         {24, 1, true}, {30, 1},
            {24, 1, true}, {18, -1},       {24, 1, true}, {30, 0, true},  {36, -1},      {238, 0, false, -1},
            {230, 1},      {130, 1, true}, {524, 0},      {48, 0, true},  {4, -1},       {36, 0, true},
            {20, 1},       {28, -1, true}, {24, 1},       {20, -1, true}, {16, 1},       {280, -1},
            {30, 1},       {12, 1, true},  {48, 0},       {18, 1},        {6, -1, true}, {36, 0},
            {6, 1, true},  {6, 0, true},   {12, -1},      {72, 1},        {20, 1, true}, {8, 1},
            {20, -1, true}};
        return sprint<inputs>(tick);
    }
    static Controls dryCastleRun(unsigned tick) {
        return tick < scuttleRunTicks ? scuttleRun(tick) : dryCastle(tick - scuttleRunTicks);
    }
    // World 8-5. Take all three Star Coins over the tipping platforms,
    // then enter the right-hand pipe and reach the flag.
    static constexpr unsigned balanceTicks = 2370, balanceRunTicks = dryCastleRunTicks + balanceTicks;
    static Controls balance(unsigned tick) {
        static constexpr Run inputs[] = {
            {48, 1},       {56, 1, true}, {8, 1},        {32, 1, true},  {8, 1},         {8, 1, true}, {24, 1},
            {32, 1, true}, {8, 1},        {8, 1, true},  {40, 1},        {56, 1, true},  {8, 1},       {24, 1, true},
            {56, 1},       {8, 1, true},  {40, 1},       {4, -1, true},  {52, -1},       {8, 1},       {4, 1, true},
            {8, 1},        {16, 1, true}, {8, -1},       {116, 1, true}, {8, 1},         {8, 1, true}, {32, 1},
            {16, 1, true}, {40, 1},       {56, 1, true}, {4, 1},         {4, -1, true},  {16, 1},      {48, 1, true},
            {4, -1},       {4, -1, true}, {20, -1},      {68, 1, true},  {24, -1, true}, {20, 0},      {7, -1, true},
            {1, -1, true, 0, false},
            {16, 1},       {4, -1, true}, {48, 1, true}, {8, 1},         {96, 1, true},  {8, 1},       {16, 1, true},
            {48, 1},       {64, 1, true}, {8, 1},        {16, 1, true},  {32, 1},        {8, 1, true}, {24, 1},
            {40, 1, true}, {8, 1},        {8, 1, true},  {8, -1, true},  {40, -1},       {343, 1},     {57, 1, true}};
        return sprint<inputs>(tick);
    }
    // Same route, but hold Run past pickup. Release once on the
    // tilting platform to send the shell back for the second Star Coin.
    static Controls balanceToss(unsigned tick) {
        auto key = balance(tick);
        if (tick == 1059 || tick == 1076) {
            key.run = tick == 1059;
        }
        return key;
    }
    static Controls balanceRun(unsigned tick) {
        return tick < dryCastleRunTicks ? dryCastleRun(tick) : balance(tick - dryCastleRunTicks);
    }
    // World 8-6. Climb above the rising lava, spin through the
    // middle of the shaft and ride the summit cannon to the flag room.
    static constexpr unsigned volcanoTicks = 3798, volcanoRunTicks = balanceRunTicks + volcanoTicks;
    static Controls volcano(unsigned tick) {
        static constexpr Run inputs[] = {{50, -1},
                                         {10, 0, true},
                                         {15, 1, true},
                                         {5, 1},
                                         {10, 1, true},
                                         {20, 0, true},
                                         {5, 0},
                                         {5, 0, true},
                                         {25, 1},
                                         {15, -1},
                                         {45, -1, true},
                                         {6, 0},
                                         {24, 0, true},
                                         {18, 1},
                                         {6, -1, true},
                                         {12, 1, true},
                                         {11, 1},
                                         {20, 0},
                                         {20, 1, true},
                                         {10, 1},
                                         {20, 1, true},
                                         {20, 1},
                                         {5, 0, false, 1},
                                         {181, 0},
                                         {65, -1},
                                         {8, 0},
                                         {24, 1, true},
                                         {4, 1},
                                         {36, -1, true},
                                         {4, -1},
                                         {4, 1, true},
                                         {12, 1},
                                         {4, -1},
                                         {12, -1, true},
                                         {20, -1},
                                         {54, 1, true},
                                         {24, 1},
                                         {77, 1, true},
                                         {20, 1},
                                         {18, 1, true},
                                         {127, 0},
                                         {10, 1},
                                         {35, -1, true},
                                         {15, 1},
                                         {10, 1, true},
                                         {25, 1},
                                         {5, 0},
                                         {64, -1},
                                         {12, 0, true},
                                         {36, 0},
                                         {40, 1},
                                         {4, -1, true},
                                         {28, 0, true},
                                         {8, 1},
                                         {4, 1, true},
                                         {24, 1},
                                         {24, 1, true},
                                         {20, -1},
                                         {50, 1},
                                         {20, -1},
                                         {5, 1, true},
                                         {5, -1, true},
                                         {15, 1, true},
                                         {25, 0},
                                         {30, -1, true},
                                         {41, 0},
                                         {60, -1, true},
                                         {44, 1, true},
                                         {30, 0, false, 1},
                                         {7, 0, true},
                                         {43, 0, false, 1},
                                         {7, 0, true},
                                         {43, 0, false, 1},
                                         {7, 0, true},
                                         {53, 0, false, 1},
                                         {4, 1},
                                         {32, -1, true},
                                         {16, 1},
                                         {4, 1, true},
                                         {20, 1},
                                         {40, 0},
                                         {12, -1, true},
                                         {28, -1},
                                         {12, 0, true},
                                         {24, 1},
                                         {12, 0, true},
                                         {48, 0},
                                         {16, -1},
                                         {32, -1, true},
                                         {5, 1},
                                         {40, -1, true},
                                         {5, -1},
                                         {40, 1, true},
                                         {5, -1},
                                         {35, 0, true},
                                         {5, -1},
                                         {10, 1, true},
                                         {20, 1},
                                         {10, 1, true},
                                         {15, 1},
                                         {25, 0, true},
                                         {25, 1},
                                         {30, 0, true},
                                         {5, 0},
                                         {40, 0, true},
                                         {12, 1},
                                         {24, 1, true},
                                         {12, -1},
                                         {40, -1, true},
                                         {12, 1},
                                         {12, -1, true},
                                         {8, 0},
                                         {16, 1, true},
                                         {4, 0},
                                         {32, 0, true},
                                         {16, 1},
                                         {16, -1, true},
                                         {20, 0, true},
                                         {4, 0},
                                         {20, 0, true},
                                         {53, 1, true},
                                         {4, 1},
                                         {20, 1, true},
                                         {16, 1},
                                         {32, 1, true},
                                         {16, -1},
                                         {28, 1, true},
                                         {16, -1, true},
                                         {12, 0, false, 1},
                                         {282, 0},
                                         {71, 1},
                                         {67, 1, true},
                                         {140, 1}};
        return sprint<inputs>(tick);
    }
    static Controls volcanoRun(unsigned tick) {
        return tick < balanceRunTicks ? balanceRun(tick) : volcano(tick - balanceRunTicks);
    }
    // World 8-7. Cross the patrolled ledges and moving lifts,
    // then launch diagonally across the last gap.
    static constexpr unsigned brigadeTicks = 3618, brigadeRunTicks = volcanoRunTicks + brigadeTicks;
    static Controls brigadeInputs(unsigned tick, bool linked) {
        static constexpr Run inputs[] = {{7, 1},
                                         {100, 1, true},
                                         {12, -1, true},
                                         {20, 0},
                                         {28, -1, true},
                                         {56, 0, true},
                                         {36, 1, true},
                                         {60, 0},
                                         {30, -1},
                                         {35, 1},
                                         {18, 1, true},
                                         {18, 1},
                                         {12, 0, true},
                                         {30, -1, true},
                                         {24, 1},
                                         {48, 1, true},
                                         {12, -1},
                                         {36, 1},
                                         {12, -1},
                                         {6, 1, true},
                                         {48, -1},
                                         {6, 1},
                                         {18, 0},
                                         {18, 1},
                                         {18, 1, true},
                                         {6, -1, true},
                                         {38, 1, true},
                                         {14, -1},
                                         {7, 1},
                                         {35, 1, true},
                                         {7, 1},
                                         {14, 1, true},
                                         {49, 1},
                                         {21, -1},
                                         {9, 1, true},
                                         {63, -1},
                                         {72, -1, true},
                                         {9, 1},
                                         {9, 1, true},
                                         {63, 1},
                                         {36, 1, true},
                                         {9, 1},
                                         {54, 1, true},
                                         {18, -1, false, -1},
                                         {45, 1, false, -1},
                                         {171, 1, true, -1},
                                         {9, 1, false, -1},
                                         {81, 1, true, -1},
                                         {9, 1},
                                         {45, 0, true},
                                         {9, -1, true},
                                         {9, 0, true},
                                         {45, 1},
                                         {9, 0, true},
                                         {27, 1},
                                         {54, 1, true},
                                         {9, -1},
                                         {18, 1, true},
                                         {9, -1, true},
                                         {45, 1, true},
                                         {18, -1},
                                         {216, 1, true},
                                         {9, 1},
                                         {51, 1, true},
                                         {12, -1},
                                         {6, 1, true},
                                         {42, 0},
                                         {30, 1, true},
                                         {54, 0},
                                         {27, 1},
                                         {36, 1, true},
                                         {9, 1},
                                         {9, 1, true},
                                         {30, 1},
                                         {84, 0, false, 1},
                                         {60, -1},
                                         {63, 1},
                                         {9, -1},
                                         {9, -1, true},
                                         {9, -1},
                                         {18, 1, true},
                                         {18, 1},
                                         {54, 1, true},
                                         {9, 1},
                                         {54, 1, true},
                                         {18, -1},
                                         {27, 0, true},
                                         {9, 1, true, 1},
                                         {236, 1},
                                         {6, -1},
                                         {57, 1, true},
                                         {9, 1},
                                         {57, 1, true}};
        auto key = sprint<inputs>(tick);
        // Release Run at the shell contacts. The linked route reaches
        // both earlier. In the standalone route, ease off Right for a
        // tick on landing and tap it again before the next jump.
        if (linked) {
            if (tick == 318 || tick == 628) {
                key.run = false;
            }
        } else if (tick == 350 || tick == 646 || tick == 647) {
            key.run = false;
        } else if (tick == 649 || tick == 657) {
            key.direction = tick == 657 ? 1 : 0;
        }
        return key;
    }
    static Controls brigade(unsigned tick) {
        return brigadeInputs(tick, false);
    }
    static Controls brigadeRun(unsigned tick) {
        return tick < volcanoRunTicks ? volcanoRun(tick) : brigadeInputs(tick - volcanoRunTicks, true);
    }
    // World 8-8. Dodge the falling rocks, bounce off the Kab-ombs
    // and break into the final Star Coin enclosure.
    static constexpr unsigned eruptionTicks = 3360, eruptionRunTicks = brigadeRunTicks + eruptionTicks;
    static Controls eruption(unsigned tick) {
        static constexpr Run inputs[] = {
            {112, 1},       {16, 1, true},  {44, 1},        {20, 1, true},  {40, -1, true}, {45, 0},
            {21, -1},       {63, -1, true}, {7, 0},         {175, 1, true}, {15, -1},       {25, -1, true},
            {100, 0, true}, {130, 1},       {36, 1, true},  {9, 0},         {18, 0, true},  {18, 1, true},
            {18, -1},       {108, 1, true}, {9, 1},         {9, 1, true},   {27, 1},        {36, 1, true},
            {9, 1},         {45, 1, true},  {9, 1},         {81, 1, true},  {9, 1},         {117, 1, true},
            {9, 1},         {72, 1, true},  {24, 1},        {24, -1},       {156, 0, true}, {194, 0},
            {36, -1},       {24, -1, true}, {30, -1},       {48, 1},        {24, 0},        {60, 1, true},
            {5, 1},         {35, 1, true},  {70, 0, true},  {4, 0},         {39, 1, true},  {5, 0, false, 1},
            {20, -1},       {60, 0},        {69, 1, true},  {6, 1},         {18, 0, true},  {30, 1},
            {12, 1, true},  {6, -1, true},  {24, -1},       {6, 1},         {6, 1, true},   {24, 1},
            {42, 1, true},  {18, -1},       {6, -1, true},  {18, -1},       {6, 1},         {6, 1, true},
            {12, -1},       {6, 0},         {12, -1, true}, {6, -1},        {6, -1, true},  {30, 1},
            {6, 1, true},   {42, 1},        {24, 1, true},  {12, 0, true},  {30, 1},        {60, 1, true},
            {33, 1},        {40, 1, true}};
        return sprint<inputs>(tick);
    }
    static Controls eruptionRun(unsigned tick) {
        return tick < brigadeRunTicks ? brigadeRun(tick) : eruption(tick - brigadeRunTicks);
    }
    // Opening of the final castle through the first rotating room.
    // Stop after the second door, before the first burner.
    static constexpr unsigned mirrorTicks = 1450;
    static Controls mirror(unsigned tick) {
        static constexpr Run inputs[] = {{150, 1}, {25, 1, true}, {55, 1},
                                         {20, 1, true}, {40, 1}, {25, 1, true},
                                         {19, 1}, {16, 0, false, -1}, {230, 0},
                                         {40, 1}, {62, 0}, {24, 0, true},
                                         {16, 0}, {38, 1}, {24, 1, true},
                                         {6, -1}, {46, -1, true}, {8, -1},
                                         {36, -1}, {20, -1, true}, {148, 0},
                                         {92, 1}, {50, 0, false, -1}, {260, 0}};

        return sprint<inputs>(tick);
    }
    // Continue the opening replay through the castle's burner halls.
    static constexpr unsigned burnerTicks = mirrorTicks + 3580;
    static Controls burner(unsigned tick) {
        if (tick < mirrorTicks) {
            return mirror(tick);
        }
        static constexpr Run inputs[] = {{36, 1},
                                         {24, 1, true},
                                         {18, 1},
                                         {12, 1, true},
                                         {12, 1},
                                         {36, -1},
                                         {18, 1, true},
                                         {12, 1},
                                         {6, -1},
                                         {6, 1, true},
                                         {36, 1},
                                         {12, 1, true},
                                         {12, 1},
                                         {18, 1, true},
                                         {6, -1},
                                         {18, -1, true},
                                         {36, 1},
                                         {6, 1, true},
                                         {18, 1},
                                         {18, 1, true},
                                         {6, 1},
                                         {12, -1, true},
                                         {24, 1},
                                         {6, -1, true},
                                         {6, -1},
                                         {12, 1},
                                         {12, 1, true},
                                         {36, 1},
                                         {6, 1, true},
                                         {16, -1, true},
                                         {28, -1},
                                         {24, 1, true},
                                         {4, 1},
                                         {28, 1, true},
                                         {16, -1},
                                         {4, 1, true},
                                         {4, 1},
                                         {4, 1, true},
                                         {8, 1},
                                         {12, 1, true},
                                         {4, 1},
                                         {12, -1, true},
                                         {16, 0},
                                         {24, 1, true},
                                         {8, -1},
                                         {32, 1},
                                         {4, 0, false, -1},
                                         {232, 0},
                                         {12, 1, true},
                                         {28, 1},
                                         {16, 1, true},
                                         {4, 1},
                                         {4, -1},
                                         {24, 1},
                                         {12, 1, true},
                                         {44, -1},
                                         {12, -1, true},
                                         {16, -1},
                                         {8, 1},
                                         {24, 1, true},
                                         {44, 1},
                                         {12, 1, true},
                                         {4, 1},
                                         {20, 1, true},
                                         {132, 0},
                                         {4, -1, true},
                                         {12, -1},
                                         {8, 1},
                                         {60, -1, true},
                                         {4, 1, true},
                                         {4, 0, true},
                                         {8, 1},
                                         {4, 0, true},
                                         {24, -1},
                                         {4, 0, false, -1},
                                         {232, 0},
                                         {24, -1},
                                         {24, -1, true},
                                         {12, -1},
                                         {6, -1, true},
                                         {18, 0},
                                         {6, 1, true},
                                         {6, 0},
                                         {6, 1, true},
                                         {24, -1},
                                         {12, 1, true},
                                         {12, -1},
                                         {6, 0},
                                         {6, -1},
                                         {6, -1, true},
                                         {54, -1},
                                         {6, 1, true},
                                         {24, 1},
                                         {18, -1, true},
                                         {24, 0},
                                         {18, 0, true},
                                         {30, 0},
                                         {28, 0, true},
                                         {8, 1},
                                         {8, 0},
                                         {8, -1},
                                         {16, 1, true},
                                         {20, 1},
                                         {8, 1, true},
                                         {44, 1},
                                         {16, 0, false, 1},
                                         {6, 0, false, -1},
                                         {234, 0},
                                         {6, 1, true},
                                         {36, 1},
                                         {12, 1, true},
                                         {30, 1},
                                         {12, 1, true},
                                         {12, 1},
                                         {12, -1},
                                         {6, 0, true},
                                         {12, 1, true},
                                         {6, -1, true},
                                         {12, 1},
                                         {70, -1},
                                         {12, 0, true},
                                         {52, -1},
                                         {8, 0, true},
                                         {28, 1, true},
                                         {4, 0},
                                         {4, 1, true},
                                         {8, 0},
                                         {4, 1},
                                         {12, -1, true},
                                         {16, -1},
                                         {131, 0},
                                         {24, 1},
                                         {8, 1, true},
                                         {20, -1},
                                         {24, 1, true},
                                         {8, 1},
                                         {20, 0, true},
                                         {12, 1},
                                         {20, 1, true},
                                         {4, -1},
                                         {20, 0, true},
                                         {16, 1},
                                         {8, 1, true},
                                         {28, 0, true},
                                         {4, 1},
                                         {4, 1, true},
                                         {12, 0},
                                         {4, 1},
                                         {8, 0, true},
                                         {4, 1, true},
                                         {40, -1},
                                         {60, 1, true},
                                         {52, -1},
                                         {16, 1, true},
                                         {24, 0},
                                         {4, 0, true},
                                         {12, 1},
                                         {8, -1},
                                         {4, -1, true},
                                         {40, -1},
                                         {4, 0, true},
                                         {16, 1, true},
                                         {69, 0}};
        return sprint<inputs>(tick - mirrorTicks);
    }
    // Return to the lift, take the upper door and solve both maze sections.
    static constexpr unsigned mazeTicks = burnerTicks + 3120;
    static Controls maze(unsigned tick) {
        if (tick < burnerTicks) {
            return burner(tick);
        }
        static constexpr Run inputs[] = {{16, 1, true},
                                         {8, 1},
                                         {20, 1, true},
                                         {4, 1},
                                         {4, -1},
                                         {4, 1, true},
                                         {4, 1},
                                         {8, 1, true},
                                         {12, -1},
                                         {4, 1, true},
                                         {64, 1},
                                         {24, 1, true},
                                         {8, 1},
                                         {12, 0, true},
                                         {32, -1, true},
                                         {44, 1, true},
                                         {4, -1, true},
                                         {24, 0},
                                         {4, -1, true},
                                         {28, 0},
                                         {16, -1, true},
                                         {36, 1},
                                         {4, 1, true},
                                         {4, -1},
                                         {8, 1},
                                         {16, -1},
                                         {4, 1, true},
                                         {32, -1},
                                         {8, 1, true},
                                         {6, 0, false, -1},
                                         {230, 0},
                                         {6, -1, true},
                                         {30, -1},
                                         {30, 0, true},
                                         {44, -1},
                                         {10, 0, false, -1},
                                         {232, 0},
                                         {4, 1, true},
                                         {144, 1},
                                         {8, 0},
                                         {8, -1, true},
                                         {16, 1},
                                         {8, 1, true},
                                         {68, -1},
                                         {26, 0, true},
                                         {42, 1},
                                         {18, 1, true},
                                         {12, 1},
                                         {66, 1, true},
                                         {6, 0, false, -1},
                                         {234, 0},
                                         {6, 1, true},
                                         {60, 1},
                                         {6, 1, true},
                                         {42, 1},
                                         {132, 1, true},
                                         {24, 1},
                                         {30, 1, true},
                                         {24, 1},
                                         {6, 1, true},
                                         {36, 1},
                                         {24, 1, true},
                                         {12, 1},
                                         {12, 1, true},
                                         {30, 1},
                                         {6, 1, true},
                                         {18, 1},
                                         {36, 1, true},
                                         {24, 0, true},
                                         {20, 1},
                                         {56, 1, true},
                                         {21, -1},
                                         {4, 1},
                                         {17, 1, true},
                                         {2, 0, true},
                                         {1, 1, true},
                                         {130, 1},
                                         {4, 1, true},
                                         {28, 1},
                                         {12, 1, true},
                                         {16, 1},
                                         {20, -1},
                                         {4, 1},
                                         {24, -1, true},
                                         {2, -1},
                                         {8, -1, true},
                                         {76, 0},
                                         {1, 0, true},
                                         {50, 0, false, 1},
                                         {14, 0},
                                         {4, 0, true},
                                         {46, 0, false, 1},
                                         {8, 0},
                                         {22, 1},
                                         {38, -1},
                                         {8, -1, false, 1},
                                         {5, -1, true, 1},
                                         {2, -1, false, 1},
                                         {5, -1, true, 1},
                                         {2, -1, false, 1},
                                         {5, -1, true, 1},
                                         {3, -1, false, 1},
                                         {5, -1, true, 1},
                                         {19, -1},
                                         {6, 1},
                                         {24, 1, true},
                                         {12, 1},
                                         {6, 1, true},
                                         {42, 1},
                                         {68, 1, true},
                                         {28, -1},
                                         {20, 0}};
        return sprint<inputs>(tick - burnerTicks);
    }
    // Final castle. Enter the last door, jump onto the bridge, make
    // space for a run-up and vault both bosses onto the switch.
    static constexpr unsigned rescueTicks = mazeTicks + 2677;
    static Controls rescue(unsigned tick) {
        if (tick < mazeTicks) {
            return maze(tick);
        }
        static constexpr Run inputs[] = {{8, 0, false, -1}, {402, 1}, {24, 1, true}, {100, 1}, {779, 0},
                                         {52, -1},          {35, 1},  {14, 1, true}, {33, 1},  {40, 1, true}};
        return sprint<inputs>(tick - mazeTicks);
    }
    // Second World 8 tower. Follow the Snake Block past the firebars
    // and land three stomps in the masked boss fight.
    static constexpr unsigned snakeTicks = 9086, snakeRunTicks = eruptionRunTicks + snakeTicks;
    static Controls snake(unsigned tick) {
        static constexpr Run inputs[] = {{88, 1},        {8, -1},        {32, 1, true},
                                         {32, -1, true}, {48, 1, true},  {96, 0, true},
                                         {24, 1},        {8, 0, true},   {64, 1},
                                         {8, 1, true},   {48, 1},        {8, 1, true},
                                         {40, 1},        {80, 0},        {16, 1},
                                         {40, 1, true},  {40, 0, true},  {48, -1, true},
                                         {96, 0},        {88, -1, true}, {16, 1},
                                         {80, -1, true}, {8, 0},         {24, 0, true},
                                         {56, -1, true}, {16, 1, true},  {72, -1, true},
                                         {8, 0},         {16, 0, true},  {88, -1},
                                         {16, 1, true},  {32, -1},       {8, -1, true},
                                         {8, -1},        {104, 1},       {72, 1, true},
                                         {72, 0, true},  {32, 1, true},  {72, 0, true},
                                         {88, 1},        {56, 1, true},  {8, 1},
                                         {88, 1, true},  {8, 1},         {8, 1, true},
                                         {32, -1, true}, {8, 0},         {24, 1, true},
                                         {88, 0, true},  {32, -1, true}, {96, 0, true},
                                         {32, -1, true}, {24, 1, true},  {40, -1, true},
                                         {16, 1},        {58, -1},       {12, 1},
                                         {24, -1, true}, {6, 1},         {12, 1, true},
                                         {48, -1},       {128, 0},       {16, 1, true},
                                         {8, 1},         {24, 1, true},  {16, -1},
                                         {104, 1},       {8, 1, true},   {48, 1},
                                         {48, 0},        {24, 1, true},  {76, 0},
                                         {30, 1},        {80, 0},        {10, 0, true},
                                         {60, 0},        {50, -1},       {100, 0},
                                         {10, 1, true},  {10, -1},       {90, 0},
                                         {10, 1, true},  {20, 1},        {50, -1, true},
                                         {80, 0},        {10, -1, true}, {10, -1},
                                         {70, 1},        {40, 1, true},  {70, 0, true},
                                         {47, -1},       {72, 0},        {45, -1},
                                         {45, 1},        {9, -1},        {63, 1},
                                         {54, 1, true},  {63, 0, true},  {45, 1, true},
                                         {54, 0, true},  {36, 1},        {162, 0},
                                         {45, -1, true}, {45, 0},        {126, -1},
                                         {36, -1, true}, {9, 0},         {9, -1, true},
                                         {63, -1},       {6, -1, true},  {60, -1},
                                         {12, -1, true}, {24, 0},        {18, 0, true},
                                         {42, -1, true}, {30, 0},        {6, -1, true},
                                         {18, 0},        {48, 1, true},  {54, 0, true},
                                         {15, 1},        {65, 1, true},  {5, 1},
                                         {20, 0, true},  {5, 1, true},   {20, -1, true},
                                         {40, 0, true},  {60, 1},        {60, 0},
                                         {60, 1},        {35, 1, true},  {5, 1},
                                         {15, 1, true},  {10, 1},        {35, 1, true},
                                         {6, 1},         {18, 1, true},  {12, 1},
                                         {6, 1, true},   {12, 1},        {24, 1, true},
                                         {6, 1},         {6, 1, true},   {6, 1},
                                         {18, -1, true}, {54, 0, true},  {42, -1, true},
                                         {54, 0, true},  {48, -1, true}, {72, 0, true},
                                         {48, -1, true}, {66, 0, true},  {48, -1, true},
                                         {24, 1, true},  {42, 0, true},  {30, 1, true},
                                         {30, -1, true}, {36, 1, true},  {42, 0},
                                         {48, 1},        {30, -1},       {54, 1},
                                         {78, 0},        {48, 1},        {66, 0},
                                         {6, 0, true},   {84, 0},        {6, -1, true},
                                         {72, -1},       {18, 0, true},  {78, -1},
                                         {18, 0, true},  {78, -1},       {18, 0, true},
                                         {63, -1},       {65, -1, true}, {5, -1},
                                         {15, 1, true},  {10, 1},        {10, -1},
                                         {20, -1, true}, {30, -1},       {5, 0},
                                         {20, -1, true}, {15, 1},        {10, 0, true},
                                         {115, 1},       {15, 1, true},  {50, 1},
                                         {10, 1, true},  {25, 1},        {5, 1, true},
                                         {15, -1},       {240, 0, true}, {30, 1},
                                         {5, 1, true},   {45, 1},        {15, 1, true},
                                         {20, 1},        {45, 0},        {366, 0, false, -1},
                                         {60, 1, true},  {30, 1},        {10, -1, true},
                                         {33, 0},        {28, 1},        {8, 0, true},
                                         {24, -1}};
        return sprint<inputs>(tick);
    }
    static constexpr unsigned jumpingFishTicks = 3103;
    static constexpr unsigned vineRoomTicks = 3445;
    static Controls vineRoom(unsigned tick);
    static constexpr unsigned sandSpinTicks = 2971;
    static Controls sandSpin(unsigned tick);
    static constexpr unsigned cloudClimbTicks = 3450;
    static Controls cloudClimb(unsigned tick);
    static constexpr unsigned eelCrossingTicks = 9034;
    static Controls eelCrossing(unsigned tick);
    static constexpr unsigned wigglerTrailTicks = 2944;
    static Controls wigglerTrail(unsigned tick);
    static constexpr unsigned bombBridgesTicks = 3095;
    static Controls bombBridges(unsigned tick);
    static constexpr unsigned bombBatteryTicks = 2511;
    static Controls bombBattery(unsigned tick);
    static constexpr unsigned bombBatterySecretTicks = 4145;
    static Controls bombBatterySecret(unsigned tick);
    static constexpr unsigned turntableHouseTicks = 5488;
    static Controls turntableHouse(unsigned tick);
    static constexpr unsigned frameTowerTicks = 3867;
    static Controls frameTower(unsigned tick);
    static constexpr unsigned swingCastleTicks = 5189;
    static Controls swingCastle(unsigned tick);
    static constexpr unsigned thunderCastleTicks = 9514;
    static Controls thunderCastle(unsigned tick);
    static constexpr unsigned fingerHouseTicks = 3339, fingerSecretTicks = 2896;
    static Controls fingerHouse(unsigned tick);
    static Controls fingerSecret(unsigned tick);
    static constexpr unsigned skyPipesTicks = 4985;
    static Controls skyPipes(unsigned tick);
    static constexpr unsigned waveRideTicks = 6614;
    static Controls waveRide(unsigned tick);
    static constexpr unsigned steerTicks = 10170;
    static Controls steer(unsigned tick);
    static constexpr unsigned cloudRailsTicks = 6037;
    static Controls cloudRails(unsigned tick);
    static constexpr unsigned cloudRailsBonusTicks = 5676;
    static Controls cloudRailsBonus(unsigned tick);
    static constexpr unsigned skyRailsTicks = 8499;
    static Controls skyRails(unsigned tick);
    static constexpr unsigned stoneTowerTicks = 6410;
    static Controls stoneTower(unsigned tick);
    static constexpr unsigned skySpinTicks = 4595;
    static Controls skySpin(unsigned tick);
    static constexpr unsigned skyVineTicks = 4683;
    static Controls skyVine(unsigned tick);
    static constexpr unsigned skyVineSecretTicks = 3358;
    static Controls skyVineSecret(unsigned tick);
    static constexpr unsigned vineWheelsTicks = 4159;
    static Controls vineWheels(unsigned tick);
    static constexpr unsigned deepSwampTicks = 7014;
    static Controls deepSwamp(unsigned tick);
    static constexpr unsigned swampRideTicks = 3794;
    static Controls swampRide(unsigned tick);
    static constexpr unsigned swingPathTicks = 3771;
    static Controls swingPath(unsigned tick);
    static constexpr unsigned brickRunTicks = 5120;
    static Controls brickRun(unsigned tick);
    static constexpr unsigned pulseCapsTicks = 1901;
    static Controls pulseCaps(unsigned tick);
    static constexpr unsigned iceFieldsTicks = 3678;
    static Controls iceFields(unsigned tick);
    static constexpr unsigned spinRiverTicks = 2877, spinRiverSecretTicks = 2943;
    static Controls spinRiver(unsigned tick);
    static Controls spinRiverSecret(unsigned tick);
    static constexpr unsigned sharkTicks = 5518;
    static Controls sharks(unsigned tick);
    static constexpr unsigned striderTicks = 3656;
    static Controls striders(unsigned tick);
    static Controls jumpingFish(unsigned tick);
    static constexpr unsigned pipeMazeTicks = 1871;
    static Controls pipeMaze(unsigned tick);
    static constexpr unsigned warpTicks = 726;
    static Controls warp(unsigned tick);
    static constexpr unsigned spareWarpTicks = 786;
    static Controls spareWarp(unsigned tick);
    static constexpr unsigned rescueRunTicks = snakeRunTicks + rescueTicks;
    static Controls rescueRun(unsigned tick) {
        return tick < snakeRunTicks ? snakeRun(tick) : rescue(tick - snakeRunTicks);
    }
    static Controls snakeRun(unsigned tick) {
        return tick < eruptionRunTicks ? eruptionRun(tick) : snake(tick - eruptionRunTicks);
    }
    static Controls morayRun(unsigned tick) {
        return tick < crusherTowerRunTicks ? crusherTowerRun(tick) : moray(tick - crusherTowerRunTicks);
    }
    static Controls crusherTowerRun(unsigned tick) {
        return tick < cisternRunTicks ? cisternRun(tick) : crusherTower(tick - cisternRunTicks);
    }
    static Controls cisternRun(unsigned tick) {
        return tick < graveyardRunTicks ? graveyardRun(tick) : cistern(tick - graveyardRunTicks);
    }
    static Controls graveyardRun(unsigned tick) {
        return tick < tankRunTicks ? tankRun(tick) : graveyard(tick - tankRunTicks);
    }
    // World 5 Castle, first room only. Stop at the door before the boss fight.
    static constexpr unsigned iceGateTicks = 1750;
    static Controls iceGate(unsigned t) {
        static constexpr Run hall[]{
            // Jump between the moving plants on the belts.
            {40, 1},
            {50, 1, true},
            {10, 1},
            {70, 1, true},
            {130, 1},
            {20, 1, true},
            {90, 1},
            {30, -1, true},
            {10, 1},
            {130, 1, true},
            {10, 1},
            {60, 1, true},
            {50, 1},
            {150, 1, true},
            {10, 1},
            {40, 1, true},
            // Drop to the lower belt and run beneath the jump board.
            {10, -1},
            {10, 1, true},
            {80, 1},
            {20, 1, true},
            {10, 1},
            // Cross the checkpoint and enter the ice passage.
            {70, 1, true},
            {10, 1},
            {10, 1, true},
            {40, 1},
            {20, 1, true},
            {90, 1},
            {40, 0, true},
            {10, 1},
            {140, 1, true},
            // Clear the large plant and land by the boss door.
            {10, 1},
            {110, 1, true},
            {10, 1},
            {50, 1, true},
            {10, -1},
            {50, 1, true},
            {30, 1},
            {20, -1},
        };
        return sprint<hall>(t);
    }
    // World 5 Ghost House, from the alternate shaft's standing
    // entrance. Ride the drop, then jump left to the secret door.
    static constexpr unsigned shaftTicks = 2786;
    static Controls shaft(unsigned tick) {
        if (tick < 1805) {
            return {0, true};
        }
        if (tick < 1872) {
            return {-1, true, true};
        }
        if (tick < 2100) {
            return {0, true, false, -1};
        }
        return {1, true, tick >= 2300};
    }
    static Controls benchmark(unsigned tick) {
        // Same inputs as play/benchmark.py starting at frame 4200.
        return {1, true, tick >= 35 && (tick - 35) % 66 < 30};
    }
};

struct Body {
    // Fixed12, centre of feet, positive Y down in course space.
    static constexpr int unit = 4096;
    int x = 0, y = 0, vx = 0, vy = 0;
    bool grounded = false;
    int column() const {
        return x >> 12;
    }
    int row() const {
        return y >> 12;
    }
};

// One cycle lasts 128 updates. Samples are spaced one eighth of a
// cycle apart, so the second half is the negation of the first.
struct WaveFloor {
    std::uint8_t phase = 0;
    void advance() {
        phase = (phase + 1) & 127;
    }
    std::array<std::int16_t, 4> samples() const;
    int height(unsigned point) const;
    int heightAt(int offset) const;
    bool land(Course::Spawn origin, const Body &before, Body &body) const;
};

enum class Form { Small, Super, Fire, Mega, Mini = 4, Shell = 5 };
constexpr bool largeBody(Form form) {
    return form == Form::Super || form == Form::Fire || form == Form::Shell || form == Form::Mega;
}
enum class Reward { None, Mushroom, Flower, Star, Life, Coin, Boo, Mini, Shell, Mega };

// A_jiku rotates about one pivot. The four platform centres are
// quarter turns of a single radius vector, all in fixed12 pixels.
struct WheelLift {
    Course::Wheel hub;
    bool active = false;
    std::uint16_t angle = 0;
    std::array<std::int16_t, 2> turn{Body::unit, 0};
    int travel = 0, velocity = 0, rider = -1;
    int rise = 0, phase = 0;
    void roll();
    unsigned arms() const {
        return hub.river ? 3 : 4;
    }
    std::array<int, 2> riverOffset(unsigned arm) const;
    std::array<int, 2> offset(unsigned arm) const {
        if (hub.river) {
            return riverOffset(arm);
        }
        int radius = hub.rolling ? 32 : 96;
        int dx = radius * turn[0], dy = -radius * turn[1];
        switch (arm) {
            case 0:
                return {dx, dy};
            case 1:
                return {-dy, dx};
            case 2:
                return {-dx, -dy};
            default:
                return {dy, -dx};
        }
    }
};

// JumpStep's top joint is twelve pixels above its base joint at rest.
// The player follows the previous draw's joint, one tick behind the mesh.
struct JumpBoard {
    unsigned timer = 0;
    bool held = false, boosted = false;
    std::uint8_t catchTimer = 0;
    int scale() const {
        // A catch sets up the 17-tick countdown on the following step.
        int compression = int(timer) + 1;
        if (compression >= 12) {
            return Body::unit - (17 - std::min(compression, 17)) * 0x2cc;
        }
        if (compression >= 7) {
            return 0x200;
        }
        return compression >= 3 ? 0x200 + (6 - compression) * 0x380 : Body::unit;
    }
};

struct ToggleBlock {
    Course::Toggle origin;
    int offset = 0, velocity = 0, scale = Body::unit;
    bool down = false;
    // Lift switches always have a nonzero event mask. The roulette
    // block reuses their collision probes without toggling an event.
    bool roulette() const {
        return !origin.flag;
    }
    std::uint8_t iconTick = 0;
    Reward prize(bool mini) const {
        constexpr Reward row[] = {Reward::Mushroom, Reward::Flower, Reward::Star, Reward::Shell};
        return mini && iconTick >= 30 ? Reward::Mini : row[iconTick / 10];
    }
    void advance();
};

struct SquareLift {
    Course::Square hub;
    int pause = -1;
    int scale = Body::unit, amplitude = 0;
    unsigned wave = 0;
    std::uint16_t angle = 0;
    std::array<std::int16_t, 2> turn{Body::unit, 0};
};

// Only the wave is delayed along the body. All 29 segments translate together.
struct PathWiggler {
    static constexpr int count = 29;
    static constexpr int kind(int i) {
        return i == 0 ? 0 : i == count - 1 ? 4 : i % 4 ? i % 4 : 2;
    }
    static constexpr int offset(int i) {
        // The head spans 50 pixels. The repeating spacings are 48, 46, 46, 46.
        return i ? 50 + 46 * (i - 1) + 2 * ((i + 2) / 4) : 0;
    }
    int x = 0, speed = 0, delay = 0, angle = 0, wave = 0;
    unsigned age = 0, point = 0;
    std::array<std::uint8_t, count * 8> history{};
    void advance(const std::vector<Course::WavePoint> &path);
    int shift = 0;
    int height(int i, unsigned previous = 0) const;
    bool carry(Body &body, int floor) const;
};

struct ShiftingLift {
    int x = 0, y = 0, angle = 0;
    int steering = 0;
    unsigned downTicks = 0, diveCooldown = 0;
    int bottom = 0;
    bool started = false, stopped = false;
    std::array<std::int16_t, 2> turn{Body::unit, 0};
    void advance(int offset, bool ceiling, bool blocked, bool dive, int limit);
    unsigned pose() const {
        return !started || stopped ? 0 : 2 + steering + (downTicks ? 3 : 0);
    }
};

struct MovingLift {
    Course::Lift origin;
    bool active = false, returning = false, started = false;
    std::uint8_t pause = 0;
    int offset = 0, carry = 0, previousTop = 0;
    const Course::LiftTrack *track = nullptr;
    // Stream emitters share one phase across all their platforms.
    int left() const;
    int top(int index = 0) const;
    int count() const {
        return origin.axis == Course::Lift::Stream ? 3 : 1;
    }
    int advance();
};

struct Bellows {
    int height = 32 * Body::unit;
    int pressure = 0, stroke = 0, corkRise = 0;
    unsigned remaining = 0, flight = 0;
    bool lowering = false, rising = false, diving = false, dropping = false;
    int rim() const {
        return 48 * Body::unit + ((pressure / 2 + 16) & ~31);
    }
    void advance(bool contact, bool pound);
};

struct PathScroll {
    struct Axis {
        int pos = 0, velocity = 0, target = 0, step = 0;
        void advance(int limit);
    };
    Axis x, y;
    unsigned segment = 0;
    void select(std::span<const Course::ScrollPoint> points);
    void advance(const Course &room);
};

struct PipePlant {
    Course::PlantRim rim;
    int cycle = -2, yaw = -0x4000;
    std::uint8_t exposed = 62;
    bool defeated = false;
    int extension() const;
};

struct CloudRider {
    enum Phase { Absent, Growing, Following, Leaving, Falling, Empty, Carrying };
    Phase phase = Absent;
    Body body{};
    int target = 0x2000, acceleration = 0x120;
    int turns = 0, age = 0, animation = 0, delay = 0, viewX = 0;
    int yaw = 0;
    bool throwing = false;
    // A projectile separates the falling enemy from the rideable cloud.
    struct Fall {
        int x = 0, y = 0, vy = 0, yaw = 0;
    } fall;
    static constexpr int lifetime = 0x1e000, warning = 0x2280;
    int remaining = lifetime;
    unsigned blink = 0;
    bool countDown();
    void remove();
    // JugemCreator limits the number of simultaneous Spinies.
    struct Shell {
        Body body{};
        enum State { Inactive, Thrown, Walking } state = Inactive;
        unsigned age = 0;
    };
    std::array<Shell, 4> shells{};
    int scale() const {
        return std::min(Body::unit, 1 + age * 0x20);
    }
    Body held() const;
};

// AdvanceRandomState folds the carry and high half into the low word.
struct CourseRandom {
    unsigned state;
    unsigned advance() {
        std::uint64_t next = std::uint64_t(state) * 0x19660d + 0x3c6ef35f;
        state = unsigned(next + (next >> 32));
        return state;
    }
    unsigned choose(unsigned count) {
        return ((advance() & 0x7fff) * count) >> 15;
    }
};

struct WaterCurrent {
    Course::Current origin;
    // One bubble every 16 ticks, each lasting 40. Retain only the
    // random choices. The render path samples the flight by age.
    struct Bubble {
        std::uint8_t column, drift;
    };
    std::array<Bubble, 3> bubbles{};
    std::uint8_t driftTicks = 0;
    bool ready = false;
    unsigned age = 0;
    void advance(CourseRandom &random);
    unsigned count() const {
        unsigned t = (age & 15) + driftTicks;
        return std::min(age / 16, t >= 40 ? 0u : 1 + (39 - t) / 16);
    }
    bool inRange(Course::ViewOrigin view) const;
    bool visible(int x, int y) const {
        // Cull the entire plume before projecting a bubble. The initial
        // offset plus flight reaches <82 pixels, with up to 19 more
        // pixels of upward drift. Include sway and the sprite radius.
        using C = Course::Current;
        if (origin.horizontal()) {
            int dx = origin.direction == C::Right ? x : 256 - x;
            return y > -17 && y < 192 + 17 && dx > -86 && dx < 256 + 4;
        }
        int dy = origin.direction == C::Down ? y : 192 - y;
        return x > -17 && x < 256 + 17 && dy > -105 && dy < 192 + 4;
    }
    Body particle(unsigned index, unsigned ticks) const;
};

struct ScatterCoin {
    Body body;
    unsigned short age = 0;
    unsigned char landings = 0;
    bool entering = false;
    bool visible() const;
};

struct MovingCoin {
    Body body;
    unsigned age = 0;
    bool horizontalFirst = false, trail = false;
};

struct CheepChomp {
    // The original spends 120 updates in the hidden death state.
    static constexpr unsigned lostTicks = 120;
    enum Phase { Waiting, Patrol, Pursue, Bite, Glide, Swallow, Lost } phase = Waiting;
    Body body;
    int center = 0, pitch = 0, yaw = 0;
    int aimX = 0, aimY = 0, speed = 0;
    unsigned frame = 0, hold = 0, timer = 0; // Half frames, hold updates, phase countdown.
    bool left = false, patrolLeft = false, rising = false;
    bool touched = false, inMouth = false, caught = false, hidden = false;
    bool biting() const {
        return phase == Bite || phase == Swallow;
    }
    void patrol(unsigned ticks);
    void chase(const Body &player, bool lockAim);
    void turn();
};

// ov108 Crasher uses four clips across six live movement states.
// Keep the fixed-point clock independent of velocity during a punch.
struct Broozer {
    enum State : std::uint8_t { Dormant, Patrol, Turn, Look, Jump, Charge, Stunned, Falling, Gone } state = Dormant;
    enum Clip : std::uint8_t { Walk, Wait, Hurt, Punch } clip = Walk;
    static constexpr unsigned length[]{40, 60, 21, 40};
    static constexpr int scale = 0xc00;
    bool left = false, rotating = false;
    Body body{};
    int centre = 0, yaw = 0, frame = 0, speed = 0;
    std::uint8_t timer = 0, scan = 0, delay = 0, pause = 0, hits = 0, contactWait = 0;
    bool visible() const {
        return state != Dormant && state != Gone;
    }
    void start(State next, CourseRandom &random);
    bool rotate();
    void animate();
};

struct Pumpkin {
    Body body;
    enum State : std::uint8_t { Dormant, Walking, Turning, Defeated } state = Dormant;
    static constexpr unsigned frames = 30;
    std::uint8_t frame = 0, pulse = 0, contactWait = 0;
    bool cracked = false;
    std::int16_t yaw = 0, scale = Body::unit;
    bool active() const {
        return state == Walking || state == Turning;
    }
    void turn();
    void animate();
};

struct Boo {
    Body body;
    int bob = 0;
    std::int8_t facing = 1, targetOffset = 0;
    std::uint8_t phase = 0, stop = 0, turn = 0, frame = 0, pose = 0;
    enum State : std::uint8_t { Dormant, Emerging, Active, Defeated } state = Dormant;
    bool rotating = false;
    void advance(const Body &player, int direction, int center);
    int drawY() const {
        return body.y - bob;
    }
};

// A solitary Gesso has no followers. Its head is the only collider
// and draw position, so it needs no history of the last 48 positions.
struct Blooper {
    Body body;
    enum Motion : unsigned char { Rise, Sink, Rest };
    Motion motion = Sink;
    unsigned char halfFrame = 0, sinkTimer = 18, riseTimer = 32, rises = 0;
    std::uint16_t source = 0;
    int scaleY = Body::unit;
    int targetX = 0;
    static constexpr unsigned frames[] = {19, 18, 14};
    unsigned frame() const {
        return halfFrame / 2;
    }
};

// WaterlandUzu waits for its narrow activation rectangle to enter
// the LCD. Only the full-size phase can exert a force.
struct Whirlpool {
    Course::WhirlpoolSpawn at;
    enum Phase { Waiting, Pulling, Shrinking, Resting, Growing } phase = Waiting;
    static constexpr int full = 0x1200;
    int scale = full;
    unsigned timer = 0, age = 0;
    void advance(Course::ViewOrigin view);
    bool active() const {
        return phase == Waiting || phase == Pulling;
    }
    std::array<int, 2> pull(const Body &player) const;
};

// PukupukuCreator kind 1 uses distance and a timeout, independently
// of the two-child limit on the ordinary schools in World 3.
struct ChaseSchool {
    int previousX = 0, travel = 0;
    unsigned timer = 8, runs = 0, delay = 0;
    int lastColumn = -1, lastRow = -1;
    bool pending = false;
};

struct FishSchool {
    unsigned timer = 8, previousRow = 0xff;
};

// One slot per placement or creator zone. Reuse it across emergence,
// jumps and retirement without allocating in the update or draw loop.
struct SurfaceFish {
    enum Phase { Waiting, Swim, Dive, Rise, Jump, Gone };
    Body body;
    Phase phase = Waiting;
    int target = 0, saved = 0, angle = 0;
    unsigned age = 0, timer = 0, turns = 0;
    bool leaving = false;
    bool visible() const {
        return phase != Waiting && phase != Gone;
    }
    void aim(int step);
};
struct Fish {
    Body body;
    unsigned age = 0;
    int angle = 0;
    bool large = false, rising = false;
    unsigned school = 0; // One-based zone index. Placed fish have no owner.
    enum Phase : std::uint8_t { Ordinary, Cruise, Homing, Turning } phase = Ordinary;
    bool left = false;
    unsigned delay = 0;
    void bob(unsigned ticks);
    void pursue(unsigned ticks, const Body &player);
    void advance(unsigned ticks, const Body &player);
};
struct Snailicorn {
    enum Phase { Dormant, Wait, Patrol, Turn, Aim, Jump, Charge, Brake, Slide, Recover, Gone } phase = Dormant;
    Body body;
    int direction = 1, yaw = 0, landingSpeed = 0, drag = 0;
    unsigned timer = 0, delay = 0, hold = 0, animation = 0, clip = 0, range = 144;
    bool icy = false, blocked = false, resumeTurn = false;
};
struct SpikyBeetle {
    Body body;
    int headX, headY, side, direction;
    int turn = 0, progress = 0;
    int centerX = 0, centerY = 0;
    std::array<std::int16_t, 2> rotation{};
    unsigned frame = 0, pause = 0;
    size_t spawn;
    void reverse();
};
struct Swooper {
    enum Phase { Waiting, Dive, Turn, Rise, Gone } phase = Waiting;
    Body body;
    int facing = 1, pitch = 0x8000;
    std::uint16_t yaw = 0x8000;
    unsigned animation = 0; // quarter frames
    void advance(const Body &player);
};

struct GroundPlant {
    static constexpr int attackFrames = 100, cycleFrames = attackFrames + 12, fireFrame = 58;
    Body base;
    int age = -1;
    std::int16_t yaw = 0;
    bool defeated = false, giant = false, shooting = false;
    unsigned hits = 0;
    void advance(int column, int centerRow);
};

struct Kabomb {
    enum Phase { Waiting, Walk, Turn, Jump, Run, Stand, Rise, Burst, Defeated, Gone };
    Body body{};
    Phase phase = Waiting;
    int facing = -1;
    unsigned age = 0, fuse = 0, cooldown = 0;
    bool lit() const {
        return fuse || phase == Rise || phase == Burst;
    }
    void ignite();
};

// WYougan reuses its ten slots for the background spray and the
// falling rocks. No per-frame allocations or unbounded projectiles.
struct Eruption {
    enum Phase { Quiet, Spray, Delay, Rain } phase = Quiet;
    struct Rock {
        Body body{};
        int turn = 0, scale = 0;
        bool active = false;
    };
    std::array<Rock, 10> rocks{};
    CourseRandom random{};
    unsigned sequence = 0, timer = 0, count = 0, remaining = 0, pattern = 0, kinds = 0;
    bool fast = true;
    // The decorative spray follows BG3. Rain collides in world space.
    Course::ViewOrigin launch{};
    static Course::ViewOrigin background(const Course &course, Course::ViewOrigin view) {
        const auto &layer = course.terrain.layers[1];
        int line = layer.offset + (((view.y - int(layer.bottomCameraY)) * int(layer.verticalRate)) >> 12);
        int scroll = ((view.x - int(layer.left)) * int(layer.rows[line & 511].horizontalRate)) >> 12;
        return {view.x - scroll, view.y - line};
    }
};
struct BoomerangBro {
    struct Shot {
        Body body{};
        int direction = 0;
        unsigned age = 0;
        std::int16_t angle() const {
            return std::int16_t(direction * int((age + 4) & 31) * 0x800);
        }
        void advance();
    };
    // Two throws per cycle. Both can be in flight during the turn.
    std::array<Shot, 2> shots{};
    Body body{};
    int facing = -1;
    unsigned age = 0;
    bool defeated = false, contact = false;
};

struct Blockhopper {
    Course::Hopper origin;
    Body body{};
    bool active = false, crouch = false, removed = false;
};

struct SpikedEnemy {
    Course::SpikedSpawn origin;
    Body body;
    bool active = false, defeated = false;
    unsigned age = 0;
    int facing = 0;
    int segmentX(int i) const;
    int segmentY(int i) const;
    int turn(int i) const;
};

// CloudPlatform uses two extra control points for the rounded ends.
// Store positive sink distances from the resting surface in fixed12.
struct CloudPlatform {
    static constexpr unsigned maxSpans = 34;
    std::array<int, maxSpans + 2> floor{}, draw{};
    std::uint64_t changed = 0;
    bool advance(const Course::CloudSpan &, Body &, const Body &before, bool diving);
};

struct SwingPlatform {
    int x = 0, y = 0; // fixed12 pivot, positive Y down
    int angle = 0, speed = 0, amplitude = 0;
    std::uint16_t phase = 0, wheel = 0;
    int step = 0, direction = 0, pause = 0;
    bool occupied = false;
    void reset(const Course::Swing &at);
    void advance(const Course::Swing &at, const Body *rider, Controls input);
};

struct Seesaw {
    // Pivot in pixels, signed DS angle units and fixed12 cosine/sine.
    Course::Spawn pivot;
    int angle = 0, speed = 0, acceleration = 0;
    std::array<std::int16_t, 2> turn{4096, 0};
    bool active = false;
    void advance(int riderSide);
};

std::array<std::int16_t, 2> fixedTurn(std::uint16_t angle);

struct LaunchPad {
    Course::Spawn top;
    int depression = 0, timer = 0;
    std::int16_t angle = 0;
    int speed = 0, ramp = 0;
    bool returning = false, occupied = false, driving = false;
};

struct Spring {
    int x, y, height; // pixels
    int left, right; // fixed12 attachment limits
    int amplitude = 0, displacement = 0; // fixed12
    std::uint16_t angle = 0;
    bool catches(int position, int before, int after) const {
        int top = y * Body::unit;
        return before <= top && after >= top && position >= left && position < right;
    }
};

struct Pulley {
    explicit Pulley(Course::Pulley spawn);
    Course::Pulley origin;
    int offset, limit, speed = 0, fall = 0, fallSpeed = 0; // fixed12
    std::uint16_t angle = 0;
    enum Phase { Idle, Delay, Moving, Warning, Falling } phase = Idle;
    int timer = 0;
    int previousRider = -1;
    bool previousLeft = false;
    struct Platform {
        int angle = 0, amplitude = 0;
        std::uint16_t wave = 0;
        std::array<std::int16_t, 2> turn{4096, 0};
        bool shaking() const {
            return amplitude || angle;
        }
        void shake(bool left);
        void advance();
    } platforms[2];
    int length(int side) const {
        return side ? limit - offset : offset;
    }
    int top(int side) const {
        return origin.y * Body::unit + length(side) + fall;
    }
    void advance(int rider, bool left);
};

struct Tightrope {
    explicit Tightrope(Course::Rope origin);
    Course::Rope origin;
    int angle, along, rise; // current bend, fixed12 relative to the left pin
    int sag = -8 * Body::unit, speed = 0, drag = 0;
    unsigned turns = 0;
    bool loaded = false;
    int lineHeight(int distance) const;
    unsigned advance(const Body *rider);
};

struct LavaBubble {
    Course::Spawn origin;
    int y = 0, vy = 0;
    unsigned wait = 0, frame = 0, image = 0;
    bool active = false;
    struct Spark {
        int x, y;
        unsigned age = 12;
    };
    std::array<Spark, 3> trail{};
    unsigned nextSpark = 4;
    void advance(int surface, unsigned &random);
};

struct MovingStone {
    int x = 0, y = 0; // current top left, fixed12
    int phase = -1, adjustment = 0, shift = 0;
    int pause = 0; // Remaining phases at this endpoint.
    void advance(const Course::Stone &stone, unsigned tick) {
        // Keep collision live during a dwell without resampling the path.
        // A stone re-entering the window must resynchronize first,
        // even if it left while paused.
        if (phase >= 0 && pause) {
            --pause;
            ++phase;
        } else {
            travel(stone, tick);
        }
    }

private:
    void travel(const Course::Stone &stone, unsigned tick);
};

// Stationary Battan uses two clamped clips played at half speed.
// IsAtEnd is tested before advancing the counter on each update.
struct Whomp {
    static constexpr int jumpFrames = 14, riseFrames = 47;
    enum Phase : unsigned char { Waiting, Jump, Tilt, Down, Rise, Broken };
    Phase phase = Waiting;
    unsigned short tick = 0;
    int offset = 0, vy = 0;
    void advance(int distance);
    bool solid() const;
    int pose() const;
    int drawOffset() const;
    int pitch() const;
    static constexpr int tiltSteps = 16, riseSteps = 64;
    static constexpr int tiltBase = 1 + jumpFrames, flat = tiltBase + tiltSteps - 1;
    // Two extra flat poses for the yaw wobble. After the rise reaches
    // vertical the remaining clip frames can again be shared in pairs.
    static constexpr int riseBase = flat + 3, poseCount = riseBase + riseSteps + riseFrames - riseSteps / 2;
};

// The large Battan walks on a level platform, turns at gaps and
// changes speed without restarting its half-frame walk counter.
struct WhompPatrol {
    static constexpr unsigned walkFrames = 48;
    enum State : unsigned char { Hidden, Walk, Turn, Chase, Attack };
    State state = Hidden;
    Whomp motion;
    int x = 0, yaw = 0;
    unsigned walk = 0, steps = 0;
    bool left = false, chaseAfterTurn = false;
    void start(int origin, int playerX);
    int velocity() const;
    void advance(int playerX, bool edge);
};

struct DryBones {
    Body body;
    int direction = 0;
    unsigned turn = 0, age = 0, down = 0;
    // Large Karon shakes its head on a normal stomp. The last
    // oscillation restores the interrupted walk or turn.
    std::int16_t mNodeAngle = 0;
    std::uint8_t mNodeAngleIndex = 12;
    bool removed = false;
    bool shaking() const {
        return mNodeAngleIndex < 12;
    }
    static constexpr int increment = 0x80, limit = 0x1000;
    static constexpr unsigned shakePoses = 2 * limit / increment + 1;
    unsigned shakePose() const {
        return (mNodeAngle + limit) / increment;
    }
    void advanceShake();
};

// PulsingMushroom::EnterStateByCyclePosition. All caps share the course clock.
// Quivering changes the rendered cap without moving its walkable surface.
struct PulseFrame {
    static constexpr unsigned period = 348;
    static constexpr unsigned count = period * 2;
    static unsigned index(unsigned settings, unsigned tick) {
        return (settings & 0x100 ? period : 0) + (tick + (settings & 0x10 ? period / 2 : 0)) % period;
    }
    int halfWidth, drawExtra, thickness;
    static const PulseFrame &at(unsigned index);
};

// Fixed12, with upward heights measured from a stationary stem base.
struct RideHeightMushroom {
    explicit RideHeightMushroom(Course::Mushroom spawn);
    int x, base, halfWidth, start, ridden;
    int mHeight, mHeightSpeed = 0, top, previousTop;
    bool engaged = false;
    bool rising() const {
        return ridden > start;
    }
    int width() const {
        return halfWidth >> 15;
    }
    void advance(bool rider, bool touched);

private:
    struct PlaneVector {
        int mX, mY;
    };
    void RefreshLines(const PlaneVector *center, int offset) {
        top = base - center->mY - offset;
    }
    void AdvanceHeightToward(int target);
};

struct RockingMushroom {
    explicit RockingMushroom(Course::Mushroom spawn);
    int x, base, height, halfWidth; // fixed12
    // Walkers step on the old surface after the player has moved it.
    int previousHeight = 0, previousX = 0;
    std::int16_t previousAngle = 0;
    int spawnY;
    unsigned width, texture;
    std::array<std::int16_t, 2> turn{4096, 0};
    int angle = 0;
    bool active = false;
    bool inRange(int viewX, int viewY = 0, bool gliding = false, int rightMargin = 320) const {
        int offset = (x >> 12) - viewX;
        if (gliding) {
            // Alternate camera follow widens the actor creation area.
            // Test the course object row, not the moving cap.
            return offset >= -320 && offset <= 624 && (active || spawnY <= viewY + 400);
        }
        return offset >= -320 && offset <= 256 + rightMargin;
    }
    void advance(bool occupied = false);
    void reset();
    bool moving() const {
        return travel.speed && rocking;
    }
    void advanceTravel(CourseRandom &random);
    void reverse() {
        travel.velocity = -travel.velocity;
    }

private:
    void refresh();
    int waveStep, angleAmplitude, heightAmplitude, minimum;
    std::uint16_t phase = 0;
    bool waitForRider, rocking;
    struct Travel {
        int home, speed, velocity, fullHeight, fullAngle;
        unsigned char cycle;
        bool positive;
    } travel{};
};

struct Item {
    Body body;
    Reward kind;
    int rise; // distance still inside the source block
    unsigned age = 0;
    bool pending = false;
    bool flung = false;
    // A bonus mushroom and a released item share the active movement state.
    enum class Motion : std::uint8_t { Standard, Hover, FindAir, Fall, Active };
    Motion motion = Motion::Standard;
    bool downward = false; // emerge beneath a ground-pounded hanging block
    std::array<float, 2> scale() const;
};

struct Koopa {
    enum class Phase : std::uint8_t {
        Walk,
        Turn,
        Rest,
        Slide,
        Hop,
        Reverse,
        Vertical,
        Horizontal,
        Flipped,
        Ceiling,
        Drop,
        Carried
    };
    Body body;
    bool red;
    int direction;
    Phase phase = Phase::Walk;
    std::uint8_t flightHold = 0, flightFrame = 0;
    std::int8_t turnDirection = 0;
    unsigned age = 0;
    std::uint8_t grace = 0, chain = 0;
    bool playerKick = false;
    std::int16_t flightStep = 0;
    std::int16_t capAngle = 0;
    std::uint8_t dance = 0;
    bool afterPlayer = false, buzzy = false;
    void startFlight(int sign, bool accelerate);
    void advanceFlight();
    bool winged() const {
        return phase == Phase::Hop || phase == Phase::Reverse || flying();
    }
    bool flying() const {
        return phase == Phase::Vertical || phase == Phase::Horizontal;
    }
};

struct StarCoin {
    enum class Phase : unsigned char { Spin, Rise, Hold, Fall };
    Course::StarCoin spawn;
    int y, vy = 0; // fixed12, positive down
    Phase phase = Phase::Spin;
    bool shellContact = false, remembered = false;
    unsigned turn = 0, hold = 0;
};

struct Bump {
    Body body;
    int homeY;
    Reward reward;
    std::uint16_t result;
    bool brick;
    bool entering = true;
    bool bonus = false;
    // Signed step plus one, zero for an ordinary vertical bump.
    std::int8_t orbit = 0;
    std::array<std::int16_t, 2> turn() const;
    Body pose() const;
};

// A single player clock drives the held object and the follow-through
// after release. Frame counts are from the A2DE joint animation banks.
struct CarryMotion {
    enum Phase : std::uint8_t { None, Pickup, Hold, Paddle, Throw, SwimThrow };
    static constexpr unsigned pickupStart = 6, pickupEnd = 16, waitFrames = 75, walkFrames = 60;
    static constexpr unsigned paddleFrames = 19, throwFrames = 30, swimThrowFrames = 35;
    Phase phase = None;
    std::uint8_t tick = 0;
    std::int8_t facing = 0; // locked only during a throw
    void begin(bool swimming, bool stationary) {
        phase = swimming ? Paddle : stationary ? Pickup : Hold;
        tick = 0;
        facing = 0;
    }
    void advance(bool swimming);

    // A2DE stores one joint key every two animation frames. Select
    // the same key for contact in a headless simulation and for drawing.
    template <class T> struct Clips {
        template <unsigned frames> using Clip = std::array<T, (frames + 1) / 2>;
        Clip<pickupEnd - pickupStart> pickup;
        Clip<waitFrames> wait;
        Clip<walkFrames> walk;
        Clip<throwFrames> toss;
        Clip<paddleFrames> paddle;
        Clip<swimThrowFrames> swimToss;
    };

    template <class T> const T &key(const Clips<T> &clips, unsigned stride, bool moving) const {
        switch (phase) {
            case Pickup:
                return clips.pickup[tick / 2];
            case Paddle:
                return clips.paddle[tick / 2];
            case Throw:
                return clips.toss[tick / 2];
            case SwimThrow:
                return clips.swimToss[tick / 2];
            default:
                // Level-ground CARRY_WALK advances 1.5 frames per pixel.
                return moving ? clips.walk[stride * 3u / (4 * Body::unit) % clips.walk.size()] : clips.wait[tick / 4];
        }
    }
};

struct PlayerHands {
    struct Offset {
        int x, y;
    };
    CarryMotion::Clips<Offset> clips;
    Offset fire;
};

// FIRE_AT stores a joint key every four frames. A nonzero facing
// marks an active attack, including the follow-through after launch.
struct FireAttack {
    static constexpr unsigned frames = 20, step = 4;
    std::uint8_t frame = 0;
    std::int8_t facing = 0;
    unsigned key() const {
        return frame / step;
    }
};

struct GroundPound {
    enum class Phase { None, Flip, Halt, Dive, Break, Land };
    Phase phase = Phase::None;
    unsigned frame = 0, down = 0;
    bool entrance = false, cover = false;
};

enum class Finish { Playing, Grab, Slide, Wait, Turn, Leap, Land, Celebrate, Run, Clear };

struct GoalState {
    Finish phase = Finish::Playing;
    unsigned frame = 0, points = 0, timeBonus = 0;
    bool topContact = false, oneUp = false;
    int drop = 0; // fixed12 distance traveled by the flag
};

struct RollingLog {
    int speed = 0, sum = 0;
    std::uint16_t angle = 0;
    static constexpr int half = 128;
    int height() const {
        return sum ? 32 * fixedTurn(sum)[0] : 32 * Body::unit;
    }
    bool advance(bool occupied);
};

// Wanwan and its post share a lifetime until the third ground pound.
// Physics uses fixed12 coordinates, with positive Y pointing down.
struct ChainChomp {
    Course::Spawn at;
    enum Phase { Dormant, Patrol, Aim, Lunge, Recover, Released, Gone } phase = Dormant;
    struct Link {
        int x = 0, y = 0, vy = 0;
    };
    std::array<Link, 7> links{};
    // Released links sample the previous thirteen Y positions.
    std::array<int, 16> trail{};
    Body pivot;
    int ground = 0, yaw = 0, pitch = 0, targetPitch = 0, angle = 0, wave = 0;
    unsigned age = 0, waveAngle = 0, hops = 0, sink = 0;
    bool left = false, chosen = false, taut = false;
    int postHeight() const {
        return 49 - int(sink) * 2;
    }
    int postTop() const {
        return (at.y - postHeight()) * Body::unit;
    }
    bool visible() const {
        return phase != Dormant && phase != Gone;
    }
    std::array<int, 2> centre() const;
    void advance(const Body &player, CourseRandom &random);
    void release();
    void moveChain();
};

// Both ends slide between tiles. The interior stays in the terrain
// until the chain breaks up. Coordinates here are Fixed12 top left.
struct SnakeBlock {
    using Path = Course::SnakePath;
    unsigned head = 0, offset = 0, finish = 0;
    bool running = false;
    Course::Spawn position(const Path &path, unsigned part) const;
    bool visible(unsigned part, unsigned length) const {
        if (!finish) {
            return !part || part == length - 1;
        }
        return finish <= 50 + 120 + part * 4;
    }
};

struct SpikeBallMotion {
    std::uint16_t turn = 0;
    bool active = false;
    void advance(const Course::SpikeBall &at, Course::ViewOrigin view);
    bool touches(const Course::SpikeBall &at, int x, int y, int halfWidth) const;
};
struct BurnerMotion {
    static constexpr unsigned frames = 60;
    int scale = 0; // Q12 along both axes
    std::uint8_t frame = 0, timer = 0;
    bool active = false, shown = false;
    void advance(const Course::Burner &jet, Course::ViewOrigin view);
    bool touches(const Course::Burner &jet, int x, int y, int halfWidth, int halfHeight) const;
};

struct FirebarMotion {
    std::uint16_t age = 0;
    bool active = false;
    // One fixed12 step from the pivot to the nearest flame. The other
    // arm, when present, uses exactly the opposite displacement.
    std::array<int, 2> stride(const Course::Firebar &bar) const {
        auto [cosine, sine] = fixedTurn(age * bar.step);
        return {Course::Firebar::spacing * cosine, -Course::Firebar::spacing * sine};
    }
    void advance(const Course::Firebar &bar, Course::ViewOrigin view);
    bool touches(const Course::Firebar &bar, int x, int y, int halfWidth, int halfHeight) const;
};
struct TiltPlatform {
    int angle = 0, speed = 0, acceleration = 0;
    int offset = 0, velocity = 0, force = 0;
    static constexpr int half = 100;
    std::array<std::int16_t, 2> turn{Body::unit, 0};
    void advance(bool occupied, int delta, bool wide = false);
};

struct Islet {
    static constexpr int half = 36, rise = 38, limit = 0x2a00;
    TiltPlatform deck{};
    int previousOffset = 0, previousAngle = 0;
    std::array<std::int16_t, 2> previousTurn{Body::unit, 0};
    void advance(bool wide, bool occupied, int delta);
};

struct TowerBoss {
    enum Phase {
        Absent,
        Intro,
        Ready,
        Leap,
        Run,
        Brake,
        Hurt,
        Guard,
        Rise,
        Defeat,
        Rest,
        Recover,
        Exit,
        Flight,
        Gone,
        Charge,
        Throw,
        HighJump,
        Stunned
    };
    Phase phase = Absent;
    Body body;
    unsigned frame = 0, damage = 0, contacts = 0, runTimer = 0;
    unsigned guardTicks = 0, wait = 0;
    int facing = -1, floor = 0, rebound = 0;
    unsigned turnSteps = 0;
    unsigned attackIndex = 0;
    // Windup finishes on tick 16. The third throw frame releases
    // the shell at 1/2, 1 or 3/2 animation frames per tick.
    bool holdingShell() const {
        return (phase == Charge && frame >= 16) || (phase == Throw && frame * (damage / 0x30 + 1) < 6);
    }
    bool masked = false;
    bool leap = true;
    bool stomped = false, pounded = false;
    void start(Phase next) {
        phase = next;
        frame = 0;
    }
    bool shielded() const {
        return phase == Guard || phase == Rise;
    }
    bool holdsClock() const {
        return (phase == Hurt && (frame == 1 || frame == 2)) || (phase == Defeat && frame);
    }
};

struct CastleBoss {
    enum Phase { Absent, Approach, Intro, Ready, Walk, Turn, Breathe, Jump, Collapse, Victory, Throw };
    Phase phase = Absent;
    Body body, flame;
    int facing = -1;
    unsigned frame = 0, cycle = 0, steps = 0, clearedTiles = 0;
    enum Fall { Drop, Submerged, Rise, Cry, Sink, Change, Bones, LastFall, Gone };
    Fall fall = Drop;
    unsigned wait = 0;
    bool fire = false, turning = false;
    struct ThrownBone {
        Body body;
        unsigned age = 0;
    };
    std::array<ThrownBone, 3> bones{};
    static constexpr unsigned dryIntro = 234, moveIn = 56, throwTicks = 47;
    static constexpr unsigned dryFall = 150, dryHold = 60, split = 61 + dryFall + dryHold;
    void start(Phase next) {
        phase = next;
        frame = 0;
    }
    bool pressed() const {
        return phase == Collapse || phase == Victory;
    }
};

struct Snowfield {
    struct Drift {
        // Height above the owner. Last segment index <= 32, plus
        // one control at each end for the quadratic surface.
        static constexpr int full = 16 * Body::unit;
        std::array<int, 34> floor, draw;
        unsigned changed = 0;
        Drift() {
            floor.fill(full);
            draw.fill(full);
        }
        void update(unsigned spans, int segment, bool small, bool diving);
        int height(unsigned segment, int dx) const;
    };
    struct Branch {
        enum Phase { Loaded, Sway, Loosen, Fall, Shrink, Landed, Empty };
        Phase phase = Loaded;
        Body body;
        int angle = 0, scale = Body::unit;
        unsigned age = 0;
        void start(Phase next) {
            phase = next;
            age = 0;
        }
    };
    struct Spike {
        enum State { Off, Wait, Turn, Spit, Carry, Throw, Gone };
        State state = Off;
        Body body, ball;
        int yaw = 0, dir = 1;
        unsigned age = 0, cooldown = 0;
        void start(State next) {
            state = next;
            age = 0;
        }
        unsigned clip() const {
            return state >= Spit ? state - Spit + 1 : 0;
        }
        bool holding() const {
            return state == Spit || state == Carry || (state == Throw && age < 24);
        }
    };
    struct Ball {
        Body body;
        unsigned size = Body::unit, age = 0;
    };
    struct Brother {
        enum Phase { Volley, Windup, Pending, Recover };
        Phase phase = Volley;
        unsigned jump = 120, rise = 0, delay = 0, remaining = 0, turn = 0;
        Body body;
        int dir = -1;
        unsigned age = 0;
        bool gone = false;
    };
    struct FlyingCoin {
        enum Phase { Waiting, Flight, Bump, Used };
        Phase phase = Waiting;
        Body body;
        int base = 0;
        unsigned wave = 0, hold = 0, animation = 0;
        bool rider = false, life = false;
        void advance();
        void strike(bool fromAbove);
    } flying;
    struct Growing {
        int height = 0, velocity = 0, offset = 0, scale = Body::unit;
        unsigned hold = 0, level = 0;
        bool rider = false;
        void advance();
        void strike();
    } growing;
    Course::Spawn hammerStart{};
    std::vector<Drift> drifts;
    std::vector<Branch> branches;
    std::vector<Spike> spikes;
    std::vector<Ball> balls;
    std::vector<Brother> brothers;
    CourseRandom random{};
    std::vector<Body> hammers;
    int rider = -1;
    unsigned buried = 0;
    Controls last{};
    void reset(const Course::Snowfield &, bool checkpoint);
    void control(Controls &, bool grounded);
};

struct Tank {
    enum Phase { Absent, Approach, Intro, Fight, Sweep, Defeat, Key, Victory } phase = Absent;
    enum Pilot { Hidden, Jump, Land, Aim, Throw, Hurt, Duck } pilot = Hidden;
    struct Bomb : Body {
        unsigned fuse;
    };
    Body body, mole, key;
    std::vector<Bomb> bombs;
    unsigned frame = 0, age = 0, damage = 0, tier = 0, reload = 0, cooldown = 0;
    unsigned wheel = 0, random = 1, onTop = 0;
    int left = 0, facing = 1, shotSide = 1;
    std::array<unsigned, 3> firing{};
    bool locksPlayer() const {
        return phase == Intro || phase == Victory;
    }
    bool holdsClock() const {
        return locksPlayer() || phase == Defeat || phase == Key;
    }
    bool exposed() const {
        return pilot == Jump || pilot == Land || pilot == Aim || pilot == Throw;
    }
    int deck(unsigned index) const;
    void start(Phase next) {
        phase = next;
        frame = 0;
    }
    void act(Pilot next) {
        pilot = next;
        age = 0;
    }
};

struct Thunder {
    enum Phase : std::uint8_t {
        Absent,
        Approach,
        Intro,
        Circle,
        Swoop,
        Charge,
        Throw,
        Hurt,
        Recover,
        Defeat,
        Key,
        Victory
    };
    Phase phase = Absent;
    Body body{}, key{};
    struct Spiny {
        Body body;
        enum Phase : std::uint8_t { Egg, Uncurl, Walk } phase = Egg;
        std::int8_t savedFacing = 0;
        std::uint8_t rest = 0;
        unsigned age = 0;
    };
    std::vector<Spiny> spinies;
    static constexpr unsigned capacity = 4;
    unsigned frame = 0, damage = 0, attack = 0, immune = 0;
    int facing = -1, center = 0, target = 0, swoop = 0, strike = 0;
    bool pounded = false;
    static constexpr unsigned lengths[] = {15, 18, 30, 80, 11, 14, 40, 16, 80};
    static constexpr unsigned signal = 209;
    static constexpr unsigned windup = 0x20, cycle = windup + lengths[3];
    bool holding() const {
        return phase == Throw && frame < cycle * 2 && frame % cycle >= windup &&
               frame % cycle < windup + Course::ThunderArena::release;
    }
    Body egg(const Course::ThunderArena &room) const;
    void start(Phase next) {
        phase = next;
        frame = 0;
    }
    bool locksPlayer() const {
        return phase == Intro || phase == Victory;
    }
    bool holdsClock() const {
        return locksPlayer() || phase == Defeat || phase == Key;
    }
    unsigned clip() const;
    unsigned pose() const;
    int scale() const;
    void nextAttack(int mid);
    void fly(int left, int right);
    bool lightning() const;
};

struct Kuribo {
    enum Phase : std::uint8_t { Absent, Approach, Intro, Walk, Turn, Carry, Throw, Defeat, Key, Victory };
    Phase phase = Absent;
    Body body{}, key{};
    int facing = -1;
    unsigned frame = 0, damage = 0, switchTicks = 0, squash = 0;
    bool locksPlayer() const {
        return phase == Intro || phase == Carry || phase == Defeat || phase == Victory;
    }
    bool holdsClock() const {
        return phase == Intro || phase >= Defeat;
    }
    void start(Phase next) {
        phase = next;
        frame = 0;
    }
    int scale() const;
    unsigned clip() const;
    unsigned pose() const;
    int stomperY = 0;
    static constexpr auto &frames = Course::KuriboArena::frames;
};

struct Petey {
    enum Phase {
        Absent,
        Approach,
        Intro,
        Lift,
        Rise,
        Fly,
        Aim,
        WindUp,
        Fall,
        Land,
        Recover,
        Slam,
        Stunned,
        Wake,
        Hurt,
        Stand,
        Crouch,
        Hop,
        Turn,
        Defeat,
        Key,
        Victory
    };
    Phase phase = Absent;
    Body body, key;
    CourseRandom random{};
    unsigned frame = 0, damage = 0, immune = 0;
    int facing = -1, yaw = -0x3000, yawSpeed = 0;
    // ResetChaseParams latches the flap rates until the next flight.
    int liftTier = 0, timer = 0, passes = 0, nextVy = 0, flapSpeed = 0;
    bool counted = false, contact = false;
    unsigned clip = 7;
    int position = 0, speed = 0x800;
    unsigned pose() const {
        return unsigned(position) >> 12;
    }
    bool locksPlayer() const {
        return phase == Intro || phase == Victory;
    }
    bool holdsClock() const {
        return locksPlayer() || damage >= 90;
    }
    bool exposed() const {
        return (phase == Slam && pose() >= 31) || phase == Stunned || phase == Wake;
    }
    void start(Phase next, unsigned animation, int rate = 0x800);
    void takeOff();
    void advance(const Course::PeteyArena &room, int playerX);
    Course::PeteyArena::Frame anchors(const Course::PeteyArena &room) const;
};

struct Skipper {
    enum Phase { Absent, Approach, Intro, Fight, Defeat, Key, Victory };
    struct Fish {
        enum State { Waiting, Swim, Dive, Rise, Jump, Gone };
        State state = Waiting;
        Body body;
        int target = 0, yaw = -0x2000;
        unsigned age = 0, level = 0;
        int direction() const {
            return body.vx < 0 ? -1 : 1;
        }
    };
    static constexpr unsigned boss = 3, none = 4;
    std::array<Fish, 4> fish{};
    Phase phase = Absent;
    unsigned frame = 0, damage = 0, immune = 0;
    unsigned order = 0, index = 0, timer = 0, active = none;
    unsigned created = 0, spawnTimer = 60;
    Body key;
    CourseRandom random{};
    unsigned level() const {
        return std::min(2u, damage / 30);
    }
    void shuffle();
    bool request(unsigned actor);
    void release(unsigned actor);
    void start(Phase next) {
        phase = next;
        frame = 0;
    }
    bool locksPlayer() const {
        return phase == Intro || phase == Victory;
    }
    bool holdsClock() const {
        return locksPlayer() || phase == Defeat || phase == Key;
    }
    std::pair<unsigned, unsigned> pose() const;
};

struct SandWorm {
    enum Phase {
        Absent,
        Approach,
        Intro,
        Ready,
        Aim,
        Hold,
        Sink,
        Hidden,
        Rise,
        Peek,
        Full,
        Hurt,
        Defeat,
        Key,
        Victory
    };
    enum Clip { Idle, Attack, Appear, Damage, Hide, Carry, Dead };
    // UpdateDefeatParts starts at animation frame 59 (half speed).
    // The first segment disappears after the 81-tick countdown.
    static constexpr unsigned firstBreak = 59 * 2 + 81, breakPeriod = 8;
    static constexpr unsigned dropFrame = firstBreak + 4 * breakPeriod;
    Phase phase = Absent;
    Body body, key, shot;
    int facing = -1;
    unsigned frame = 0, damage = 0, cycle = 0, position = 0, kind = 0, oscillation = 0;
    bool fire = false, stomped = false, pounded = false, pendingPound = false;
    // Local stream, seeded at arena entry from the clean USA run.
    // The rest of the game does not yet share the DS global generator.
    CourseRandom random{0x87d43af8};
    int shake = 0, shakeX = 0, shakeY = 0;
    void shakeView(bool active);
    void start(Phase next) {
        phase = next;
        frame = 0;
    }
    bool locksPlayer() const {
        return phase == Intro || phase == Victory;
    }
    bool holdsClock() const {
        return (phase == Defeat && frame) || phase == Key;
    }
    struct Pose {
        Clip clip;
        unsigned frame;
    };
    Pose pose() const;
};

class Stage {
    friend struct CourseProgress;
    Stage(Course &room, const Level *rooms);
    void reserveRoomStorage();
    Course *home;
    Course *course;
    const Level *level = nullptr;
    struct Transit {
        Pipe mouth = Pipe::None;
        int edge = 0, targetX = 0, targetY = 0;
        Course *destination = nullptr;
        const Course::Entrance *exit = nullptr;
        bool aligning = false, narrow = false;
        int pathIndex = 0, pathSteps = 0;
        int pathTicks = -1, pathDx = 0, pathDy = 0;
        // The two DS displays trade roles during an ordinary cross-screen pipe.
        bool swapScreens = false, fromBottom = false, sceneStep = false;
        unsigned wait = 0;
        bool sideExit = false, rising = false;
        // The cross-screen return loads the surface during the closed
        // iris. The pipe exit then advances at its usual speed.
        static constexpr unsigned sideClose = 44, sideOpen = 34, surfaceClose = 90, surfaceOpen = 73;
        static bool upperExit(const Course &room) {
            return room.sewerCourse() && room.goal && room.goal->secret;
        }
        static bool skywayExit(const Course &room) {
            return room.treetopsCourse() && room.goal && room.goal->secret;
        }
        unsigned sideDelay() const {
            // The upper sewer passage loads its smaller flagpole view
            // one tick sooner than the main exit does.
            if (swapScreens) {
                return destination && upperExit(*destination) ? surfaceClose - 1 : surfaceClose;
            }
            return sideClose;
        }
        struct Timing {
            unsigned close, open;
        };
        // Measured waits between the last pipe step, room transfer and
        // first exit step. The smaller castle room loads more quickly.
        Timing timing(const Course &target) const {
            if (swapScreens) {
                return fromBottom ? Timing{84, 73} : Timing{77, 72};
            }
            auto address = target.address;
            if (address.world == 1 && address.course == 8) {
                if (address.area == 2) {
                    return {58, 72};
                }
                if (address.area == 1) {
                    return {65, 75};
                }
            }
            if (target.cloudCourse() && address.area == 1) {
                // The return from the cannon room holds the closed iris
                // ten frames longer than the outbound transfer.
                return {90, 73};
            }
            // In 3-2 the cloud room loads before the larger outdoor view.
            // Both reopen for 73 updates before the first pipe exit step.
            if (target.treetopBonus()) {
                return {78, 73};
            }
            if (skywayExit(target)) {
                return {85, 73};
            }
            if (target.reefCourse() && address.area == 2) {
                // After the two DS display holds, the camera and player
                // change rooms together under the closed iris.
                return {89, 75};
            }
            if (target.coastCourse() && target.underwater) {
                return {94, 73};
            }
            if (target.towerPipeExit()) {
                // Same-area iris transition between the two tower views.
                return {34, 34};
            }
            if (target.slideChute) {
                return {95, 75};
            }
            if (target.firstDesertCourse() && address.area == 2) {
                return {60, 73};
            }
            if (target.skyLiftCourse() && target.goal) {
                return {83, 73};
            }
            if (!target.scrollPath.empty()) {
                return {83, 74};
            }
            if (target.blockCourse() && address.area == 2) {
                return {61, 74};
            }
            return {80, 73};
        }
    } transit;
    int horizontalFrames = 0;
    unsigned turnTicks = 0, turned = 0;
    bool skidding = false;
    bool wasGrounded = false;
    // These groups depend on placements, never on which enemies are
    // currently visible. Rebuild them at every room change and respawn.
    enum ContactGroup : unsigned {
        EruptionContact = 1u << 0,
        FireContact = 1u << 1,
        SewerContact = 1u << 2,
        WebContact = 1u << 3,
        TornadoContact = 1u << 4,
        RiderContact = 1u << 5,
        PlantContact = 1u << 6,
        BoomerangContact = 1u << 7,
        BrotherContact = 1u << 8,
        SnailContact = 1u << 9,
        BeetleContact = 1u << 10,
        SpikeContact = 1u << 11,
        WigglerContact = 1u << 12,
        BombContact = 1u << 13,
        CeilingContact = 1u << 14
    };
    struct {
        std::uint16_t contacts;
        bool opening, deferredSpawn, capWalkers, lead, walkingBounds, followHeight, insetProbes, aquatic, funnels;
        std::uint8_t mechanisms;
        bool desert, encounter, passages, treetops, nets, cloud, sewer, dune, battery, spikeFloor, holdSlide,
            lowLanding, launchCamera, mushroomPlatforms, funnelModels;
        bool sewerActors : 1, pipeModels : 1, courseSprites : 1, lavaOrSwitches : 1, chains : 1,
            shotSourcesOrSigns : 1;
        bool pushRight, timedTerrain, rightStop, skewers, icy, canCrouch, housePatrols, bulletSources, conveyors,
            ledges, chute, zones, climbable;
        std::uint32_t movingPlatforms;
    } roomRules{};
    bool enterPassage(Controls);
    bool enterZone();
    bool carryingObject() const {
        return carryingShell || boardMotion.carried;
    }
    bool canPickUp() const;
    bool advanceCarry(bool run);
    void extendThrow(Body &body, int direction) const;
    Body carriedBody(int direction, unsigned distance) const;
    void advanceJumpBoard(Controls input);
    bool enterTimedDoor(const Body &before);
    bool beginPassage(const Course::Entrance &source, Pipe mouth, int x, int y);
    bool advanceEncounter(Controls);
    bool touchesNet(int x, int y) const;
    bool advanceVine(Controls);
    bool advanceNet(Controls, bool pressed);
    void resolveNet();
    bool touchSparks();
    bool advanceNetKoopas(Course::ViewOrigin view, bool diving);
    void advanceDoor();
    void advanceMirror();
    void advanceBridge(const Body &before);
    void bridgeSequence();
    void wormSequence();
    void sealCastle(const Course::CastleArena &room, unsigned t);
    void tankSequence();
    void advanceTank(const Body &before, bool diving);
    void thunderSequence();
    void advanceThunder(const Body &before, bool diving);
    void advanceThunderSpinies(int floor);
    void kuriboSequence();
    void advanceKuribo(const Body &before, bool diving);
    void peteySequence();
    void advancePetey(const Body &, bool diving);
    void skipperSequence();
    void advanceSnow(const Body &, int view, bool diving);
    void advanceBlocks(const Body &before, int view, bool diving);
    void advanceBranches(const Course::Snowfield &, int view);
    void advanceSpikes(const Course::Snowfield &, int view, const Body &, bool diving);
    void advanceBrothers(int view, const Body &, bool diving);
    void advanceSkipper(const Body &, bool diving);
    void castleVictory(const Body &key, unsigned t, int left, Course::Spawn marker);
    static void dropKey(Body &key, unsigned frame, int floor);
    void advanceWorm(const Body &before, bool diving);
    void advanceBoss(int oldX, int oldY, bool diving);
    void finishTower();
    unsigned doorStartup = 0;
    int touchCannon(int oldX, int oldY, Controls);
    void advanceCannon();
    void touchWarp(const Body &before, Controls input);
    void advanceWarp();
    unsigned wallGrace = 0, wallCooldown = 0;
    bool wallLaunch = false, wallRising = false;
    // A wall jump can outlive contact with the moving wall.
    std::int8_t frameSide = 0;
    std::uint8_t frameGrace = 0;
    int slideSide = 0;
    void startPipeExit(const Course::Entrance &entry);
    void startPipeSegment();
    void followPipe();
    void advancePipe();
    void transfer();
    bool downHeld = false;
    bool advancePound(Controls);
    void landPound();
    bool tryGoal();
    void stopAtGoalBlocker();
    void advanceGoal(Controls input);
    void addCoin();
    void die();
    bool checkpointSide() const;
    bool initialSide = false;
    Course *retryRoom = nullptr;
    unsigned savedStars = 0;
    // CombineCourseLowBits keeps three bits per course, shared by all
    // areas. The checkpoint snapshot above is only for this attempt.
    std::uint8_t clearedStars[8][12]{};
    void bankStars();
    void advanceCheckpoint();
    struct {
        Form form = Form::Small;
        unsigned coins = 0, extraLives = 0;
        Reward reserve = Reward::None;
    } entrance;
    void respawn(Form initial = Form::Small);
    bool riding = false, ridingSeesaw = false;
    int boardAngle = 0;
    void advanceShaftLift(const Body &before);
    void advancePathWiggler();
    void advanceShiftingLift(const Body &before, bool diving);
    void advanceIslets(int viewX, const Body &before);
    bool landOnIslet(Body &body, int oldX, int oldY, std::int16_t &angle) const;
    void advanceTilt(const Body &before);
    void advanceLogs(const Body &before);
    void firePlantShot(int x, int y);
    void advanceBoards(int viewX, int oldX, int oldY);
    void advanceSwings(const Body &before, Controls input);
    void selectHeightMushrooms(int viewX);
    void advanceHeightMushrooms(int viewX);
    size_t firstHeight = 0, lastHeight = 0;
    void advanceMushrooms(int viewX, int viewY);
    void advanceLaunchers(int oldX, int oldY);
    size_t firstSpring = 0, lastSpring = 0;
    void selectSprings(int viewX);
    void advanceSprings(int oldY, bool pressed);
    void advancePulleys(int viewX);
    bool entranceStep = false, sinking = false, sandJump = false;
    unsigned slideDrop = 0, slipDelay = 0;
    bool slideFall = false, slideBoost = false;
    void swim(Controls input, bool pressed);
    void advanceWater(const Body &before);
    void advanceSand(const Body &before, bool lowering);
    void advanceDippingSurface(const Body &before, bool diving);
    bool advanceChute(const Body &before, bool diving);
    void followChute(int oldY, const Body &before, bool gateContact);
    void crossSideExit(const Body &before);
    void hitCeilingSwitch(const Body &before, int x, int y, unsigned &contacts);
    void advanceSewerWater(const Body &before);
    void advanceRedSwitch(const Body &before);
    void setRedTiles(bool solid);
    void setStairs(bool raised, unsigned step);
    void setTimedDoors(bool visible);
    void setBlueTiles(bool active);
    bool hubOpen = false;
    void advanceStairs(bool raised);
    bool advancePlantShots(Course::ViewOrigin view, int halfWidth, int halfHeight);
    size_t firstCurrent = 0, lastCurrent = 0;
    void selectCurrents(Course::ViewOrigin view);
    void advanceCurrentSwitch(const Body &before);
    void advanceCurrents(Course::ViewOrigin view, const Body &before, int centre);
    void spawnAngledCoins(Course::ViewOrigin view);
    void advanceAngledCoins(Course::ViewOrigin view);
    size_t firstKelp = 0, lastKelp = 0;
    void selectKelp(int left);
    void spawnBloopers(Course::ViewOrigin view);
    void moveBlooper(Blooper &b);
    void wakeBoo(Boo &boo, int x, int y);
    void spawnPumpkins(Course::ViewOrigin view, int reach = 312);
    void advancePumpkins(Course::ViewOrigin view, bool contact, bool diving = false);
    void advanceCrows(Course::ViewOrigin view, bool contact, bool diving);
    void advanceHousePatrols(Course::ViewOrigin view, bool contact, bool diving = false);
    void spawnBroozers(Course::ViewOrigin view, int reach = 312);
    void advanceBroozers(Course::ViewOrigin view, bool contact, bool diving = false);
    void moveBroozer(Broozer &enemy, Course::ViewOrigin view);
    bool takeEnemyHit();
    void advanceScatterCoins();
    void advanceChainChomps(Course::ViewOrigin view, const Body &before, bool diving);
    void spawnBoos(Course::ViewOrigin view);
    void advanceBoos(Course::ViewOrigin view, bool contact);
    void advanceBloopers(Course::ViewOrigin view);
    void spawnFish(int left);
    void advanceFish(int left, int top);
    void advanceStriders(int left, const Body &before);
    void advanceSurfaceFish(int left, const Body &before, bool diving);
    void advanceChomp(int left);
    void advanceSchools(int left, int top);
    void advanceChaseSchools(int left, int top);
    void advanceWhirlpools(Course::ViewOrigin view, const Body &before);
    std::vector<ChaseSchool> chaseSchools;
    size_t firstWhirlpool = 0, lastWhirlpool = 0;
    std::array<int, 2> suction{};
    void advanceSewerEnemies(Course::ViewOrigin view, int halfWidth, int halfHeight, bool diving);
    bool touchBellows(int oldY, bool diving);
    void advanceLifts(int viewX, int oldY);
    int contactFrames(const Body &before, int wallDirection, int reach);
    void advanceWheels(int viewX, int viewY, int oldY);
    void advanceSquares(int viewX, int viewY);
    void advanceRails(int viewX);
    void advancePolygon(SquareLift &lift);
    void advanceHoppers(int viewX, const Body &before);
    void advanceEruption(Course::ViewOrigin view, int halfWidth, int halfHeight, bool diving);
    void advanceThrower(BoomerangBro &r, Course::BrotherSpawn spawn, int viewX, int halfWidth, int halfHeight,
                        bool diving);
    void advanceSwimmer(const Body &before);
    void advanceScuttlebugs(Course::ViewOrigin view, int halfWidth, int halfHeight, bool diving);
    void advanceSnails(Course::ViewOrigin view, int halfWidth, int halfHeight, bool diving);
    void advanceBeetles(int viewX, int halfWidth, int halfHeight);
    void advanceSpiked(Course::ViewOrigin view, int halfWidth, int halfHeight);
    void advanceIronBalls(int viewX);
    void turnColumn(size_t index, int viewY);
    void moveOnLedge(Controls input, bool pressed);
    Course::HangTracks::Point hangOffset() const;
    void landOnLedge(const Body &before);
    int touchBatteries(const Body &before);
    void selectBatteries(int viewX);
    void advanceBatteries(int viewX, int viewY, bool diving);
    void advancePendulum(int viewX, const Body &before, Controls input);
    bool hitHazard();
    bool steerCloud(Controls input, bool pressed);
    void advanceCloud(CloudRider &, const Course::SpawnZone &, int viewFixed, int halfWidth, int halfHeight,
                      bool diving);
    void advancePlants(Course::ViewOrigin view, int halfWidth, int halfHeight);
    enum class ChainScore { Normal, High };
    void advanceChain(std::uint8_t &count, ChainScore score = ChainScore::Normal);
    void setSlipping(bool active) {
        if (slipping != active) {
            slipChainCount = 0;
            slipping = active;
        }
    }
    void scoreStomp(ChainScore score = ChainScore::Normal) {
        ++stomps;
        advanceChain(stompChainCount, score);
    }
    void bounceFromEnemy();
    void walkPokey(Body &b);
    bool landOnLift(Body &b, int oldY, bool controlled);
    unsigned ropeJump = 0;
    void advanceRopes();
    unsigned bubbleRandom = 0;
    void advanceDecks(const Body &before);
    void advanceThwomps(int viewX);
    void advanceLava(Course::ViewOrigin view);
    bool advanceStones(Course::ViewOrigin view, const Body &before, int wallDirection = 0, bool entrancePass = false);
    int stoneSpawnX = 0;
    std::array<int, 4> stoneWindow{};
    void advanceSkewers(Course::ViewOrigin view, bool contact);
    void advanceSnake(const Body &before, const Course::SnakePath &path, SnakeBlock &chain);
    void advanceRegion();
    void setRegionLoop(bool active);
    void advanceFireHazards(Course::ViewOrigin view, int halfWidth, int halfHeight);
    void advanceWhomps(int viewX, const Body &before, bool diving);
    void advanceBones(int viewY, bool diving);
    void advanceSpin(Controls);
    void touchTornado(int halfWidth);
    unsigned forcedRise = 0, boostWindow = 0, recentJump = 0;
    bool boost = false, springRise = false, alwaysRise = false, enteringWater = false;
    bool swimRebound = false;
    std::uint8_t miniSurfaceTicks = 0;
    CarryMotion carry;
    bool carryingShell = false;
    std::uint16_t shellPause = 0;
    std::int32_t remaining = 0; // fixed12 seconds, shared across pipe transfers
    void place(const Course::Entrance *entry);
    struct Change {
        Course *room;
        int x, y;
        std::uint16_t original;
    };
    std::vector<Change> changes;
    struct Outline {
        int x, y;
        unsigned ready;
    };
    std::vector<Outline> outlines;
    size_t firstWalker = 0, next = 0;
    std::uint32_t nextKoopa = 0;
    int nextActorX = 0, nextClimbY = 0;
    struct CeilingPipe {
        unsigned timer = 60, step = 0;
    };
    std::array<CeilingPipe, 2> ceilingPipes{};
    void emitFallingWalkers(int viewX);
    unsigned pipeTimer = 60, pipeStep = 0;
    void emitWalker(int viewY);
    bool held = false, startFall = false, afterStomp = false;
    std::uint8_t stompChainCount = 0;
    int landing = -1;
    bool runHeld = false, jumping = false;
    std::uint8_t starChainCount = 0, slipChainCount = 0;
    unsigned jumpStage = 0, jumpChain = 0;
    FireAttack fireMotion;
    Form previous = Form::Small, requested = Form::Small;
    struct CoinBlock {
        Course *room;
        int x, y;
        unsigned started, hits;
    };
    std::vector<CoinBlock> coinBlocks;
    void strike(int x, int y, unsigned info);
    struct {
        Reward power = Reward::None;
        unsigned timer = 0;
        bool releasing = false;
    } reserveBox;
    void storePower(Reward power);
    void advanceReserve();
    void advanceDrop(Item &item);
    void advanceMega(Controls input);
    void updateRewards();
    void updateRoulette(Course::ViewOrigin view);
    void collectCoins(int contactX, int contactY);
    void updateShots(bool available, bool pressed, int direction);
    bool updateKoopas(int viewX, bool afterPlayer, bool run);
    void resolveShellHits(bool afterPlayer);
    void updateStarCoins();
    void updateRing();
    void changeForm(Form target);
    void exitShell() {
        if (blueShell.active) {
            crouched = false;
            blueShell = {};
        }
    }
    void updateShell(Controls, bool available);
    void moveShell(bool pressed, bool held);
    int height() const;
    unsigned deathTicks = 0, groundTimer = 0, exitProtection = 0, recovery = 0;
    bool submergedDeath = false;
    std::uint8_t growthDelay = 0;
    int cameraX, cameraY;
    PathScroll scroll;
    Bellows bellows;
    Course::ViewOrigin viewOrigin() const {
        return course->viewOrigin(cameraX, cameraY);
    }
    int cameraLead = 0;
    bool leadLimited = false;
    void followHall(int x, int oldX, int vx);
    // Vertical follow lines and the launch pipe target retain fixed12 fractions.
    int upperFollow = 0, lowerFollow = 0, carryTarget = 0;
    void followTower(int previous, bool guided);
    unsigned floorShape; // last grounded player contact
    unsigned flags(int x, int y) const;
    int beltSpeed(const Body &body) const;
    // True when the descending foot caught a corner at the side probe.
    enum class Probes { Player, BothFeet, CenterFoot, Flung };
    template <Probes kind, typename Actor> bool move(Actor &b);
    void replace(int x, int y, std::uint16_t tile);
    void spawn(Course::ViewOrigin);
    bool treetopsBeat() const;
    bool walkOnPlatform(Body &, std::int16_t &);

public:
    Body player;
    TowerBoss boss;
    TiltPlatform tilt;
    std::vector<Islet> islets;
    size_t firstIslet = 0, lastIslet = 0;
    std::vector<RollingLog> rollingLogs;
    CastleBoss castle;
    SandWorm worm;
    Thunder thunder;
    Kuribo kuribo;
    Petey petey;
    Tank tank;
    Skipper skipper;
    Snowfield snow;
    GoalState goal;
    GroundPound pound;
    int remainingFixed() const {
        return remaining;
    }
    unsigned seconds() const {
        return (remaining + Body::unit - 1) >> 12;
    }
    bool cleared() const {
        return goal.phase == Finish::Clear;
    }
    struct Walker : Body {
        Walker(Body b) : Body(b) {}
        Walker(int x, int y, int vx = 0) : Body{x, y, vx} {}
        unsigned origin = 0;
        std::int16_t groundAngle = 0;
        bool winged : 1 = false;
        bool retiring : 1 = false;
        bool hopping : 1 = false;
        std::uint8_t turn = 0, facingFrames = 0, hops = 0, wait = 0, animation = 0, emerging = 0;
    };
    void advanceWalker(Walker &e);
    void advanceWinged(Walker &e);
    std::vector<Walker> enemies;
    std::vector<Body> shots;
    std::vector<Koopa> koopas;
    std::vector<Item> items;
    std::vector<Bump> bumps;
    std::vector<StarCoin> starCoins;
    std::vector<MovingLift> lifts;
    std::size_t nextLift = 0;
    int liftSpeed = 0; // Horizontal speed inherited by a jumping rider.
    struct IronBall {
        Body body;
        int target;
        bool large, decay = false, elastic = false;
        std::uint8_t group = 0;
        std::uint16_t angle = 0x2000;
        int drawHeight = 12 * Body::unit;
        int incline = 0;
    };
    std::vector<IronBall> ironBalls;
    struct Battery {
        int timer = -1, pulse = 0;
        static constexpr unsigned turn = 96, settled = turn + 32;
        std::array<unsigned char, 8> phase{};
        unsigned char flipped = 0;
        bool contact = false;
        int yaw(const Course::Battery &mount, unsigned i) const;
        void touch() {
            contact = true;
            timer = 192;
        }
    };
    struct Bullet {
        int x, y, direction, fall = 0;
        unsigned rollStart = 0;
        bool magnum = false;
        std::array<std::int16_t, 2> roll(unsigned tick) const;
    };
    std::vector<unsigned> activeBatteries;
    int batteryMinX = 0, batteryMaxX = -1;
    std::vector<Battery> batteries;
    std::vector<Bullet> bullets;
    std::vector<unsigned> barrageDelays;
    CourseRandom barrageRandom{};
    unsigned nextBall = 0;
    struct Pendulum {
        int total = 0, step = 0, push = 0, opposedPush = 0, decay = 0;
        // Each segment uses its own angle and length. Points are in
        // course space and shared by the rider and the draw instances.
        std::array<Course::Spawn, 4> points{};
        std::array<int, 3> lengths{};
        std::array<std::int16_t, 3> angles{};
        std::array<std::int16_t, 32> history{};
        unsigned cursor = 0, cooldown = 0, heldTicks = 0;
        std::int16_t riderAngle = 0;
        std::uint16_t phase = 0;
        int amplitude = 0, grip = 0, dx = 0, viewX = 0, viewY = 0;
        bool active = false, following = false;
        bool attach(const Body &p, int centre);
        void swing(int direction);
    } pendulum;
    // The last ridden line lives in pendulum for the common player
    // path. Other independently swinging lines keep their own history.
    std::vector<Pendulum> vines;
    unsigned riderVine = 0;
    std::vector<WheelLift> wheels;
    struct Rail {
        int x = 0, y = 0, vx = 0, vy = 0;
        unsigned age = 0;
        bool travelling = false, falling = false, reverse = false, vertical = false;
    };
    std::vector<Rail> rails;
    std::vector<SquareLift> squares;
    struct {
        int x = 0, y = 0;
        unsigned tick = 0;
        std::array<std::int16_t, 2> turn{Body::unit, 0};
    } shaftLift;
    PathWiggler pathWiggler;
    ShiftingLift shiftingLift;
    std::vector<ToggleBlock> toggles;
    unsigned liftFlags = 0;
    JumpBoard jumpBoard;
    struct BoardMotion {
        Body body;
        bool active = false, carried = false;
        unsigned landingsLeft = 0;
    } boardMotion;
    BoomerangBro thrower;
    std::vector<BoomerangBro> brothers;
    std::vector<Kabomb> kabombs;
    std::optional<Eruption> eruption;
    unsigned sledgeHold = 0;
    struct CueClock {
        unsigned frame = 0, next = 0, index = 0, offset = 0;
        unsigned delay = 0;
        void schedule(const MusicCues &music);
        void start(const MusicCues &music, unsigned reveal = 0);
        bool advance(const MusicCues &music) {
            if (frame++ != next || music.pulses.empty()) {
                return false;
            }
            schedule(music);
            return true;
        }
    } cueClock;
    bool musicCue = false;
    unsigned musicDelay = 0;
    std::vector<Blockhopper> hoppers;
    std::vector<SpikedEnemy> spiked;
    std::vector<PipePlant> plants;
    // Indices in placement order, shared by the physics and draw passes.
    std::vector<unsigned> nearbyPlants;
    int plantBand = -1;
    std::vector<Snailicorn> snails;
    std::vector<SpikyBeetle> beetles;
    std::vector<bool> beetleSpawned;
    size_t firstBeetle = 0;
    std::vector<Swooper> swoopers;
    std::vector<Whirlpool> whirlpools;
    bool hasWhirlpools() const {
        return roomRules.funnels;
    }
    bool hasFunnelModels() const {
        return roomRules.funnelModels;
    }
    auto activeWhirlpools() const {
        return std::span(whirlpools).subspan(firstWhirlpool, lastWhirlpool - firstWhirlpool);
    }
    std::vector<WaterCurrent> currents;
    bool hasEncounter() const {
        return roomRules.encounter;
    }
    bool hasMushroomPlatforms() const {
        return roomRules.mushroomPlatforms;
    }
    bool hasSkyActors() const {
        return roomRules.contacts & (RiderContact | PlantContact);
    }
    bool hasHousePatrols() const {
        return roomRules.housePatrols;
    }
    bool hasPipeModels() const {
        return roomRules.pipeModels;
    }
    bool hasShotSourcesOrSigns() const {
        return roomRules.shotSourcesOrSigns;
    }
    bool hasCourseSprites() const {
        return roomRules.courseSprites;
    }
    bool hasLavaOrSwitches() const {
        return roomRules.lavaOrSwitches;
    }
    bool hasSewerActors() const {
        return roomRules.sewerActors;
    }
    bool hasNets() const {
        return roomRules.nets;
    }
    bool hasDesertActors() const {
        return roomRules.desert;
    }
    // Group adjacent draws by room. Bullets can also appear without
    // a visible cannon, so the live projectile list is checked separately.
    enum Mechanism : unsigned {
        Firebars = 1,
        SnowAndLifts = 2,
        CannonMounts = 4,
        Crushers = 8,
        WheelsAndLaunchers = 16,
        SnakeBlocks = 64,
        Burners = 128,
        ChainPosts = 32
    };
    bool hasMechanisms(unsigned mask = ~0u) const {
        return roomRules.mechanisms & mask;
    }
    bool hasAquaticActors() const {
        return roomRules.aquatic;
    }
    auto activeCurrents() const {
        return std::span(currents).subspan(firstCurrent, lastCurrent - firstCurrent);
    }
    std::vector<MovingCoin> angledCoins;
    size_t nextAngledCoin = 0;
    std::vector<size_t> pendingCoins;
    std::vector<std::uint8_t> spawnedBloopers;
    struct Moray {
        enum Clip { Swim, Idle, Right, Left, Chase };
        int x, y;
        unsigned index, age = 0, cooldown = 0;
        Clip clip;
        bool left;
        unsigned frame() const {
            return clip == Swim ? age % 80 : clip == Chase ? (age / 2) % 80 : clip == Idle ? (age / 2) % 40 : age / 2;
        }
    };
    struct Shark {
        enum Motion { Swing, Straight, Tilt };
        static constexpr unsigned frames = 51;
        Body body;
        Motion motion;
        int sign;
        unsigned age = 0;
        int angle = 0, frame = 0, animationSpeed = 0x2000;
        bool descending = false;
        void advance();
    };
    struct SharkCreator {
        unsigned timer = 0, pairs = 0;
    };
    std::vector<SharkCreator> sharkCreators;
    std::vector<Shark> sharks;
    size_t nextAmbush = 0;
    std::vector<Moray> morays;
    struct Bumper {
        int sx = Body::unit, sy = Body::unit, speed = 0x20, limit = 0x1200;
        unsigned step = 0, timer = 0;
        void advance();
    };
    std::vector<Bumper> bumpers;
    struct Pursuit {
        size_t first = 0, last = 0;
        int pushX = 0, pushY = 0;
        unsigned lock = 0;
        int x = 0, y = 0, vy = 0;
        unsigned age = 0, pause = 0, active = 0;
        int column = -1, row = -1;
        bool chasing = false;
    } pursuit;
    void advanceBumpers(int left);
    void advanceSharks(int left, int top);
    void advanceMorays(int left, int top);
    std::vector<Fish> fish;
    // Root positions never move. Only store the tick at which each
    // plant became active. The renderer can skip offscreen animations.
    struct Kelp {
        Course::Spawn at;
        static constexpr unsigned frames = 100;
        unsigned start = 0;
        unsigned frame(unsigned tick) const {
            return (tick - start) % frames;
        }
    };
    std::vector<Kelp> kelp;
    auto activeKelp() const {
        return std::span(kelp).subspan(firstKelp, lastKelp - firstKelp);
    }
    struct Crow {
        enum Phase { Dormant, Fly, Arc, Dive, Rise, Exit, Gone } phase = Dormant;
        Body body;
        int direction = 1, camera = 0, speed = 0;
        unsigned age = 0, angle = 0, dive = 0;
    };
    std::vector<Crow> crows;
    std::vector<Pumpkin> pumpkins;
    std::vector<Broozer> broozers;
    std::vector<Boo> boos;
    struct Balloon {
        Body body;
        int scale = 0x3000;
        int facing = 0;
        unsigned frame = 0;
        unsigned clip = 0;
        int yaw = 0;
        bool defeated = false;
        unsigned pose() const {
            return Course::Balloon::first[clip] + frame / 2;
        }
    };
    struct Turntable {
        unsigned phase = 0;
        static constexpr unsigned windup = 6, flip = 64, release = windup + flip;
        int yaw() const;
        int reach() const;
        int rise() const;
        unsigned tilt() const;
    };
    std::vector<Balloon> balloons;
    std::vector<Turntable> turntables;
    unsigned ridingTable = 0; // one-based while the player is carried
    void advanceBalloons();
    bool rideTurntable(Controls input);
    void landOnTurntable(const Body &before);
    std::uint8_t nextBooTarget = 0;
    std::vector<Blooper> bloopers;
    size_t firstBlooper = 0;
    struct Strider {
        enum Phase { Waiting, Skate, Turn, Drop, Gone };
        Phase phase = Waiting;
        Body body{}, bomb{};
        int direction = 1, brake = 0;
        unsigned age = 0, bombAge = 0;
        bool hitWall = false;
    };
    std::vector<Strider> striders;
    std::vector<SurfaceFish> surfaceFish;
    int fishView = -1;
    CheepChomp chomp;
    size_t nextChomp = 0;
    std::vector<FishSchool> fishSchools;
    CourseRandom underwaterRandom{};
    size_t nextFish = 0;
    std::vector<GroundPlant> groundPlants;
    static constexpr unsigned maxPlantShots = 12;
    std::vector<Body> plantShots;
    std::vector<CloudRider> clouds;
    int riddenCloud = -1;
    std::vector<Seesaw> seesaws;
    std::vector<SwingPlatform> swings;
    std::vector<CloudPlatform> cloudPlatforms;
    std::vector<RockingMushroom> mushrooms;
    std::vector<RideHeightMushroom> heightMushrooms;
    auto activeHeightMushrooms() const {
        return std::span(heightMushrooms).subspan(firstHeight, lastHeight - firstHeight);
    }
    CourseRandom capRandom{};
    std::vector<LaunchPad> launchers;
    std::vector<Spring> springs;
    auto activeSprings() const {
        return std::span(springs).subspan(firstSpring, lastSpring - firstSpring);
    }
    std::vector<Pulley> pulleys;
    std::vector<Tightrope> ropes;
    struct Thwomp {
        enum State : std::uint8_t { Waiting, Warning, Shaking, Falling, Landed, Rising };
        int y = 0, velocity = 0;
        State state = Waiting;
        unsigned timer = 0;
        int shake() const;
        unsigned face() const;
    };
    std::vector<Thwomp> thwomps;
    std::vector<LavaBubble> bubbles;
    int lavaHeight = 0, nextLavaHeight = 0; // Fixed12 surface origin, positive down.
    std::vector<MovingStone> stones;
    std::vector<unsigned> activeStones;
    // Each synchronized group has its own clock. The supported rooms
    // have at most twelve live tips across both groups.
    SnakeBlock snake, secondSnake;
    std::vector<SpikeBallMotion> spikeBalls;
    std::vector<BurnerMotion> burners;
    std::vector<FirebarMotion> firebars;
    struct Region {
        std::uint8_t number = 0, passed = 0;
        bool pending = false;
    } region;
    struct SkewerWindow {
        unsigned first = 0, count = 0;
        std::array<int, 12> tips{};
        unsigned age[2]{}, started = 0;
    } skewers;
    std::vector<Whomp> whomps;
    WhompPatrol guard;
    std::vector<ChainChomp> chainChomps;
    std::vector<ScatterCoin> scatterCoins;
    std::vector<DryBones> dryBones;
    struct {
        bool driven = false, active = false, diving = false;
        std::uint16_t angle = 0;
        std::int16_t idleAngle = 0;
        int speed = 0;
        const Course::Spawn *tornado = nullptr;
        int offset = 0, exitSpeed = 0;
        unsigned liftDelay = 0;
    } spin;
    unsigned starCoinMask = 0;
    struct Ring {
        static constexpr unsigned duration = 0x36 * 10;
        unsigned age = 0, collected = 0, rewardDelay = 0;
        bool active() const {
            return age && age <= duration;
        }
    } ring;
    bool atCheckpoint() const {
        return retryRoom != nullptr;
    }
    struct FlagFlight {
        static constexpr unsigned follow = 48, arc = 64;
        unsigned frame = 0;
        int x = 0, y = 0, target = 0; // screen space at release, fixed12
    } flag;
    Form form = Form::Small;
    unsigned megaTimer = 0;
    unsigned transform = 0, protection = 0, star = 0, extraLives = 0;
    float verticalScale() const;
    bool megaScale() const {
        return form == Form::Mega || (transform && previous == Form::Mega);
    }
    bool firePalette() const;
    Reward storedPower() const {
        return reserveBox.power;
    }
    bool useReserve();
    int facing = 1;
    unsigned coins = 0, stomps = 0, deaths = 0, stride = 0, ticks = 0;
    unsigned stompChain() const {
        return stompChainCount;
    }
    unsigned starChain() const {
        return starChainCount;
    }
    const CarryMotion &carryMotion() const {
        return carry;
    }
    const FireAttack &fireAttack() const {
        return fireMotion;
    }
    bool hasShell() const {
        return carryingShell;
    }
    unsigned slideChain() const {
        return slipChainCount;
    }
    std::vector<Course::Spawn> dirty;
    unsigned transfers = 0, sideExits = 0;
    std::bitset<Course::placedCapacity> placedCoinMask;
    struct Dune {
        struct Point {
            int x, rise;
        };
        static std::array<Point, 12> profile(bool trough);
        static int bottom(bool trough);
        bool trough = false;
        int fraction = 0, previous = 0;
        int line(int localX, int *angle = nullptr, bool carried = false) const;
    };
    std::vector<Dune> dunes;
    struct DipSegment {
        int depth = 0, rise = 0x200;
        unsigned hold = 0;
    };
    // Only the active room owns segment storage. Positive Y points down.
    std::vector<DipSegment> dipFloor;
    WaveFloor waveFloor;
    struct Dip {
        int first = 0, depth = 0, target = 0;
    } dip;
    struct Button {
        unsigned contacts = 0, remaining = 0;
        bool revealed = false, spent = false;
        int drop = 0, speed = 0, shift = 0;
    };
    std::vector<Button> sandButtons;
    struct Strip {
        // The thirty straight segments share one fixed-point spacing.
        int spacing = Body::unit, speed = 0, target = 0x4800;
        unsigned delay = 0;
        bool rider = false, used = false, broken = false;
        int length() const { return 30 * spacing; }
        void advance();
    };
    std::vector<Strip> strips;
    bool stripSwitchSpent = false;
    std::uint8_t castleSwitches = 0; // one permanent switch per puzzle view
    unsigned brickStep = 0, brickDelay = 0;
    bool blueActive = false;
    struct StairFade {
        unsigned step = 3, age = 0;
        bool raised = false;
    } stairs;
    bool timedDoors = false;
    std::vector<std::int16_t> fingerAngles;
    const Snowfield::FlyingCoin &hiddenBlock() const {
        return snow.flying;
    }
    unsigned short waterTimer = 0, upperWaterTimer = 0;
    unsigned upperSwitchContacts = 0;
    std::uint8_t raisedWaterFlags = 0;
    // Signed fixed12 step. The course encodes speed in seven bits
    // shifted left by eight, so the largest step is 0x7f00.
    std::int16_t sewerRiseStep = 0;
    bool upperSwitchVisible() const {
        return course->upperWaterSwitch && waterTimer > course->waterSwitch->resetDelay;
    }
    unsigned waterTicks = 0, switchContacts = 0, submergedTicks = 0;
    static constexpr unsigned currentPauseTicks = 0x36 * 10;
    unsigned currentPause = 0;
    unsigned redTicks = 0;
    struct NetGrip {
        bool active = false, behind = false, release = false, vine = false;
        // The entrance vine and the brick vine are in separate rooms.
        std::uint8_t entrance = 0, grab = 0;
        int vineX = 0, tip = 0, stop = 0;
        int brake = 0; // last airborne horizontal acceleration
        int lowest = 0; // lowest spark edge in fixed12
        unsigned shock = 0;
        unsigned frame = 0, punch = 0;
        unsigned flipped = 0, turning = 0;
        int step = 0, dx = 0, dy = 0;
        std::uint16_t angle = 0;
    } net;
    struct NetKoopa {
        enum class Motion : std::uint8_t { Traverse, Climb, Windup, Jump };
        // The two one-shot clips switch state before their final sample.
        static constexpr unsigned frames[] = {25, 30, 15, 13};
        static constexpr unsigned duration(Motion m) {
            return 8 * frames[unsigned(m)];
        }
        int x = 0, y = 0; // fixed12, positive Y down
        std::uint16_t angle = 0x8000;
        std::int8_t facing = 0; // positive moves right or up, zero until spawn
        std::uint8_t frame = 0; // animation time in eighths of a frame
        bool behind = false, defeated = false;
        Motion motion = Motion::Traverse;
        std::uint8_t air = 0;
        bool turning() const {
            return angle != (behind ? 0 : 0x8000);
        }
        // Contact changes sides immediately. The rendered depth follows
        // the shell halfway through the turn, when it is edge-on.
        bool farSide() const {
            return angle == 0x4000 || angle == 0xc000 ? behind : angle < 0x4000 || angle > 0xc000;
        }
    };
    std::vector<NetKoopa> netKoopas;
    Body sparkPosition(const Course::Spark &spark) const;
    // Wall-walk ledges use the same origin while standing and hanging.
    // The jump from the ledge retains its own speed limits until landing.
    struct Ledge {
        enum Phase { Free, Walk, Lower, Catch, Hang, Up, Jump } phase = Free;
        unsigned frame = 0;
        bool attached() const {
            return phase != Free && phase != Jump;
        }
        bool below() const {
            return attached() && phase != Walk;
        }
    } ledge;
    // Ceiling hand-over-hand travel, in half animation frames.
    bool hanging = false;
    unsigned handFrame = 0;
    bool swimming = false;
    unsigned strokeTicks = 0;
    bool stroking() const {
        return swimming && held;
    }
    struct Barrel {
        int x, y, velocity = 0;
        enum Phase : unsigned char { Float, Lower, Sink, Rise, Recover } phase = Float;
        bool ridden = false;
        unsigned short turn = 0x4000;
        unsigned spin = 0;
    };
    std::vector<Barrel> barrels;
    std::vector<Snowfield::Growing> growingBlocks;
    std::vector<Snowfield::FlyingCoin> flyingRow;
    std::size_t nextFlyingBlock = 0;
    void advanceBarrels(const Body &before);
    struct Tide {
        enum Phase : unsigned char { Cycle, Move, Damp, Hold } phase = Cycle;
        bool falling = false;
        unsigned short index = 191;
        int speed = 0, offset = 0, amplitude = 0, delay = 0;
    } tide;
    void advanceTide(const Course::Water &water);
    int waterRise = 0;
    int waterContactLevel() const {
        return course->water->level * Body::unit - waterRise + sewerRiseStep;
    }
    int waterLevel() const {
        return course->water->level - (waterRise >> 12);
    }
    unsigned doors = 0;
    struct Door {
        // Walk one pixel per tick after the opening clip, then fade
        // inside the final four pixels. The exit is a free drop.
        static constexpr unsigned opening = 30, fade = 16, reveal = 35;
        // A door on both sides plays the destination's opening and
        // closing clips around the colour fade before control resumes.
        static constexpr unsigned emerge = 2 * opening + fade + 11;
        bool entering = false, arena = false, bridge = false, passage = false, drop = false, paired = false,
             house = false;
        std::uint8_t mirror = 0;
        unsigned age = 0, closeAt = 0, transferAt = 0, exitWait = 0;
        // The Ghost House reveals the room before the door starts to open.
        unsigned revealHold() const {
            return paired ? emerge + (house ? 41 : 0) : passage ? 41 : arena ? 44 : 0;
        }
        // An unpaired exit stands on the floor and takes its first
        // simulation step on the last update of the reveal.
        unsigned netReveal() const {
            return paired ? reveal + revealHold() : reveal - 1;
        }
        void schedule(unsigned approach, bool fromNets) {
            closeAt = opening + approach + fade;
            // The third tower loads its arena one step earlier than
            // either of the previous two on a clean boot.
            unsigned arenaHold = fromNets ? 119 : 120;
            transferAt = closeAt + (bridge ? 142 : arena ? arenaHold : drop ? 131 : passage ? 115 : house ? 94 : 66);
        }
    } door;
    struct Cannon {
        enum Phase { Free, Align, Sink, Carry, Launch } phase = Free;
        const Course::LaunchPipe *pipe = nullptr;
        int bend() const;
        unsigned frame = 0;
    } cannon;
    WorldCannon warp;
    std::array<std::int16_t, 2> slideTurn() const;
    bool slipping = false, crouched = false;
    struct BlueShell {
        static constexpr int speed = 0x2c00;
        bool active = false;
        std::uint16_t angle = 0;
    } blueShell;
    unsigned slideHits = 0;
    std::vector<bool> openManholes;
    // One byte per gate. 1 is contact, 2..17 open the flap, 18 holds it.
    // The remaining steps play the short rebound and close the gate.
    std::vector<std::uint8_t> gateAges;
    static constexpr unsigned gateOpen = 18;
    static int gateTurn(const Course::Gate &gate, unsigned age);
    int sliding() const {
        return slideSide;
    }
    int doorCenter() const {
        return transit.targetX / Body::unit;
    }
    explicit Stage(Course &room);
    explicit Stage(const Level &rooms);
    unsigned completedStars = 0;
    unsigned rememberedStars() const;
    unsigned totalStars() const;
    void replay();
    // Each bit represents 128 horizontal pixels, covering the 512-cell
    // room. Column indices wrap conservatively at either boundary.
    static constexpr std::uint64_t pickupBand(int pixel) {
        return std::uint64_t{1} << ((unsigned(pixel) >> 7) & 63);
    }
    std::uint64_t starCoinBands = 0;
    unsigned spinningTurn = 0, movingCoins = 0;
    bool alternateExit() const;
    std::optional<Address> nextAddress() const;
    bool canAdvance() const;
    bool advance();
    bool advance(const Level &next);
    bool onBoard() const {
        return riding;
    }
    Course &room() const {
        return *course;
    }
    Pipe pipe() const {
        return transit.mouth;
    }
    bool insidePipe() const {
        return transit.pathTicks >= 0;
    }
    int pipeEdge() const {
        return transit.edge;
    }
    // StartDeadPose, then StartDeathRise at the end of the pause.
    static constexpr unsigned deathPause = 31, deathFlight = 77;
    unsigned swimDeathTick() const {
        return submergedDeath ? deathTicks : 0;
    }
    bool dying() const {
        return deathTicks != 0;
    }
    void restart();
    const Bellows &pump() const {
        return bellows;
    }
    void step(Controls input);
    g3::Camera camera(bool collision = false) const;

    struct Dossy {
        int x = 0, y = 0, baseY = 0, speed = 0, cosine = 0, sine = 0;
        unsigned target = 0, clip = 0, frame = 0, boost = 0;
        std::uint16_t bob = 0, sway = 0, yaw = 0x4000;
        bool started = false, stopped = false, occupied = false;
        bool lowered = false, reverse = false;
        std::uint8_t start = 0;
        void advance(const Course::SwampPath &path, bool rider, bool dive);
    } swimmer;
    struct Drawbridge {
        // A nine-tile leaf either side of the opening. The start angle
        // and both hold times are set by the 0x91133000 course variant.
        static constexpr int length = 9 * 16;
        unsigned phase = 0;
        int angle = 0x1800;
        bool active = false;
        bool advance(Course::Spawn centre, int cameraX, Body &player, const Body &before, int &slope);
    };
    std::vector<Drawbridge> drawbridges;
    struct CeilingSpiny {
        Body body;
        int yaw = 0;
        enum Phase { Waiting, Walk, Turn, Drop, Slide, Gone } phase = Waiting;
        bool left = false;
        unsigned frame = 0;
    };
    std::vector<CeilingSpiny> ceilingSpinies;
    void advanceCeilingSpinies(int cameraX, int halfWidth, int halfHeight);
    struct BobOmb {
        Body body;
        unsigned origin; // zero for a pipe, otherwise a bit in activeBombs
        int yaw;
        bool left;
        enum Phase : unsigned char { Walk, Emerge, Turn, Lit, Held, Kick, Blast, Flight } phase = Walk;
        unsigned char frame = 0, timer = 0, fuse = 0, grace = 0;
    };
    std::vector<BobOmb> bobOmbs;
    std::array<unsigned, 2> bombTimers{};
    unsigned activeBombs = 0;
    int bombColumn = -1;
    void advanceBobOmbs(Course::ViewOrigin, int halfWidth, int halfHeight, bool diving);
    struct Wiggler {
        // Only the last 72 steps and 12 animation samples are read
        // for the normal size. Independent cursors let a stomp freeze
        // position history while the animation travels down the body.
        struct Point {
            int x, y, yaw;
        };
        struct Frame {
            unsigned char clip, frame;
        };
        std::array<Point, 80> trail;
        std::array<Frame, 16> frames{};
        std::array<unsigned char, 5> delay{};
        Body head;
        unsigned origin, cursor = 0, animation = 0, turn = 0, pause = 0, reverse = 40, pulse = 0;
        unsigned walkFrame = 0;
        int facing;
        bool angry = false;
        Point point(unsigned index) const {
            return trail[(cursor + trail.size() - delay[index]) % trail.size()];
        }
        Frame pose(unsigned index) const {
            return frames[(animation - 3 * index) & 15];
        }
        Wiggler(const Course::WigglerSpawn &, unsigned index, int direction);
    };
    std::vector<Wiggler> wigglers;
    unsigned liveWigglers = 0;
    int wigglerColumn = 0;
    void advanceWigglers(Course::ViewOrigin view, int halfWidth, int halfHeight, bool diving);
    struct Scuttlebug {
        enum Phase { Waiting, Lowering, Hanging, Falling, Walking, Jump, Chase, Braking, Flattened };
        Body body;
        int anchorX, anchorY;
        Phase phase;
        unsigned age = 0, frame = 0;
        int length = 0, speed = 0, timer = 0, direction = 1;
        std::uint8_t reach = 0;
        bool retracting = false, cycled = false;
    };
    struct WebState {
        struct Creator {
            unsigned delay = 0, count = 0;
        };
        std::array<Creator, 3> creators{};
        unsigned spawned = 0;
    } webState;
    std::vector<Scuttlebug> scuttlebugs;
};
} // namespace native
