#include "course_session.hpp"
#include "crusher_stars.hpp"
#include "door_detours.hpp"
#include "dry_stars.hpp"
#include "moray_stars.hpp"
#include "progress.hpp"
#include "mini_castle.hpp"
#include "mini_pipe.hpp"
#include "oasis_stars.hpp"
#include "coin_passages.hpp"
#include "sky_stars.hpp"
#include "mini_haunt.hpp"
#include "pipe_stars.hpp"
#include "steer_stars.hpp"
#include "mini_maze.hpp"
#include "mini_striders.hpp"
#include "cliff_routes.hpp"
#include "mini_detours.hpp"
#include "finger_dip.hpp"
#include "mini_sky.hpp"
#include "sky_bonus.hpp"
#include "shell_passage.hpp"
#include "cloud_stars.hpp"
#include "desert_stars.hpp"
#include "drain_secret.hpp"
#include "frost_secret.hpp"
#include "swamp_secret.hpp"
#include "tide_clouds.hpp"
#include "world_one_stars.hpp"
#include "tower_passage.hpp"
#include "wheel_bonus.hpp"
#include "skyway_secret.hpp"
#include "world_three_stars.hpp"
#include "manor_secret.hpp"
#include "sand_stars.hpp"
#include "swing_stars.hpp"
#include "frame_clock.hpp"
#include "g3/vulkan.hpp"
#include "sdl_window.hpp"
#include <algorithm>
#include <bit>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <ctime>
#include <iostream>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace {
using native::Controls;

struct Route {
    std::string_view name;
    Controls (*read)(unsigned);
    unsigned ticks;
    std::string_view start{};
    unsigned exits = 0;
    native::Form form = native::Form::Small;
    unsigned releaseTick = ~0u;
    native::Reward reserve = native::Reward::None;
};
constexpr Route routes[] = {
    {"run", Controls::benchmark, 450},
    {"mushroom", Controls::mushroom, 450},
    {"idle", [](unsigned) { return Controls{}; }, 450},
    {"hill", Controls::damageRoute, Controls::hillTicks, "1-1"},
    {"damage", Controls::damageRoute, Controls::contactTicks, "1-1"},
    {"triple", Controls::pipeRoute, Controls::contactTicks, "1-1"},
    {"pipe", Controls::pipeRoute, Controls::pipeTicks, "1-1"},
    {"finish", Controls::finishRoute, Controls::finishTicks, "1-1"},
    {"fire", Controls::fireRoute, Controls::fireTicks, "1-1"},
    {"opening-vine", native::openingVine, native::openingVineTicks, "1-1"},
    {"stars", Controls::starRoute, Controls::starTicks, "1-1"},
    {"relay", Controls::relay, Controls::relayTicks, "1-1", 1},
    {"relay-bonus", native::relayBonus, native::relayBonusTicks, "1-1", 1},
    {"relay-stars", native::relayStars, native::relayStarsTicks, "1-1", 1},
    {"relay-secret", native::relaySecret, native::relaySecretTicks, "1-1", 1},
    {"canopy", Controls::canopy, Controls::canopyTicks, "1-1", 2},
    {"summit", Controls::summit, Controls::summitTicks, "1-1", 2},
    {"tower", Controls::tower, Controls::towerTicks, "1-1", 3},
    {"ascent", Controls::ascent, Controls::ascentTicks, "1-1", 3},
    {"vault", Controls::vault, Controls::vaultTicks, "1-1", 3},
    {"spire", Controls::spire, Controls::spireTicks, "1-1", 3},
    {"shell-passage", native::shellPassage, native::shellPassageTicks, "1-7", 0, native::Form::Small,
     native::shellReleaseTick, native::Reward::Shell},
    {"tower-passage", native::towerPassage, native::towerPassageTicks, "1-7"},
    {"walls", Controls::walls, Controls::wallsTicks, "1-7"},
    {"duel", Controls::duel, Controls::duelTicks, "1-1", 3},
    {"ridge", Controls::ridge, Controls::ridgeTicks, "1-1", 4},
    {"sky-stars", native::skyStars, native::skyStarsTicks, "1-5"},
    {"sky", Controls::sky, Controls::skyTicks, "1-1", 5},
    {"castle", Controls::castle, Controls::castleTicks, "1-1", 6},
    {"castle-clear", Controls::castleClear, Controls::castleClearTicks, "1-1", 6},
    {"hall", Controls::hall, Controls::hallTicks, "1-8"},
    {"bridge", Controls::bridge, Controls::bridgeTicks, "1-8"},
    {"desert", Controls::desert, Controls::desertTicks, "2-1"},
    {"desert-stars", native::desertStars, native::desertStarsTicks, "2-1"},
    {"dunes", Controls::dunes, Controls::dunesTicks, "1-1", 7},
    {"cloud", Controls::cloud, Controls::cloudTicks, "2-2"},
    {"cloud-stars", native::cloudStars, native::cloudStarsTicks, "2-2"},
    {"cloud-run", Controls::cloudRun, Controls::cloudRunTicks, "1-1", 8},
    {"chute", Controls::chute, Controls::chuteTicks, "2-3"},
    {"chute-run", Controls::chuteRun, Controls::chuteRunTicks, "1-1", 9},
    {"sewer", Controls::sewer, Controls::sewerTicks, "2-3"},
    {"sewer-run", Controls::sewerRun, Controls::sewerRunTicks, "1-1", 9},
    {"flood", Controls::flood, Controls::floodTicks, "2-3"},
    {"flood-run", Controls::floodRun, Controls::floodRunTicks, "1-1", 9},
    {"drain", Controls::drain, Controls::drainTicks, "2-3"},
    {"drain-secret", native::drainSecret, native::drainSecretTicks, "2-3"},
    {"drain-run", Controls::drainRun, Controls::drainRunTicks, "1-1", 9},
    {"mini-oasis", native::miniOasis, native::miniOasisTicks, "2-4", 0, native::Form::Mini},
    {"oasis-stars", native::oasisStars, native::oasisStarsTicks, "2-4"},
    {"oasis", Controls::oasis, Controls::oasisTicks, "2-4"},
    {"oasis-run", Controls::oasisRun, Controls::oasisRunTicks, "1-1", 10},
    {"wheel-bonus", native::wheelBonus, native::wheelBonusTicks, "2-8"},
    {"wheels", Controls::wheels, Controls::wheelsTicks, "2-8"},
    {"wheels-run", Controls::wheelsRun, Controls::wheelsRunTicks, "1-1", 11},
    {"blocks", Controls::blocks, Controls::blocksTicks, "2-5"},
    {"blocks-run", Controls::blocksRun, Controls::blocksRunTicks, "1-1", 12},
    {"drift", Controls::drift, Controls::driftTicks, "2-6"},
    {"drift-run", Controls::driftRun, Controls::driftRunTicks, "1-1", 13},
    {"iron", Controls::iron, Controls::ironTicks, "2-9"},
    {"iron-run", Controls::ironRun, Controls::ironRunTicks, "1-1", 14},
    {"barrage", Controls::barrage, Controls::barrageTicks, "2-9"},
    {"barrage-run", Controls::barrageRun, Controls::barrageRunTicks, "1-1", 14},
    {"mummy", Controls::mummy, Controls::mummyTicks, "2-9"},
    {"ridge-stars", native::ridgeStars, native::ridgeStarsTicks, "1-4"},
    {"mini-pipe", native::miniPipe, native::miniPipeTicks, "1-4"},
    {"mini-castle", native::miniCastle, native::miniCastleTicks, "2-9"},
    {"mummy-run", Controls::mummyRun, Controls::mummyRunTicks, "1-1", 14},
    {"shore", Controls::shore, Controls::shoreTicks, "3-1"},
    {"shore-run", Controls::shoreRun, Controls::shoreRunTicks, "1-1", 15},
    {"shoal", Controls::shoal, Controls::shoalTicks, "3-1"},
    {"shoal-run", Controls::shoalRun, Controls::shoalRunTicks, "1-1", 15},
    {"jets", Controls::jets, Controls::jetsTicks, "3-1"},
    {"jets-run", Controls::jetsRun, Controls::jetsRunTicks, "1-1", 15},
    {"treetops", Controls::treetops, Controls::treetopsTicks, "3-2"},
    {"treetops-run", Controls::treetopsRun, Controls::treetopsRunTicks, "1-1", 16},
    {"skyway", Controls::skyway, Controls::skywayTicks, "3-2"},
    {"skyway-stars", native::skywayStars, native::skywayStarsTicks, "3-2"},
    {"skyway-secret", native::skywaySecret, native::skywaySecretTicks, "3-2"},
    {"skyway-run", Controls::skywayRun, Controls::skywayRunTicks, "1-1", 16},
    {"fence", Controls::fence, Controls::fenceTicks, "3-8"},
    {"fence-run", Controls::fenceRun, Controls::fenceRunTicks, "1-1", 17},
    {"dodge", Controls::dodge, Controls::dodgeTicks, "3-8"},
    {"dodge-run", Controls::dodgeRun, Controls::dodgeRunTicks, "1-1", 17},
    {"doorway", Controls::doorway, Controls::doorwayTicks, "3-8"},
    {"doorway-run", Controls::doorwayRun, Controls::doorwayRunTicks, "1-1", 17},
    {"loft", Controls::loft, Controls::loftTicks, "3-8"},
    {"loft-run", Controls::loftRun, Controls::loftRunTicks, "1-1", 17},
    {"tower3", Controls::tower3, Controls::tower3Ticks, "3-8"},
    {"tower3-stars", native::towerStars, native::towerStarsTicks, "3-8", 0, native::Form::Small,
     native::towerStarsRelease, native::Reward::Mushroom},
    {"tower3-run", Controls::tower3Run, Controls::tower3RunTicks, "1-1", 17},
    {"reef", Controls::reef, Controls::reefTicks, "3-3"},
    {"reef-run", Controls::reefRun, Controls::reefRunTicks, "1-1", 18},
    {"coral", Controls::coral, Controls::coralTicks, "3-3"},
    {"coral-run", Controls::coralRun, Controls::coralRunTicks, "1-1", 18},
    {"surge", Controls::surge, Controls::surgeTicks, "3-3"},
    {"surge-run", Controls::surgeRun, Controls::surgeRunTicks, "1-1", 18},
    {"lagoon", Controls::lagoon, Controls::lagoonTicks, "3-3"},
    {"lagoon-stars", native::lagoonStars, native::lagoonStarsTicks, "3-3"},
    {"lagoon-run", Controls::lagoonRun, Controls::lagoonRunTicks, "1-1", 18},
    {"manor", Controls::manor, Controls::manorTicks, "5-8"},
    {"manor-stars", native::manorStars, native::manorStarsTicks, "5-8"},
    {"manor-secret", native::manorSecret, native::manorSecretTicks, "5-8"},
    {"manor-run", Controls::manorRun, Controls::manorRunTicks, "1-1", 25},
    {"caps", Controls::caps, Controls::capsTicks, "5-4"},
    {"caps-run", Controls::capsRun, Controls::capsRunTicks, "1-1", 26},
    {"petey", Controls::petey, Controls::peteyTicks, "5-10"},
    {"petey-run", Controls::peteyRun, Controls::peteyRunTicks, "1-1", 27},
    {"cliff", Controls::cliff, Controls::cliffTicks, "6-1"},
    {"cliff-hang", native::cliffHang, native::cliffHangTicks, "6-1"},
    {"mini-cliff", native::miniCliff, native::miniCliffTicks, "6-1", 0, native::Form::Small,
     native::miniCliffRelease, native::Reward::Mini},
    {"cliff-run", Controls::cliffRun, Controls::cliffRunTicks, "1-1", 28},
    {"tide", Controls::tide, Controls::tideTicks, "6-2"},
    {"tide-clouds", native::tideClouds, native::tideCloudsTicks, "6-2"},
    {"tide-run", Controls::tideRun, Controls::tideRunTicks, "1-1", 29},
    {"tower6", Controls::tower6, Controls::tower6Ticks, "6-9"},
    {"tower6-run", Controls::tower6Run, Controls::tower6RunTicks, "1-1", 30},
    {"forest", Controls::forest, Controls::forestTicks, "6-3"},
    {"forest-run", Controls::forestRun, Controls::forestRunTicks, "1-1", 31},
    {"firebars", Controls::firebars, Controls::firebarsTicks, "6-4"},
    {"firebars-run", Controls::firebarsRun, Controls::firebarsRunTicks, "1-1", 32},
    {"lava-tower", Controls::lavaTower, Controls::lavaTowerTicks, "6-10"},
    {"lava-tower-run", Controls::lavaTowerRun, Controls::lavaTowerRunTicks, "1-1", 33},
    {"whirlpool", Controls::whirlpool, Controls::whirlpoolTicks, "6-5"},
    {"whirlpool-run", Controls::whirlpoolRun, Controls::whirlpoolRunTicks, "1-1", 34},
    {"sand-spin", Controls::sandSpin, Controls::sandSpinTicks, "6-7"},
    {"sand-stars", native::sandStars, native::sandStarsTicks, "6-7"},
    {"swing-path", Controls::swingPath, Controls::swingPathTicks, "6-8"},
    {"swing-stars", native::swingStars, native::swingStarsTicks, "6-8"},
    {"swamp-secret", native::swampSecret, native::swampSecretTicks, "4-1"},
    {"swamp-ride", Controls::swampRide, Controls::swampRideTicks, "4-1"},
    {"cloud-climb", Controls::cloudClimb, Controls::cloudClimbTicks, "4-2"},
    {"eel-crossing", Controls::eelCrossing, Controls::eelCrossingTicks, "4-3"},
    {"wiggler-trail", Controls::wigglerTrail, Controls::wigglerTrailTicks, "4-4"},
    {"bomb-stars", native::bombStars, native::bombStarsTicks, "4-5"},
    {"bomb-passage", native::bombPassage, native::bombPassageTicks, "4-5"},
    {"bomb-bridges", Controls::bombBridges, Controls::bombBridgesTicks, "4-5"},
    {"deep-swamp", Controls::deepSwamp, Controls::deepSwampTicks, "4-6"},
    {"mini-battery", native::miniBattery, native::miniBatteryTicks, "7-5", 0, native::Form::Small,
     native::miniBatteryRelease, native::Reward::Mini},
    {"mega-battery", native::megaBattery, native::megaBatteryTicks, "7-5", 0, native::Form::Small,
     native::miniBatteryRelease, native::Reward::Mini},
    {"bomb-battery", Controls::bombBattery, Controls::bombBatteryTicks, "7-5"},
    {"bomb-battery-secret", Controls::bombBatterySecret, Controls::bombBatterySecretTicks, "7-5"},
    {"mini-haunt", native::miniHaunt, native::miniHauntTicks, "4-8", 0, native::Form::Mini},
    {"ghost-stars", native::ghostStars, native::ghostStarsTicks, "4-8", 0, native::Form::Small,
     native::ghostStarsRelease, native::Reward::Mini},
    {"ghost-return", native::ghostReturn, native::ghostReturnTicks, "4-8"},
    {"ghost-switch", native::ghostSwitch, native::ghostSwitchTicks, "4-8"},
    {"turntable-house", Controls::turntableHouse, Controls::turntableHouseTicks, "4-8"},
    {"frame-tower", Controls::frameTower, Controls::frameTowerTicks, "4-9"},
    {"swing-castle", Controls::swingCastle, Controls::swingCastleTicks, "4-10"},
    {"thunder-castle", Controls::thunderCastle, Controls::thunderCastleTicks, "7-11"},
    {"finger-house", Controls::fingerHouse, Controls::fingerHouseTicks, "7-9"},
    {"finger-stars", native::fingerStars, native::fingerStarsTicks, "7-9"},
    {"finger-dip", native::fingerDip, native::fingerDipTicks, "7-9"},
    {"finger-house-secret", Controls::fingerSecret, Controls::fingerSecretTicks, "7-9"},
    {"sky-pipes", Controls::skyPipes, Controls::skyPipesTicks, "7-8"},
    {"wave-ride", Controls::waveRide, Controls::waveRideTicks, "7-3"},
    {"steer", Controls::steer, Controls::steerTicks, "7-2"},
    {"steer-stars", native::steerStars, native::steerStarsTicks, "7-2", 0, native::Form::Small,
     native::steerStarsRelease, native::Reward::Shell},
    {"cloud-rails", Controls::cloudRails, Controls::cloudRailsTicks, "7-1"},
    {"cloud-rails-bonus", Controls::cloudRailsBonus, Controls::cloudRailsBonusTicks, "7-1"},
    {"sky-rails", Controls::skyRails, Controls::skyRailsTicks, "7-7"},
    {"stone-tower", Controls::stoneTower, Controls::stoneTowerTicks, "7-10"},
    {"mini-sky", native::miniSky, native::miniSkyTicks, "7-4", 0, native::Form::Mini},
    {"sky-spin", Controls::skySpin, Controls::skySpinTicks, "7-4"},
    {"sky-bonus", native::skyBonus, native::skyBonusTicks, "7-4", 0, native::Form::Super},
    {"sky-vine", Controls::skyVine, Controls::skyVineTicks, "7-6"},
    {"sky-vine-secret", Controls::skyVineSecret, Controls::skyVineSecretTicks, "7-6"},
    {"vine-wheels", Controls::vineWheels, Controls::vineWheelsTicks, "4-7"},
    {"brick-run", Controls::brickRun, Controls::brickRunTicks, "5-7"},
    {"pulse-caps-stars", Controls::vineRoom, Controls::vineRoomTicks, "5-5"},
    {"pulse-caps", Controls::pulseCaps, Controls::pulseCapsTicks, "5-5"},
    {"ice-fields", Controls::iceFields, Controls::iceFieldsTicks, "5-6"},
    {"ice-shell", native::iceShell, native::iceShellTicks, "5-6", 0, native::Form::Small, native::iceShellReleaseTick, native::Reward::Shell},
    {"spin-river", Controls::spinRiver, Controls::spinRiverTicks, "2-7"},
    {"spin-river-secret", Controls::spinRiverSecret, Controls::spinRiverSecretTicks, "2-7"},
    {"shark-shell", native::sharkShell, native::sharkShellTicks, "1-6"},
    {"sharks", Controls::sharks, Controls::sharkTicks, "1-6"},
    {"striders", Controls::striders, Controls::striderTicks, "3-4"},
    {"mini-striders", native::miniStriders, native::miniStridersTicks, "3-4", 0, native::Form::Small,
     native::miniStridersRelease, native::Reward::Mini},
    {"jumping-fish", Controls::jumpingFish, Controls::jumpingFishTicks, "3-6"},
    {"pipe-maze", Controls::pipeMaze, Controls::pipeMazeTicks, "3-5"},
    {"pipe-stars", native::pipeStars, native::pipeStarsTicks, "3-5"},
    {"warp-1", Controls::warp, Controls::warpTicks, "1-9"},
    {"warp-2", Controls::warp, Controls::warpTicks, "2-10"},
    {"warp-3", Controls::warp, Controls::warpTicks, "3-10"},
    {"warp-4", Controls::warp, Controls::warpTicks, "4-11"},
    {"warp-5", Controls::warp, Controls::warpTicks, "5-11"},
    {"warp-6", Controls::spareWarp, Controls::spareWarpTicks, "6-12"},
    {"mirror", Controls::mirror, Controls::mirrorTicks, "8-12"},
    {"burner", Controls::burner, Controls::burnerTicks, "8-12"},
    {"maze", Controls::maze, Controls::mazeTicks, "8-12"},
    {"castle-stairs", native::castleStairs, native::castleStairsTicks, "8-12"},
    {"rescue", Controls::rescue, Controls::rescueTicks, "8-12"},
    {"rescue-run", Controls::rescueRun, Controls::rescueRunTicks, "1-1", 48},
    {"snake", Controls::snake, Controls::snakeTicks, "8-10"},
    {"snake-run", Controls::snakeRun, Controls::snakeRunTicks, "1-1", 47},
    {"eruption", Controls::eruption, Controls::eruptionTicks, "8-8"},
    {"mini-eruption", native::miniEruption, native::miniEruptionTicks, "8-8", 0, native::Form::Small,
     native::miniEruptionRelease, native::Reward::Mini},
    {"eruption-run", Controls::eruptionRun, Controls::eruptionRunTicks, "1-1", 46},
    {"brigade", Controls::brigade, Controls::brigadeTicks, "8-7"},
    {"brigade-run", Controls::brigadeRun, Controls::brigadeRunTicks, "1-1", 45},
    {"volcano", Controls::volcano, Controls::volcanoTicks, "8-6"},
    {"volcano-run", Controls::volcanoRun, Controls::volcanoRunTicks, "1-1", 44},
    {"balance", Controls::balance, Controls::balanceTicks, "8-5"},
    {"balance-toss", Controls::balanceToss, Controls::balanceTicks, "8-5"},
    {"balance-run", Controls::balanceRun, Controls::balanceRunTicks, "1-1", 43},
    {"dry-castle", Controls::dryCastle, Controls::dryCastleTicks, "8-11"},
    {"dry-stars", native::dryStars, native::dryStarsTicks, "8-11"},
    {"dry-castle-run", Controls::dryCastleRun, Controls::dryCastleRunTicks, "1-1", 42},
    {"scuttle", Controls::scuttle, Controls::scuttleTicks, "8-4"},
    {"mini-scuttle", native::miniScuttle, native::miniScuttleTicks, "8-4", 0, native::Form::Small,
     native::miniScuttleRelease, native::Reward::Mini},
    {"scuttle-run", Controls::scuttleRun, Controls::scuttleRunTicks, "1-1", 41},
    {"moray", Controls::moray, Controls::morayTicks, "8-3"},
    {"moray-stars", native::morayStars, native::morayStarsTicks, "8-3", 0, native::Form::Small,
     native::morayStarsRelease, native::Reward::Mushroom},
    {"moray-run", Controls::morayRun, Controls::morayRunTicks, "1-1", 40},
    {"crusher-tower", Controls::crusherTower, Controls::crusherTowerTicks, "8-9"},
    {"crusher-stars", native::crusherStars, native::crusherStarsTicks, "8-9"},
    {"crusher-tower-run", Controls::crusherTowerRun, Controls::crusherTowerRunTicks, "1-1", 39},
    {"cistern", Controls::cistern, Controls::cisternTicks, "8-2"},
    {"mini-cistern", native::miniCistern, native::miniCisternTicks, "8-2", 0, native::Form::Small,
     native::miniCisternRelease, native::Reward::Mini},
    {"cistern-stars", native::cisternStars, native::cisternStarsTicks, "8-2", 0, native::Form::Small,
     native::cisternStarsRelease, native::Reward::Mini},
    {"cistern-run", Controls::cisternRun, Controls::cisternRunTicks, "1-1", 38},
    {"graveyard-stars", Controls::graveyardStars, Controls::graveyardStarsTicks, "8-1"},
    {"graveyard-stars-run", Controls::graveyardStarsRun, Controls::graveyardStarsRunTicks, "1-1", 37},
    {"graveyard", Controls::graveyard, Controls::graveyardTicks, "8-1"},
    {"graveyard-run", Controls::graveyardRun, Controls::graveyardRunTicks, "1-1", 37},
    {"tank-castle", Controls::tank, Controls::tankTicks, "6-11"},
    {"tank-castle-run", Controls::tankRun, Controls::tankRunTicks, "1-1", 36},
    {"spin-cliffs", Controls::spinCliffs, Controls::spinCliffsTicks, "6-6"},
    {"spin-cliffs-run", Controls::spinCliffsRun, Controls::spinCliffsRunTicks, "1-1", 35},
    {"ice-gate", Controls::iceGate, Controls::iceGateTicks, "5-10"},
    {"shaft", Controls::shaft, Controls::shaftTicks, "5-8-2"},
    {"tower5", Controls::tower5, Controls::tower5Ticks, "5-9"},
    {"tower5-run", Controls::tower5Run, Controls::tower5RunTicks, "1-1", 23},
    {"glide", Controls::glide, Controls::glideTicks, "5-3"},
    {"mini-glide", native::miniGlide, native::miniGlideTicks, "5-3", 0, native::Form::Small,
     native::miniGlideRelease, native::Reward::Mini},
    {"glide-run", Controls::glideRun, Controls::glideRunTicks, "1-1", 24},
    {"frost-secret", native::frostSecret, native::frostSecretTicks, "5-2"},
    {"frost", Controls::frost, Controls::frostTicks, "5-2"},
    {"frost-run", Controls::frostRun, Controls::frostRunTicks, "1-1", 22},
    {"snow", Controls::snow, Controls::snowTicks, "5-1"},
    {"snow-run", Controls::snowRun, Controls::snowRunTicks, "1-1", 21},
    {"skipper", Controls::skipper, Controls::skipperTicks, "3-9"},
    {"skipper-run", Controls::skipperRun, Controls::skipperRunTicks, "1-1", 20},
    {"castle-gate", Controls::castleGate, Controls::castleGateTicks, "3-9"},
    {"castle-gate-run", Controls::castleGateRun, Controls::castleGateRunTicks, "1-1", 20},
    {"whomps", Controls::whomps, Controls::whompsTicks, "3-9"},
    {"whomps-run", Controls::whompsRun, Controls::whompsRunTicks, "1-1", 20},
    {"skewers", Controls::skewers, Controls::skewerTicks, "3-9"},
    {"skewers-run", Controls::skewerRun, Controls::skewerRunTicks, "1-1", 20},
    {"haunt", Controls::haunt, Controls::hauntTicks, "3-7"},
    {"haunt-run", Controls::hauntRun, Controls::hauntRunTicks, "1-1", 19},
    {"shortcut", Controls::shortcut, Controls::shortcutTicks, "3-7"},
    {"shortcut-run", Controls::shortcutRun, Controls::shortcutRunTicks, "1-1", 19},
    {"stairwell", Controls::stairwell, Controls::stairwellTicks, "3-7"},
    {"stairwell-run", Controls::stairwellRun, Controls::stairwellRunTicks, "1-1", 19},
    {"gallery", Controls::gallery, Controls::galleryTicks, "3-7"},
    {"gallery-run", Controls::galleryRun, Controls::galleryRunTicks, "1-1", 19},
    {"pumpkin", Controls::pumpkin, Controls::pumpkinTicks, "3-7"},
    {"pumpkin-run", Controls::pumpkinRun, Controls::pumpkinRunTicks, "1-1", 19},
    {"parlor", Controls::parlor, Controls::parlorTicks, "3-7"},
    {"parlor-run", Controls::parlorRun, Controls::parlorRunTicks, "1-1", 19},
    {"stairs", Controls::stairs, Controls::stairsTicks, "3-7"},
    {"stairs-run", Controls::stairsRun, Controls::stairsRunTicks, "1-1", 19},
    {"foyer", Controls::foyer, Controls::foyerTicks, "3-7"},
    {"foyer-run", Controls::foyerRun, Controls::foyerRunTicks, "1-1", 19},
    {"coast", Controls::coast, Controls::coastTicks, "3-1"},
    {"coast-stars", native::coastStars, native::coastStarsTicks, "3-1", 0, native::Form::Small,
     native::coastStarsRelease, native::Reward::Mushroom},
    {"coast-run", Controls::coastRun, Controls::coastRunTicks, "1-1", 15},
    {"tomb", Controls::tomb, Controls::tombTicks, "2-9"},
    {"tomb-run", Controls::tombRun, Controls::tombRunTicks, "1-1", 14},
    {"castle-stars-clear", native::castleStarsClear, native::castleStarsClearTicks, "1-8"},
    {"castle-stars", Controls::castleStars, Controls::castleStarTicks, "1-8"},
};

struct Options {
    const char *rom = nullptr, *dump = nullptr, *frameTimes = nullptr, *progress = nullptr;
    const Route *route = nullptr;
    g3::DevicePreference gpu = g3::DevicePreference::LowPower;
    g3::WindowTileMode windowTiles = g3::WindowTileMode::Auto;
    g3::ColorBuffering color = g3::ColorBuffering::Shared;
    g3::ActorBatching batching = g3::ActorBatching::Auto;
    g3::ActorVertices vertices = g3::ActorVertices::Auto;
    g3::ActorClears clears = g3::ActorClears::Bounds;
    g3::TerrainThreads threads = g3::TerrainThreads::Auto;
    g3::NearMask nearMask = g3::NearMask::Auto;
    g3::AtlasUpdate atlas = g3::AtlasUpdate::ChangedRows;
    bool realtime = false, skipUnchanged = false, printInputs = false, fullRedraw = false;
    g3::WindowSize size;
    native::Address address{1, 1, 1};
    std::optional<unsigned> entrance;
    unsigned frames = 0, scale = 1;
    bool play = false, collision = false, fullscreen = false, headless = false, timestamps = false;
    bool courseSelected = false;
    native::Reward practice = native::Reward::None;
    Options(int argc, char **argv) {
        for (int i = 1; i < argc; ++i) {
            std::string_view key = argv[i];
            auto value = [&]() {
                if (++i >= argc) {
                    throw std::invalid_argument("Missing option value");
                }
                return argv[i];
            };
            if (key == "--rom") {
                rom = value();
            } else if (key == "--shell-reserve" || key == "--mini-reserve") {
                if (practice != native::Reward::None) {
                    throw std::invalid_argument("Choose one reserve item for practice");
                }
                practice = key == "--mini-reserve" ? native::Reward::Mini : native::Reward::Shell;
            } else if (key == "--progress") {
                if (progress) {
                    throw std::invalid_argument("Choose one --progress file");
                }
                progress = value();
            } else if (key == "--course") {
                address = native::Address::parse(value());
                courseSelected = true;
            } else if (key == "--entrance") {
                std::string_view n = value();
                unsigned id;
                auto [p, err] = std::from_chars(n.data(), n.data() + n.size(), id);
                if (err != std::errc{} || p != n.end() || id > 255) {
                    throw std::invalid_argument("Entrance ID must be 0..255");
                }
                entrance = id;
            } else if (key == "--route") {
                route = std::ranges::find(routes, std::string_view(value()), &Route::name);
                if (route == std::end(routes)) {
                    throw std::invalid_argument(
                        "Expected --route run, mushroom, idle, hill, damage, triple, pipe, "
                        "finish, fire, stars, opening-vine, relay, relay-secret, relay-stars, relay-bonus, canopy, summit, tower, ascent, vault, spire, "
                        "walls, tower-passage, shell-passage, duel, ridge, ridge-stars, sky, sky-stars, castle, castle-clear, hall, bridge, "
                        "castle-stars, castle-stars-clear, desert, desert-stars, dunes, cloud, cloud-stars, cloud-run, chute, chute-run, "
                        "sewer, sewer-run, flood, flood-run, drain, drain-secret, drain-run, oasis, oasis-stars, mini-oasis, "
                        "oasis-run, wheels, wheel-bonus, wheels-run, blocks, blocks-run, drift, drift-run, "
                        "iron, iron-run, barrage, barrage-run, tomb, tomb-run, mummy, mini-pipe, mini-castle, "
                        "mummy-run, shore, shore-run, shoal, shoal-run, jets, jets-run, coast, coast-stars, coast-run, treetops, "
                        "treetops-run, skyway, skyway-stars, skyway-secret, skyway-run, fence, fence-run, dodge, dodge-run, doorway, doorway-run, "
                        "loft, loft-run, tower3, tower3-stars, tower3-run, reef, reef-run, coral, coral-run, surge, surge-run, "
                        "lagoon, lagoon-stars, lagoon-run, foyer, foyer-run, stairs, stairs-run, parlor, parlor-run, pumpkin, "
                        "pumpkin-run, gallery, gallery-run, stairwell, stairwell-run, haunt, haunt-run, skewers, "
                        "skewers-run, whomps, whomps-run, castle-gate, castle-gate-run, skipper, skipper-run, snow, "
                        "snow-run, frost, frost-secret, frost-run, glide, mini-glide, glide-run, tower5, tower5-run, manor, manor-secret, manor-stars, manor-run, caps, "
                        "caps-run, petey, petey-run, cliff, cliff-hang, mini-cliff, cliff-run, tide, tide-clouds, tide-run, tower6, tower6-run, forest, "
                        "forest-run, firebars, firebars-run, lava-tower, lava-tower-run, whirlpool, whirlpool-run, "
                        "spin-cliffs, spin-cliffs-run, tank-castle, tank-castle-run, graveyard, graveyard-run, "
                        "graveyard-stars, graveyard-stars-run, cistern, mini-cistern, cistern-stars, cistern-run, crusher-tower, crusher-stars, crusher-tower-run, "
                        "sand-spin, sand-stars, swing-path, swing-stars, swamp-ride, swamp-secret, cloud-climb, eel-crossing, wiggler-trail, bomb-bridges, bomb-passage, bomb-stars, "
                        "deep-swamp, bomb-battery, mini-battery, mega-battery, bomb-battery-secret, frame-tower, swing-castle, turntable-house, ghost-return, ghost-switch, mini-haunt, ghost-stars, "
                        "finger-house, "
                        "finger-house-secret, finger-dip, finger-stars, sky-pipes, "
                        "wave-ride, steer, steer-stars, cloud-rails, "
                        "cloud-rails-bonus, "
                        "sky-rails, "
                        "thunder-castle, stone-tower, sky-spin, sky-bonus, mini-sky, "
                        "sky-vine, "
                        "sky-vine-secret, "
                        "vine-wheels, brick-run, "
                        "pulse-caps-stars, "
                        "pulse-caps, "
                        "ice-fields, ice-shell, "
                        "spin-river, "
                        "spin-river-secret, sharks, shark-shell, "
                        "striders, mini-striders, "
                        "jumping-fish, "
                        "pipe-maze, pipe-stars, warp-1 "
                        "through "
                        "warp-6, mirror, burner, maze, "
                        "rescue, castle-stairs, "
                        "rescue-run, "
                        "snake, snake-run, "
                        "eruption, mini-eruption, "
                        "eruption-run, brigade, "
                        "brigade-run, "
                        "volcano, "
                        "volcano-run, "
                        "balance, balance-toss, balance-run, "
                        "dry-castle, dry-stars, dry-castle-run, "
                        "scuttle, mini-scuttle, scuttle-run, "
                        "moray, moray-stars, moray-run, "
                        "ice-gate, "
                        "shaft, "
                        "shortcut "
                        "or "
                        "shortcut-run");
                }
            } else if (key == "--print-inputs") {
                printInputs = true;
            } else if (key == "--gpu") {
                std::string_view name = value();
                if (name == "low-power") {
                    gpu = g3::DevicePreference::LowPower;
                } else if (name == "performance") {
                    gpu = g3::DevicePreference::Performance;
                } else {
                    throw std::invalid_argument("Expected --gpu low-power or performance");
                }
            } else if (key == "--actor-batches") {
                std::string_view mode = value();
                if (mode == "fixed") {
                    batching = g3::ActorBatching::Fixed;
                } else if (mode == "auto") {
                    batching = g3::ActorBatching::Auto;
                } else if (mode == "instanced") {
                    batching = g3::ActorBatching::Instanced;
                } else {
                    throw std::invalid_argument("Expected --actor-batches auto, fixed or instanced");
                }
            } else if (key == "--actor-clears") {
                std::string_view mode = value();
                if (mode == "bounds") {
                    clears = g3::ActorClears::Bounds;
                } else if (mode == "rows") {
                    clears = g3::ActorClears::Rows;
                } else if (mode == "spans") {
                    clears = g3::ActorClears::Spans;
                } else if (mode == "rectangles") {
                    clears = g3::ActorClears::Rectangles;
                } else if (mode == "retained") {
                    clears = g3::ActorClears::Retained;
                } else if (mode == "retained-rectangles") {
                    clears = g3::ActorClears::RetainedRectangles;
                } else {
                    throw std::invalid_argument(
                        "Expected --actor-clears bounds, rows, spans, rectangles, retained or retained-rectangles");
                }
            } else if (key == "--actor-vertices") {
                std::string_view mode = value();
                if (mode == "auto") {
                    vertices = g3::ActorVertices::Auto;
                } else if (mode == "direct") {
                    vertices = g3::ActorVertices::Direct;
                } else if (mode == "shared") {
                    vertices = g3::ActorVertices::Shared;
                } else if (mode == "compact") {
                    vertices = g3::ActorVertices::Compact;
                } else {
                    throw std::invalid_argument("Expected --actor-vertices auto, direct, shared or compact");
                }
            } else if (key == "--near-mask") {
                std::string_view mode = value();
                if (mode == "auto") {
                    nearMask = g3::NearMask::Auto;
                } else if (mode == "on") {
                    nearMask = g3::NearMask::On;
                } else if (mode == "off") {
                    nearMask = g3::NearMask::Off;
                } else {
                    throw std::invalid_argument("Expected --near-mask auto, on or off");
                }
            } else if (key == "--terrain-threads") {
                std::string_view count = value();
                if (count == "32") {
                    threads = g3::TerrainThreads::Paired;
                } else if (count == "64") {
                    threads = g3::TerrainThreads::Single;
                } else if (count == "auto") {
                    threads = g3::TerrainThreads::Auto;
                } else {
                    throw std::invalid_argument("Expected --terrain-threads auto, 32 or 64");
                }
            } else if (key == "--actor-images") {
                std::string_view count = value();
                if (count == "1") {
                    color = g3::ColorBuffering::Shared;
                } else if (count == "3") {
                    color = g3::ColorBuffering::PerSlot;
                } else {
                    throw std::invalid_argument("Expected --actor-images 1 or 3");
                }
            } else if (key == "--window-tiles") {
                std::string_view mode = value();
                if (mode == "off") {
                    windowTiles = g3::WindowTileMode::Off;
                } else if (mode == "on") {
                    windowTiles = g3::WindowTileMode::On;
                } else if (mode == "joined") {
                    windowTiles = g3::WindowTileMode::Joined;
                } else if (mode == "split") {
                    windowTiles = g3::WindowTileMode::Split;
                } else if (mode == "auto") {
                    windowTiles = g3::WindowTileMode::Auto;
                } else {
                    throw std::invalid_argument("Expected --window-tiles auto, on, joined, split or off");
                }
            } else if (key == "--full-atlas") {
                atlas = g3::AtlasUpdate::Full;
            } else if (key == "--full-redraw") {
                fullRedraw = true;
            } else if (key == "--skip-unchanged") {
                skipUnchanged = true;
            } else if (key == "--realtime") {
                realtime = true;
            } else if (key == "--play") {
                play = true;
            } else if (key == "--dump") {
                dump = value();
            } else if (key == "--collision") {
                collision = true;
            } else if (key == "--window-height") {
                size = g3::WindowSize::preset(value());
            } else if (key == "--fullscreen") {
                fullscreen = true;
            } else if (key == "--headless") {
                headless = true;
            } else if (key == "--timestamps") {
                timestamps = true;
            } else if (key == "--frame-times") {
                frameTimes = value();
            } else if (key == "--scale") {
                std::string_view n = value();
                auto [p, err] = std::from_chars(n.data(), n.data() + n.size(), scale);
                if (err != std::errc{} || p != n.end() || !scale || scale > 12) {
                    throw std::invalid_argument("Scale must be 1..12");
                }
            } else if (key == "--frames") {
                std::string_view n = value();
                auto [p, err] = std::from_chars(n.data(), n.data() + n.size(), frames);
                if (err != std::errc{} || p != n.end() || !frames || frames > 10000000) {
                    throw std::invalid_argument("Invalid frame count");
                }
            } else if (key == "--help") {
                std::cout
                    << "g3_course --rom GAME.nds [--play] [--shell-reserve|--mini-reserve] [--progress FILE] [--scale N] [--course WORLD-COURSE-AREA] "
                       "[--entrance ID] "
                       "[--fullscreen | --window-height 720|1080|1440|2160] [--collision]\n"
                       "          [--gpu low-power|performance] [--window-tiles auto|on|joined|split|off] "
                       "[--actor-images 1|3]\n"
                       "          [--actor-vertices auto|direct|shared|compact]\n"
                       "          [--actor-batches auto|fixed|instanced] [--actor-clears "
                       "bounds|rows|spans|rectangles|retained|retained-rectangles]\n"
                       "          [--terrain-threads auto|32|64] [--near-mask auto|on|off] [--headless] [--realtime] "
                       "[--skip-unchanged]"
                       "\n          [--route "
                       "run|mushroom|idle|hill|damage|triple|pipe|finish|fire|stars|opening-vine|relay|relay-secret|relay-stars|relay-bonus|canopy|summit|"
                       "tower|ascent|vault|"
                       "spire|walls|tower-passage|shell-passage|duel|ridge|ridge-stars|sky|sky-stars|castle|castle-clear|hall|bridge|castle-stars|castle-stars-clear|"
                       "desert|desert-stars|dunes|cloud|cloud-stars|cloud-run|chute|chute-run|sewer|sewer-run|flood|flood-run|drain|drain-secret|drain-run|"
                       "oasis|oasis-stars|mini-oasis|oasis-run|"
                       "wheels|wheel-bonus|wheels-run|blocks|blocks-run|drift|drift-run|iron|iron-run|barrage|barrage-run|tomb|"
                       "tomb-run|mummy|mini-pipe|mini-castle|mummy-run|shore|shore-run|shoal|shoal-run|jets|jets-run|"
                       "coast|coast-stars|coast-run|"
                       "treetops|treetops-run|skyway|skyway-stars|skyway-secret|skyway-run|fence|fence-run|dodge|dodge-run|doorway|doorway-run|"
                       "loft|loft-run|tower3|tower3-stars|tower3-run|reef|reef-run|coral|coral-run|surge|surge-run|lagoon|lagoon-stars|lagoon-"
                       "run|foyer|foyer-run|stairs|stairs-run|parlor|parlor-run|pumpkin|pumpkin-run|gallery|gallery-"
                       "run|stairwell|stairwell-run|haunt|haunt-run|skewers|skewers-run|whomps|whomps-run|castle-gate|"
                       "castle-gate-run|skipper|skipper-run|snow|snow-run|frost|frost-secret|frost-run|glide|mini-glide|glide-run|tower5|"
                       "tower5-run|manor|manor-secret|manor-stars|manor-run|caps|caps-run|petey|petey-run|cliff|cliff-hang|mini-cliff|cliff-run|tide|tide-clouds|tide-run|tower6|"
                       "tower6-run|forest|forest-run|firebars|firebars-run|lava-tower|lava-tower-run|whirlpool|"
                       "whirlpool-run|spin-cliffs|spin-cliffs-run|tank-castle|tank-castle-run|graveyard|graveyard-run|"
                       "graveyard-stars|graveyard-stars-run|cistern|mini-cistern|cistern-stars|cistern-run|crusher-tower|crusher-stars|crusher-tower-run|moray|"
                       "moray-stars|moray-run|scuttle|mini-scuttle|scuttle-run|dry-castle|dry-stars|dry-castle-run|balance|balance-toss|balance-run|"
                       "volcano|volcano-"
                       "run|brigade|brigade-run|eruption|mini-eruption|eruption-run|sand-spin|sand-stars|swing-path|swing-stars|swamp-ride|swamp-secret|cloud-climb|"
                       "eel-crossing|wiggler-trail|bomb-bridges|bomb-passage|bomb-stars|deep-swamp|bomb-battery|mini-battery|mega-battery|bomb-battery-secret|stone-"
                       "thunder-castle|tower|frame-tower|swing-castle|turntable-house|ghost-return|ghost-switch|mini-haunt|ghost-stars|finger-house|finger-house-secret|finger-dip|finger-stars|"
                       "sky-pipes|wave-"
                       "ride|steer|steer-stars|"
                       "cloud-rails|"
                       "cloud-rails-bonus|"
                       "sky-rails|sky-spin|sky-bonus|mini-sky|"
                       "sky-vine|sky-vine-secret|vine-"
                       "wheels|brick-"
                       "run|pulse-"
                       "caps-stars|"
                       "pulse-caps|"
                       "ice-fields|ice-shell|"
                       "spin-"
                       "river|spin-river-"
                       "secret|sharks|shark-shell|"
                       "striders|mini-striders|"
                       "jumping-fish|pipe-maze|pipe-stars|warp-1|"
                       "warp-2|"
                       "warp-3|warp-"
                       "4|warp-5|warp-6|"
                       "mirror|burner|"
                       "maze|rescue|castle-stairs|rescue-run|snake|snake-"
                       "run|"
                       "ice-"
                       "gate|shaft|"
                       "shortcut|"
                       "shortcut-run]"
                       "\n"
                       "          [--frames N] [--timestamps] [--frame-times NEW.csv] [--full-redraw] [--full-atlas] "
                       "[--dump "
                       "NEW.ppm]\n"
                       "g3_course --print-inputs --route NAME [--frames N]\n"
                       "Press M to choose a course. Tab switches between the list and route map.\n"
                       "--progress FILE saves clears and Star Coin purchases. --course overrides the start.\n"
                       "--shell-reserve and --mini-reserve start practice with a Blue Shell or a Mini Mushroom. Use a fresh progress file.\n"
                       "During interactive play press R to release the item between the counters.\n";
                std::exit(0);
            } else {
                throw std::invalid_argument("Unknown option " + std::string(key));
            }
        }
        if (progress && (!*progress || !play || headless || route || printInputs || frames || entrance ||
                         address.area != 1)) {
            throw std::invalid_argument("--progress FILE requires interactive --play at a course entrance");
        }
        if (practice != native::Reward::None && (!play || headless || route || frames || entrance || address.area != 1)) {
            throw std::invalid_argument("Reserve practice requires interactive --play at a course entrance");
        }
        if (printInputs && !route) {
            throw std::invalid_argument("--print-inputs requires --route");
        }
        if ((!rom && !printInputs) || (headless && fullscreen) || (size.height && (headless || fullscreen))) {
            throw std::invalid_argument("Supply --rom GAME.nds and choose one display mode");
        }
        if (windowTiles != g3::WindowTileMode::Off && windowTiles != g3::WindowTileMode::Auto &&
            (headless || fullRedraw)) {
            throw std::invalid_argument("--window-tiles on, joined and split need a window with incremental rendering");
        }
        if (fullRedraw) {
            windowTiles = g3::WindowTileMode::Off;
        }
        if (route && !play && !printInputs) {
            throw std::invalid_argument("--route requires --play");
        }
        if (route && !route->start.empty()) {
            auto start = native::Address::parse(route->start);
            if (entrance || (courseSelected && address.index() != start.index())) {
                throw std::invalid_argument("This route starts at the default entrance in World " +
                                            std::string(route->start));
            }
            address = start;
        }
        realtime |= !headless;
        skipUnchanged |= realtime;
        if ((headless || route) && !frames) {
            frames = route ? route->ticks : play ? 450 : 600;
        }
        if (frameTimes && (printInputs || !frames || !realtime)) {
            throw std::invalid_argument("--frame-times needs a paced run with a finite frame count");
        }
    }
};

// Optional host trace. Allocate once before the timer starts and defer
// formatting and disk I/O until after the final queue drain.
struct FrameTiming {
    using Time = std::chrono::steady_clock::time_point;
    Time begin, input, scene, ready, deadline, end;
    bool rendered;
};

void saveTimings(const char *path, FrameTiming::Time start, std::span<const FrameTiming> samples) {
    auto file = std::fopen(path, "wbx");
    if (!file) {
        throw std::runtime_error("Cannot create new frame timing file");
    }
    std::fputs("tick,start_us,events_us,simulation_us,render_us,wait_us,deadline_us,end_us,late,rendered\n", file);
    auto us = [](auto duration) -> long long {
        return std::chrono::duration_cast<std::chrono::microseconds>(duration).count();
    };
    unsigned tick = 0;
    for (const auto &sample : samples) {
        std::fprintf(file, "%u,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%d,%d\n", tick++, us(sample.begin - start),
                     us(sample.input - sample.begin), us(sample.scene - sample.input), us(sample.ready - sample.scene),
                     us(sample.end - sample.ready), us(sample.deadline - start), us(sample.end - start),
                     sample.ready > sample.deadline, sample.rendered);
    }
    bool failed = std::ferror(file);
    if (std::fclose(file) || failed) {
        throw std::runtime_error("Failed to write frame timings");
    }
}

void save(const char *path, std::span<const std::byte> pixels, unsigned scale) {
    auto f = std::fopen(path, "wbx");
    if (!f) {
        throw std::runtime_error("Cannot create new screenshot");
    }
    std::fprintf(f, "P6\n%u %u\n255\n", 256 * scale, 192 * scale);
    for (size_t i = 0; i < pixels.size(); i += 4) {
        std::fwrite(pixels.data() + i, 1, 3, f);
    }
    bool failed = std::ferror(f);
    if (std::fclose(f) || failed) {
        throw std::runtime_error("Failed to write screenshot");
    }
}
double cpuMicros(clockid_t clock) {
    timespec t{};
    if (clock_gettime(clock, &t)) {
        throw std::runtime_error("CPU clock unavailable");
    }
    return 1e6 * t.tv_sec + t.tv_nsec / 1000.;
}

// While the selector owns the display, leave gameplay and its most recent
// Vulkan frame untouched. Only rebuild the LCD on a selection change.
bool chooseCourse(g3::SDLWindow &window, g3::Vulkan &renderer, native::CourseSelector &menu, native::Address current,
                  bool cleared, bool &quit, auto &&purchase) {
    using Direction = native::CourseSelector::Direction;
    auto pixels = std::make_unique<native::CourseSelector::Screen>();
    bool confirm = false, failed = false, redraw = true, repaint = true;
    for (;;) {
        if (repaint && !(SDL_GetWindowFlags(window.handle()) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED))) {
            if (redraw) {
                menu.paint(*pixels, confirm, failed);
            }
            renderer.present(false, false, pixels->data(), pixels->data());
            redraw = repaint = false;
        }
        SDL_Event e;
        if (!SDL_WaitEvent(&e)) {
            throw std::runtime_error(SDL_GetError());
        }
        if (e.type == SDL_QUIT) {
            quit = true;
            return false;
        }
        if (e.type == SDL_WINDOWEVENT &&
            (e.window.event == SDL_WINDOWEVENT_EXPOSED || e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
             e.window.event == SDL_WINDOWEVENT_RESTORED || e.window.event == SDL_WINDOWEVENT_SHOWN)) {
            repaint = true;
        }
        if (e.type != SDL_KEYDOWN || e.key.repeat) {
            continue;
        }
        auto key = e.key.keysym.sym;
        if (key == SDLK_ESCAPE && confirm && menu.price()) {
            confirm = failed = false;
            redraw = repaint = true;
            continue;
        }
        if (key == SDLK_ESCAPE || key == SDLK_m) {
            return false;
        }
        if (key == SDLK_F11) {
            window.toggleFullscreen();
            repaint = true;
        } else if (key == SDLK_TAB && !confirm) {
            if (menu.toggleMap()) {
                redraw = repaint = true;
            }
        } else if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
            if (!menu.selected().course) {
                if (menu.navigate(Direction::Pipe)) {
                    redraw = repaint = true;
                }
                continue;
            }
            if (menu.price()) {
                if (!menu.affordable()) {
                    continue;
                }
                if (!confirm) {
                    confirm = true;
                } else {
                    try {
                        purchase();
                        confirm = failed = false;
                    } catch (const std::exception &error) {
                        std::cerr << "Could not open Star Coin path: " << error.what() << '\n';
                        failed = true;
                    }
                }
                redraw = repaint = true;
                continue;
            }
            auto dest = menu.selected();
            if (cleared || confirm) {
                return true;
            }
            if (dest.world == current.world && dest.course == current.course) {
                return false;
            }
            confirm = redraw = repaint = true;
        } else if (!confirm && ((key == SDLK_LEFT && menu.navigate(Direction::Left)) ||
                                (key == SDLK_RIGHT && menu.navigate(Direction::Right)) ||
                                (key == SDLK_UP && menu.navigate(Direction::Up)) ||
                                (key == SDLK_DOWN && menu.navigate(Direction::Down)))) {
            redraw = repaint = true;
        }
    }
}
} // namespace

int main(int argc, char **argv) try {
    Options opt(argc, argv);
    if (opt.printInputs) {
        // Active-low DS buttons for the replay harness. No cartridge,
        // graphics device or window is needed to generate a route.
        for (unsigned i = 0; i < opt.frames; ++i) {
            auto key = opt.route->read(i);
            unsigned horizontal = key.direction > 0 ? 16 : key.direction < 0 ? 32 : 0;
            unsigned vertical = key.vertical < 0 ? 64 : key.vertical > 0 ? 128 : 0;
            unsigned buttons = horizontal | vertical | (key.jump ? 1 : 0) | (key.run ? 2048 : 0);
            std::cout << (4095u ^ buttons) << '\n';
        }
        return std::cout ? 0 : 1;
    }
    auto cart = std::make_unique<native::Cartridge>(opt.rom);
    std::optional<native::ProgressFile> progress;
    if (opt.progress) {
        progress.emplace(opt.progress);
        if (progress->saved() && !opt.courseSelected) {
            opt.address = progress->saved()->next;
        }
    }
    auto reserve = opt.route ? opt.route->reserve : opt.practice;
    if (reserve != native::Reward::None && progress && progress->saved()) {
        throw std::invalid_argument("Reserve practice needs a fresh start. Omit the reserve option to resume saved progress");
    }
    auto level = std::make_unique<native::Level>(*cart, opt.address, opt.entrance, opt.play);
    if (opt.play && opt.route) {
        level->preloadNext(*cart, opt.route->exits);
    }
    auto *course = &level->start();
    const bool live = opt.play && !opt.headless && !opt.route;
    bool transitions = opt.realtime && opt.play && (live || level->size() > 1 || level->nextCourse());
    std::unique_ptr<g3::SDLWindow> window;
    if (!opt.headless) {
        SDL_SetMainReady();
        if (SDL_Init(SDL_INIT_VIDEO)) {
            throw std::runtime_error(SDL_GetError());
        }
        std::atexit(SDL_Quit);
        auto size = g3::initialSize(opt.size, false, 768);
        window = std::make_unique<g3::SDLWindow>(opt.play ? "Native course" : "Native course terrain", size.width,
                                                 size.height, false, opt.fullscreen, opt.scale, false,
                                                 g3::Presenter::Vulkan);
    }
    g3::Vulkan renderer(opt.scale, opt.timestamps, window.get(), opt.gpu, opt.windowTiles, opt.color, opt.batching,
                        opt.threads, opt.clears, opt.nearMask, opt.vertices);
    const bool nearMask = renderer.terrainStats().nearMask;
    std::optional<native::FrameChanges> changes(std::in_place, course->terrain, nearMask);
    renderer.loadTerrain(course->terrain, opt.atlas);
    std::unique_ptr<native::CourseSession> session;
    if (opt.play) {
        bool shell = reserve == native::Reward::Shell || (progress && progress->saved() &&
                                  (progress->saved()->form == native::Form::Shell ||
                                   progress->saved()->reserve == native::Reward::Shell));
        session = std::make_unique<native::CourseSession>(*cart, renderer, std::move(level), live, shell);
    }
    auto *stage = session ? &session->stage : nullptr;
    if (progress && progress->saved()) {
        progress->saved()->restore(*stage);
        std::cout << "progress=loaded total_star_coins=" << stage->totalStars() << '\n';
    }
    if (reserve != native::Reward::None || (opt.route && opt.route->form != native::Form::Small)) {
        native::CourseProgress{.form = opt.route ? opt.route->form : native::Form::Small, .reserve = reserve}.restore(*stage);
    }
    native::CourseProgress localProgress;
    auto finish = [&]() {
        std::string title = "Course clear! ";
        if (progress) {
            try {
                progress->save(*stage);
                title += "Saved. ";
                std::cout << "progress=saved total_star_coins=" << stage->totalStars() << std::endl;
            } catch (const std::exception &error) {
                std::cerr << "Native progress was not saved: " << error.what() << '\n';
                title += "Save failed. Press S to retry. ";
            }
        } else {
            localProgress.clear(*stage);
        }
        title += stage->nextAddress() ? "Press Enter for the next course or Home to replay" : "Press Home to replay";
        title += " / M for courses";
        SDL_SetWindowTitle(window->handle(), title.c_str());
    };
    // Replays finish all cartridge reads before the timer starts. Live
    // play needs the cartridge again when entering another course.
    if (!live) {
        cart.reset();
    }
    int x = course->spawnX - 32, y = course->spawnY - 160;
    auto camera = course->camera(x, y);
    std::span<const g3::Actor> actors;
    if (stage) {
        camera = stage->camera(opt.collision);
        actors = session->models->draw(*stage, camera);
    }
    renderer.startTerrain(camera, actors, transitions);
    if (!window) {
        for (unsigned i = 1; i < 32; ++i) {
            renderer.submitTerrain(camera, false, actors);
        }
    }
    renderer.wait();
    std::cout << "device=" << renderer.deviceName() << " source=native-course area=" << opt.address.world << '-'
              << opt.address.course << '-' << opt.address.area << " view=" << course->width << 'x' << course->height
              << " scale=" << opt.scale << " play=" << opt.play << " objects=" << course->objects
              << " camera=" << camera.x << ',' << camera.y;
    if (window) {
        auto size = window->drawable();
        std::cout << " drawable=" << size.width << 'x' << size.height;
    }
    std::cout << std::endl;
    using Clock = std::chrono::steady_clock;
    std::vector<FrameTiming> timings(opt.frameTimes ? opt.frames : 0);
    auto warmup = renderer.terrainStats();
    auto start = Clock::now();
    native::FrameClock schedule(start);
    auto cpuStart = cpuMicros(CLOCK_THREAD_CPUTIME_ID);
    auto processStart = cpuMicros(CLOCK_PROCESS_CPUTIME_ID);
    bool paused = false;
    unsigned frames = 0, rendered = 0;
    while (!opt.frames || frames < opt.frames) {
        auto *sample = opt.frameTimes ? &timings[frames] : nullptr;
        if (sample) {
            sample->begin = Clock::now();
        }
        auto input = opt.route               ? opt.route->read(frames)
                     : opt.headless && stage ? Controls::benchmark(frames)
                                             : Controls{};
        bool repaint = false;
        if (window) {
            auto hidden = [&] {
                return SDL_GetWindowFlags(window->handle()) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED);
            };
            SDL_Event e;
            bool quit = false, waiting = paused || hidden() || (stage && stage->cleared() && !opt.frames);
            // Suspend ticks and rendering until the window has work. Reset
            // the deadline so no catch-up burst follows a restore.
            if (waiting) {
                if (!SDL_WaitEvent(&e)) {
                    throw std::runtime_error(SDL_GetError());
                }
                auto resumed = Clock::now();
                schedule.resume(resumed);
                if (sample) {
                    sample->begin = resumed;
                }
            }
            while (waiting || SDL_PollEvent(&e)) {
                waiting = false;
                if (e.type == SDL_WINDOWEVENT &&
                    (e.window.event == SDL_WINDOWEVENT_EXPOSED || e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                     e.window.event == SDL_WINDOWEVENT_RESTORED || e.window.event == SDL_WINDOWEVENT_SHOWN)) {
                    repaint = true;
                }
                if (e.type == SDL_QUIT) {
                    quit = true;
                }
                if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                    if (e.key.keysym.sym == SDLK_ESCAPE) {
                        quit = true;
                    }
                    if (opt.route) {
                        continue;
                    }
                    if (e.key.keysym.sym == SDLK_F11) {
                        repaint = true;
                        window->toggleFullscreen();
                    }
                    if (e.key.keysym.sym == SDLK_m && live && !opt.frames && !hidden() && !quit) {
                        const auto &campaign = progress ? progress->current() : localProgress;
                        auto current = stage->room().address;
                        native::CourseSelector menu(campaign, current, stage->cleared());
                        auto purchase = [&] {
                            if (progress) {
                                progress->purchase(menu);
                            } else {
                                localProgress = menu.purchase(localProgress);
                            }
                        };
                        if (chooseCourse(*window, renderer, menu, current, stage->cleared(), quit, purchase)) {
                            renderer.wait();
                            session->select(*cart, renderer, changes, nearMask, menu, campaign);
                            actors = {};
                            course = &stage->room();
                            renderer.loadTerrain(course->terrain, opt.atlas);
                            SDL_SetWindowTitle(window->handle(), "Native course");
                            paused = false;
                        } else if (quit) {
                            break;
                        } else {
                            renderer.present(false, false);
                        }
                        schedule.resume(Clock::now());
                        continue;
                    }
                    if (e.key.keysym.sym == SDLK_p) {
                        paused = !paused;
                    }
                    if (e.key.keysym.sym == SDLK_r && stage && !paused && !hidden()) {
                        stage->useReserve();
                    }
                    if (e.key.keysym.sym == SDLK_c) {
                        opt.collision = !opt.collision;
                    }
                    if ((e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_KP_ENTER) && live &&
                        !paused && !hidden() && stage->cleared()) {
                        renderer.wait();
                        if (session->advance(*cart, renderer, changes, nearMask)) {
                            actors = {};
                            course = &stage->room();
                            renderer.loadTerrain(course->terrain, opt.atlas);
                            schedule.resume(Clock::now());
                            SDL_SetWindowTitle(window->handle(), "Native course");
                        }
                    }
                    if (e.key.keysym.sym == SDLK_s && progress && !paused && !hidden() && stage->cleared()) {
                        finish();
                    }
                    if (e.key.keysym.sym == SDLK_HOME) {
                        if (stage) {
                            stage->replay();
                            SDL_SetWindowTitle(window->handle(), "Native course");
                        }
                        x = course->spawnX - 32;
                        y = course->spawnY - 160;
                    }
                }
            }
            if (quit) {
                break;
            }
            if (paused || hidden()) {
                if (repaint && !hidden()) {
                    renderer.present(false, false);
                }
                continue;
            }
            if (!opt.route) {
                auto keys = SDL_GetKeyboardState(nullptr);
                input = {keys[SDL_SCANCODE_RIGHT] - keys[SDL_SCANCODE_LEFT],
                         bool(keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_X]),
                         bool(keys[SDL_SCANCODE_SPACE] || keys[SDL_SCANCODE_Z]),
                         keys[SDL_SCANCODE_DOWN] - keys[SDL_SCANCODE_UP]};
                int step = input.run ? 8 : 2;
                x += (keys[SDL_SCANCODE_RIGHT] - keys[SDL_SCANCODE_LEFT]) * step;
                y += (keys[SDL_SCANCODE_DOWN] - keys[SDL_SCANCODE_UP]) * step;
            }
        } else if (!stage) {
            unsigned distance = std::max(1, course->width - 256);
            unsigned phase = frames * 3 % (distance * 2);
            x = course->left + std::min(phase, 2 * distance - phase);
        }
        if (sample) {
            sample->input = Clock::now();
        }
        bool changed;
        if (stage) {
            if (opt.route && opt.route->exits && stage->cleared() && Controls::startsNextCourse(frames)) {
                stage->advance();
            }
            bool wasClear = stage->cleared();
            if (opt.route && frames == opt.route->releaseTick && !stage->useReserve()) {
                throw std::logic_error("Cannot release the replay reserve item");
            }
            stage->step(input);
            if (window && !wasClear && stage->cleared() && !opt.frames) {
                finish();
            }
            if (course != &stage->room()) {
                course = &stage->room();
                renderer.loadTerrain(course->terrain, opt.atlas);
                native::FrameChanges::enter(changes, course->terrain, nearMask);
            }
            bool dirty = !stage->dirty.empty();
            for (auto cell : stage->dirty) {
                renderer.updateCell(cell.x, cell.y, course->terrain.cells[cell.y][cell.x]);
            }
            stage->dirty.clear();
            camera = stage->camera(opt.collision);
            if (opt.skipUnchanged) {
                auto frame = changes->prepare(*session->models, *stage, camera, dirty);
                actors = frame.actors;
                changed = frame.changed;
            } else {
                // The default throughput test submits every draw. Only scenery
                // tracking is needed to compute the terrain work.
                actors = session->models->draw(*stage, camera);
                changed = changes->updateScene(camera, {}, dirty);
            }
        } else {
            camera = course->camera(x, y, frames, opt.collision);
            changed = changes->updateScene(camera, {}, false);
        }
        x = camera.x;
        y = camera.y;
        if (sample) {
            sample->scene = Clock::now();
            sample->rendered = changed;
        }
        if (changed || !opt.skipUnchanged) {
            static const auto all = g3::TerrainDamage::full();
            static constexpr g3::TerrainDamage unknown{};
            bool full = repaint || opt.fullRedraw;
            const auto &damage = full ? all : changes->sceneryDamage();
            const auto &empty = full ? unknown : changes->emptyForeground();
            static constexpr g3::TerrainScroll perLine{};
            const auto &scroll = full ? perLine : changes->projection();
            if (window) {
                renderer.presentTerrain(camera, actors, damage, empty, scroll);
            } else {
                renderer.submitTerrain(camera, false, actors, damage, empty, scroll);
            }
            ++rendered;
        } else if (window && repaint) {
            renderer.present(false, false);
        }
        if (opt.realtime) {
            auto now = Clock::now();
            auto deadline = schedule.advance(now);
            if (deadline > now) {
                std::this_thread::sleep_until(deadline);
            }
            if (sample) {
                sample->ready = now;
                sample->deadline = deadline;
                sample->end = Clock::now();
            }
        }
        ++frames;
    }
    auto device = renderer.wait();
    auto cpu = cpuMicros(CLOCK_THREAD_CPUTIME_ID) - cpuStart;
    auto process = cpuMicros(CLOCK_PROCESS_CPUTIME_ID) - processStart;
    double elapsed = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
    if (frames) {
        auto stats = renderer.terrainStats();
        auto builds = stats.atlasBuilds - warmup.atlasBuilds;
        std::cout << "frames=" << frames << " main_cpu_us=" << cpu / frames << " process_cpu_us=" << process / frames
                  << " mean_us=" << elapsed / frames << " fps=" << frames * 1e6 / elapsed
                  << " rendered_frames=" << rendered << " skip_unchanged=" << opt.skipUnchanged
                  << " reused_commands=" << stats.reusedCommands - warmup.reusedCommands
                  << " actor_cache_hits=" << stats.reusedActors - warmup.reusedActors
                  << " actor_passes=" << stats.actorPasses - warmup.actorPasses
                  << " actor_retention=" << stats.actorRetention
                  << " partial_actor_passes=" << stats.partialActorPasses - warmup.partialActorPasses
                  << " retained_actors=" << stats.retainedActors - warmup.retainedActors
                  << " row_clears=" << stats.rowClears - warmup.rowClears
                  << " clear_spans_per_row=" << stats.clearSpansPerRow
                  << " clear_instances=" << stats.clearInstances - warmup.clearInstances
                  << " clear_count_writes=" << stats.clearCountWrites - warmup.clearCountWrites
                  << " clear_upload_bytes=" << stats.clearUploadBytes - warmup.clearUploadBytes
                  << " reused_clear_lists=" << stats.reusedClearLists - warmup.reusedClearLists
                  << " actor_draws=" << stats.actorDraws - warmup.actorDraws
                  << " actor_instances=" << stats.actorInstances - warmup.actorInstances
                  << " actor_history_writes=" << stats.actorHistoryWrites - warmup.actorHistoryWrites
                  << " reused_actor_masks=" << stats.reusedActorMasks - warmup.reusedActorMasks
                  << " actor_upload_bytes=" << stats.actorUploadBytes - warmup.actorUploadBytes
                  << " actor_projections=" << stats.actorProjections - warmup.actorProjections
                  << " reused_actor_bounds=" << stats.reusedActorBounds - warmup.reusedActorBounds
                  << " culled_actors=" << stats.culledActors - warmup.culledActors
                  << " actor_batch_limit=" << stats.actorBatchLimit << " actor_vertices=" << stats.actorVertexCount
                  << " actor_table_bytes=" << stats.actorTableBytes << " actor_index_bytes=" << stats.actorIndexBytes
                  << " actor_mesh_bytes=" << stats.actorMeshBytes
                  << " counted_actor_passes=" << stats.countedActorPasses - warmup.countedActorPasses
                  << " actor_pixels=" << stats.actorPixels - warmup.actorPixels << " color_bytes=" << stats.colorBytes
                  << " terrain_groups=" << stats.terrainGroups - warmup.terrainGroups
                  << " terrain_dispatches=" << stats.terrainDispatches - warmup.terrainDispatches
                  << " terrain_dispatch_bytes=" << stats.terrainDispatchBytes - warmup.terrainDispatchBytes
                  << " terrain_threads=" << stats.terrainThreads << " near_mask=" << nearMask
                  << " vram_upload_bytes=" << stats.vramUploadBytes - warmup.vramUploadBytes
                  << " vram_page_bytes=" << stats.vramPageBytes - warmup.vramPageBytes
                  << " terrain_id_bytes=" << stats.terrainIdBytes - warmup.terrainIdBytes
                  << " terrain_view_bytes=" << stats.terrainViewBytes - warmup.terrainViewBytes
                  << " reused_view_bytes=" << stats.reusedViewBytes - warmup.reusedViewBytes
                  << " projection_bytes=" << stats.terrainProjectionBytes - warmup.terrainProjectionBytes
                  << " reused_projection_bytes=" << stats.reusedProjectionBytes - warmup.reusedProjectionBytes
                  << " atlas_builds=" << builds
                  << " atlas_dispatches=" << stats.atlasDispatches - warmup.atlasDispatches
                  << " atlas_groups=" << stats.atlasGroups - warmup.atlasGroups
                  << " full_atlas=" << (opt.atlas == g3::AtlasUpdate::Full);
        if (window) {
            std::cout << " batched_presents=" << stats.batchedPresents - warmup.batchedPresents
                      << " partial_presents=" << stats.partialPresents - warmup.partialPresents
                      << " present_regions=" << stats.presentRegions - warmup.presentRegions
                      << " present_region_pixels=" << stats.presentRegionPixels - warmup.presentRegionPixels
                      << " window_pixels=" << stats.windowPixels - warmup.windowPixels
                      << " compared_windows=" << stats.comparedWindows - warmup.comparedWindows
                      << " half_windows=" << stats.halfWindows - warmup.halfWindows
                      << " fine_windows=" << stats.fineWindows - warmup.fineWindows
                      << " window_groups=" << stats.windowGroups - warmup.windowGroups
                      << " window_work_bytes=" << stats.windowWorkBytes - warmup.windowWorkBytes
                      << " window_snapshot_bytes=" << stats.windowSnapshotBytes
                      << " reused_window_plans=" << stats.reusedWindowPlans - warmup.reusedWindowPlans
                      << " overlay_frames=" << stats.overlayFrames - warmup.overlayFrames
                      << " overlay_tiles=" << stats.overlayTiles - warmup.overlayTiles
                      << " overlay_upload_runs=" << stats.overlayUploadRuns - warmup.overlayUploadRuns
                      << " overlay_upload_bytes=" << stats.overlayUploadBytes - warmup.overlayUploadBytes;
            if (opt.timestamps) {
                std::cout << " skipped_window_pixels=" << stats.skippedWindowPixels - warmup.skippedWindowPixels
                          << " window_snapshot_read_bytes="
                          << stats.windowSnapshotReadBytes - warmup.windowSnapshotReadBytes
                          << " background_tiles=" << stats.backgroundTiles - warmup.backgroundTiles
                          << " background_splits=" << stats.backgroundSplits - warmup.backgroundSplits
                          << " background_runs=" << stats.backgroundRuns - warmup.backgroundRuns
                          << " drawn_overlay_tiles=" << stats.drawnOverlayTiles - warmup.drawnOverlayTiles
                          << " actor_only_groups=" << stats.actorOnlyGroups - warmup.actorOnlyGroups
                          << " overlay_runs=" << stats.overlayRuns - warmup.overlayRuns;
            }
        }
        if (opt.realtime) {
            auto us = [](Clock::duration d) {
                return std::chrono::duration_cast<std::chrono::microseconds>(d).count();
            };
            const auto &timing = schedule.stats();
            std::cout << " main_core_pct=" << cpu * 100 / elapsed << " process_core_pct=" << process * 100 / elapsed
                      << " late_ticks=" << timing.lateTicks << " worst_late_us=" << us(timing.worstLate)
                      << " pacing_recovered_us=" << us(timing.recovered) << " pacing_pending_us=" << us(timing.pending)
                      << " pacing_dropped_us=" << us(timing.dropped);
        }
        if (stage) {
            auto form = stage->form == native::Form::Mega    ? "mega"
                        : stage->form == native::Form::Mini    ? "mini"
                        : stage->form == native::Form::Shell ? "shell"
                        : stage->form == native::Form::Fire  ? "fire"
                        : stage->form == native::Form::Super ? "super"
                                                             : "small";
            std::cout << " player=" << stage->player.column() << ',' << stage->player.row() << " coins=" << stage->coins
                      << " checkpoint=" << stage->atCheckpoint() << " seconds=" << stage->seconds()
                      << " time_bonus=" << stage->goal.timeBonus << " stomps=" << stage->stomps
                      << " deaths=" << stage->deaths << " form=" << form << " bonus_lives=" << stage->extraLives
                      << " pipes=" << stage->transfers << " doors=" << stage->doors
                      << " side_exits=" << stage->sideExits << " final_area=" << course->address.area
                      << " final_view=" << course->viewId << " cleared=" << stage->cleared()
                      << " goal_points=" << stage->goal.points << " goal_one_up=" << stage->goal.oneUp
                      << " star_coins=" << std::popcount(stage->starCoinMask) << " star_mask=" << stage->starCoinMask
                      << " final_course=" << course->address.world << '-' << course->address.course
                      << " total_star_coins=" << stage->totalStars();
            if (course->warp) {
                std::cout << " warp_world=" << course->warp->world;
            }
        }
        if (opt.timestamps) {
            double scene = device * rendered / frames;
            std::cout << " device_us=" << device << " device_us_per_tick=" << scene
                      << " empty_foreground_groups=" << stats.emptyForegroundGroups - warmup.emptyForegroundGroups
                      << " empty_near_groups=" << stats.emptyNearGroups - warmup.emptyNearGroups
                      << " projected_distant_groups=" << stats.projectedGroups[0] - warmup.projectedGroups[0]
                      << " projected_near_groups=" << stats.projectedGroups[1] - warmup.projectedGroups[1];
            if (builds) {
                double atlas = stats.atlasFrameUs - warmup.atlasFrameUs;
                std::cout << " atlas_frame_us=" << atlas / builds;
                if (rendered > builds) {
                    std::cout << " regular_frame_us=" << (device * rendered - atlas) / (rendered - builds);
                }
            }
            if (window) {
                double tail = (stats.windowTailUs - warmup.windowTailUs) / frames;
                std::cout << " window_tail_us_per_tick=" << tail << " device_to_window_us_per_tick=" << scene + tail;
            }
        }
        std::cout << '\n';
    }
    if (opt.frameTimes) {
        saveTimings(opt.frameTimes, start, std::span(timings).first(frames));
    }
    if (opt.dump) {
        // Read back the last camera state outside the timed interval.
        renderer.submitTerrain(camera, true, actors);
        save(opt.dump, renderer.pixels(), opt.scale);
    }
} catch (const std::exception &e) {
    std::cerr << "g3_course: " << e.what() << '\n';
    return 1;
}
