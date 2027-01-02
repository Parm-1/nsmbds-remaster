// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "movement.hpp"

namespace native {
// World 1-4 from the normal Small Mario start. Collect the Mini Mushroom,
// backtrack through the low passage and press Down at the narrow rim.
// Use the right wall to reach Star Coin 1 and the left ledge to return.
// Take the low path for Star Coin 3, then double back to the flag route.
constexpr unsigned miniPipeTicks = 4556;
inline Controls miniPipe(unsigned tick) {
    constexpr unsigned approach = 430;
    if (tick < approach) {
        return Controls::ridge(Controls::duelTicks + tick);
    }
    static constexpr Controls::Run inputs[] = {
        {55, 1},        {8, -1},        {14, -1, true}, {3, -1},       {27, 1},           {20, 1, true},  {100, -1},
        {18, -1, true}, {100, -1},      {3, -1, true},  {63, -1},      {15, 0, false, 1}, {355, 1},       {40, 1, true},
        {48, 1},        {34, -1, true}, {90, -1},       {115, 1},      {159, -1},         {32, -1, true}, {65, -1},
        {25, 1},        {45, 1, true},  {296, 1},       {40, 1, true}, {320, 1},          {20, 1, true},  {80, 1},
        {41, 1, true},  {40, 1},        {46, 1, true},  {138, 1},      {26, 1, true},     {340, 1},       {53, -1},
        {36, -1, true}, {70, -1},       {25, -1, true}, {50, -1},      {65, 1},           {48, 1, true},  {154, 1},
        {36, 1, true},  {170, 1},       {40, 1, true},  {80, 1},       {35, 1, true},     {443, 1}};
    return Controls::sprint<inputs>(tick - approach);
}

// World 2-4 with Mini form carried in. Back into the gap to the
// left of the high wall. Drop past both plants, reverse in midair
// and sprint left on the water into the short pipe. Jump back over
// the pipe in the destination view and take the red flag.
constexpr unsigned miniOasisTicks = 1783;
inline Controls miniOasis(unsigned tick) {
    static constexpr Controls::Run inputs[] = {
        {132, 1}, {45, 1, true}, {89, 1}, {45, 1, true}, {30, 1}, {58, 1, true}, {270, 1}, {34, -1},
        {89, 1},  {264, -1},     {100, 1}, {15, 1, true}, {125, 1}, {55, 1, true}, {432, 1}};
    return Controls::sprint<inputs>(tick);
}

// Keep the first Star Coin route through the pit. Grow at the next
// question block, pound through the two bricks and enter the side pipe.
// Hit the P Switch block, then use the temporary steps on the way back.
// Double back over the hill and crouch through the low gap both ways.
constexpr unsigned ridgeStarsTicks = 5701;
inline Controls ridgeStars(unsigned tick) {
    constexpr unsigned approach = 2491;
    if (tick < approach) {
        return miniPipe(tick);
    }
    static constexpr Controls::Run inputs[] = {
        {15, 1, true},  {29, -1},          {165, 0},       {20, 1},        {31, 1, true},     {50, 1},
        {13, -1, true}, {38, 0, false, 1}, {243, -1},      {157, 1},       {12, 1, true},     {80, -1},
        {45, 1},        {42, 1, true},     {23, 1},        {20, -1, true}, {28, -1},          {25, -1, true},
        {12, -1},       {38, -1, true},    {80, -1},       {40, 1},        {10, 1, true},     {209, 1},
        {5, 1, true},   {260, 1},          {34, -1, true}, {30, -1},       {15, -1, true},    {148, -1},
        {77, 1},        {24, 0, false, 1}, {55, 1},        {37, -1},       {22, 0, false, 1}, {104, -1},
        {40, 1},        {38, 1, true},     {181, 1},       {38, 1, true},  {90, 1},           {42, 1, true},
        {22, 1},        {31, 1, true},     {492, 1}};
    return Controls::sprint<inputs>(tick - approach);
}
} // namespace native
