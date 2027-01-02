#pragma once
#include "g3/terrain.hpp"
#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace native {
struct Address {
    unsigned world, course, area;
    static Address parse(std::string_view value);
    // Zero outside the main-world tables. Slot numbers start at one.
    static unsigned areaCount(unsigned world, unsigned course);
    unsigned index() const;
};
// A one-based cartridge slot and the corresponding zero-based map node.
struct MapCourse {
    std::uint8_t world, course, node;
};
std::span<const MapCourse> normalCourseOrder();
// Map reveal target for a flag or castle. Cannon destinations live on the actor.
std::optional<Address> mapDestination(Address from, bool secret);

enum class Pipe { None, Up, Down, Left, Right };
// Only the cue track of the surface music is needed here. The DS
// sequence player advances in audio ticks, independent of the game clock.
struct MusicCues {
    std::vector<unsigned> pulses;
    unsigned tempo = 0, loopStart = 0, loopLength = 0;
};

struct PlayerHands;

struct Course {
    std::shared_ptr<const PlayerHands> playerHands;
    MusicCues music;
    g3::Terrain terrain{};
    int left, top, width, height, spawnX, spawnY;
    unsigned objects;
    // CourseScene::InitWrapLevel. The one-screen case uses a single
    // fixed12 mask for both directions, including fractional positions.
    int wrapMask = -1;
    int horizontalDistance(int delta) const {
        if (wrapMask != -1) {
            int half = (wrapMask + 1) / 2;
            delta = ((delta + half) & wrapMask) - half;
        }
        return std::abs(delta);
    }
    std::uint16_t startTime = 0;
    Address address{};
    bool openingCourse() const {
        return address.world == 1 && address.course == 1;
    }
    bool firstDesertCourse() const {
        return address.world == 2 && address.course == 1;
    }
    bool cloudCourse() const {
        return address.world == 2 && address.course == 2;
    }
    bool sewerCourse() const {
        return address.world == 2 && address.course == 3;
    }
    bool swingCourse() const {
        return address.world == 6 && address.course == 8 && address.area == 1 && viewId == 0;
    }
    bool tornadoCourse() const {
        return address.world == 6 && address.course == 7 && address.area == 1 && viewId == 0;
    }
    bool tornadoBonus() const {
        return address.world == 6 && address.course == 7 && address.area == 2;
    }
    bool duneCourse() const {
        return address.world == 2 && address.course == 4 && address.area == 1 && viewId == 0;
    }
    bool blockCourse() const {
        return address.world == 2 && address.course == 5;
    }
    bool springBonus() const {
        return address.world == 1 && address.course == 5 && address.area == 2;
    }
    bool skyLiftCourse() const {
        return address.world == 2 && address.course == 6;
    }
    bool mushroomRun() const {
        return address.world == 5 && address.course == 4 && address.area == 1;
    }
    bool cliffCourse() const {
        return address.world == 6 && address.course == 1 && address.area == 1;
    }
    bool tideCourse() const {
        return address.world == 6 && address.course == 2 && address.area == 1;
    }
    bool tideClouds() const {
        return address.world == 6 && address.course == 2 && address.area == 2;
    }
    bool pipeForest() const {
        return address.world == 6 && address.course == 3;
    }
    bool firebarCourse() const {
        return address.world == 6 && address.course == 4 && address.area == 1;
    }
    bool spinRiver() const {
        return address.world == 2 && address.course == 7;
    }
    bool spinCliffs() const {
        return address.world == 6 && address.course == 6;
    }
    bool lavaTower() const {
        return address.world == 6 && address.course == 10 && address.area == 1;
    }
    bool lavaArena() const {
        return address.world == 6 && address.course == 10 && address.area == 2;
    }
    bool spikeTower() const {
        return address.world == 6 && address.course == 9 && address.area == 1;
    }
    bool peteyRoom() const {
        return address.world == 5 && address.course == 10 && address.area == 2;
    }
    bool iceCastleHall() const {
        return address.world == 5 && address.course == 10 && address.area == 1;
    }
    bool winterHouse() const {
        return address.world == 5 && address.course == 8;
    }
    bool liftTower() const {
        return address.world == 5 && address.course == 9 && address.area == 1;
    }
    bool liftArena() const {
        return address.world == 5 && address.course == 9 && address.area == 2;
    }
    bool seesawCourse() const {
        return address.world == 4 && address.course == 2 && address.area == 1;
    }
    bool bombBattery() const {
        return address.world == 7 && address.course == 5;
    }
    bool skySpin() const {
        return address.world == 7 && address.course == 4;
    }
    bool skyPipes() const {
        return address.world == 7 && address.course == 8;
    }
    bool wigglerRide() const {
        return address.world == 7 && address.course == 3;
    }
    bool shiftingShaft() const {
        return address.world == 7 && address.course == 2 && address.area == 2;
    }
    bool railClouds() const {
        return address.world == 7 && address.course == 1 && address.area == 1;
    }
    bool switchbackCourse() const {
        return address.world == 7 && address.course == 7 && address.area == 1;
    }
    bool skyVine() const {
        return address.world == 7 && address.course == 6;
    }
    bool cloudSteps() const {
        return address.world == 4 && address.course == 2 && address.area == 2;
    }
    bool hasVine() const {
        return (winterHouse() && (address.area == 1 || (address.area == 2 && viewId == 1))) ||
               (fingerHouse() && address.area == 2) || pulseCourse() || seesawCourse() || wigglerCourse() ||
               vineRoom() || (skyVine() && address.area == 1 && viewId == 0);
    }
    bool vineRoom() const {
        return (openingCourse() && address.area == 2) || cloudSteps() || (skyVine() && address.area == 2) ||
               (address.world == 5 && address.course == 5 && address.area == 2);
    }
    bool pulseCourse() const {
        return address.world == 5 && address.course == 5 && address.area == 1;
    }
    bool brickCourse() const {
        return address.world == 5 && address.course == 7;
    }
    bool brickCave() const {
        return brickCourse() && address.area == 2;
    }
    bool iceFields() const {
        return address.world == 5 && address.course == 6 && address.area == 1;
    }
    bool iceHills() const {
        return address.world == 5 && address.course == 3 && address.area == 1;
    }
    bool frostCourse() const {
        return address.world == 5 && address.course == 2;
    }
    bool iceCave() const {
        return frostCourse() && address.area == 2;
    }
    bool snowCourse() const {
        return address.world == 5 && address.course == 1 && address.area == 1;
    }
    bool skewerHall() const {
        return address.world == 3 && address.course == 9 && address.area == 1;
    }
    bool skipperRoom() const {
        return address.world == 3 && address.course == 9 && address.area == 2;
    }
    bool finalHall() const {
        return address.world == 8 && address.course == 12 && address.area == 1;
    }
    bool finalMaze() const {
        return address.world == 8 && address.course == 12 && address.area == 2;
    }
    bool finalArena() const {
        return address.world == 8 && address.course == 12 && address.area == 3;
    }
    bool burnerHall() const {
        return finalHall() && (viewId == 2 || viewId == 3);
    }
    // Movement and the resident player pose bank must agree even when
    // a course is loaded in isolation with no neighboring level assets.
    bool icy() const {
        return iceCave() || iceHills() || iceFields() || iceCastleHall() || peteyRoom();
    }
    bool canCrouch() const {
        return icy() || burnerHall() || finalMaze() || (address.world == 1 && address.course == 4 && address.area == 1);
    }
    bool mirrorChamber() const {
        return finalHall() && (viewId == 1 || viewId == 4 || viewId == 5);
    }
    bool snakeTower() const {
        return address.world == 8 && address.course == 10 && address.area == 1;
    }
    bool snakeArena() const {
        return address.world == 8 && address.course == 10 && address.area == 2;
    }
    bool maskedArena() const {
        return stoneArena() || crusherArena() || snakeArena();
    }
    bool stoneTower() const {
        return address.world == 7 && address.course == 10 && address.area == 1;
    }
    bool stoneArena() const {
        return address.world == 7 && address.course == 10 && address.area == 2;
    }
    bool crusherTower() const {
        return address.world == 8 && address.course == 9 && address.area == 1;
    }
    bool crusherArena() const {
        return address.world == 8 && address.course == 9 && address.area == 2;
    }
    bool bombCave() const {
        return address.world == 4 && address.course == 5 && (address.area == 2 || address.area == 3);
    }
    bool wigglerCourse() const {
        return address.world == 4 && address.course == 4 && address.area == 1;
    }
    bool vineSwamp() const {
        return address.world == 4 && address.course == 7;
    }
    bool deepSwamp() const {
        return address.world == 4 && address.course == 6 && address.area == 1;
    }
    bool swampCourse() const {
        return address.world == 4 && address.course == 1 && address.area == 1;
    }
    bool scuttleCourse() const {
        return address.world == 8 && address.course == 4 && address.area == 1;
    }
    bool graveyard() const {
        return address.world == 8 && address.course == 1 && address.area == 1;
    }
    bool tankHall() const {
        return address.world == 6 && address.course == 11 && address.area == 1;
    }
    bool tankRoom() const {
        return address.world == 6 && address.course == 11 && address.area == 2;
    }
    bool ironHall() const {
        return address.world == 2 && address.course == 9 && address.area == 1;
    }
    bool batteryHall() const {
        return address.world == 2 && address.course == 9 && address.area == 2;
    }
    bool mummyRoom() const {
        return address.world == 2 && address.course == 9 && address.area == 3;
    }
    bool treetopsCourse() const {
        return address.world == 3 && address.course == 2;
    }
    bool treetopBonus() const {
        return treetopsCourse() && address.area == 2;
    }
    bool pipeMaze() const {
        return address.world == 3 && address.course == 5;
    }
    bool sharkCourse() const {
        return address.world == 1 && address.course == 6;
    }
    bool striderCourse() const {
        return address.world == 3 && address.course == 4;
    }
    bool jumpingFishCourse() const {
        return address.world == 3 && address.course == 6;
    }
    bool coastCourse() const {
        return address.world == 3 && address.course == 1;
    }
    bool turntableHouse() const {
        return address.world == 4 && address.course == 8;
    }
    bool fingerHouse() const {
        return address.world == 7 && address.course == 9;
    }
    bool ghostHouse() const {
        return address.world == 3 && address.course == 7 && address.area == 1 && viewId == 0;
    }
    bool ghostStairwell() const {
        return address.world == 3 && address.course == 7 && address.area == 2 && viewId == 0;
    }
    bool ghostExit() const {
        return ((address.world == 3 && address.course == 7) || winterHouse() || fingerHouse() || turntableHouse()) &&
               address.area == 3 && viewId <= 1;
    }
    bool ghostSideRoom() const {
        return address.world == 3 && address.course == 7 && address.area == 2 && (viewId == 1 || viewId == 2);
    }
    bool reefCourse() const {
        return address.world == 3 && address.course == 3;
    }
    bool eelCourse() const {
        return address.world == 4 && address.course == 3;
    }
    bool whirlpoolCourse() const {
        return address.world == 6 && address.course == 5;
    }
    bool morayCourse() const {
        return address.world == 8 && address.course == 3;
    }
    bool beachCourse() const {
        return sharkCourse() || striderCourse() || jumpingFishCourse() || coastCourse() || reefCourse() ||
               whirlpoolCourse() || morayCourse() || eelCourse();
    }
    static bool isNet(unsigned flags) {
        return (flags & 0x4000000) && flags >= 0x4000002;
    }
    bool netTower() const {
        return address.world == 3 && address.course == 8 && address.area == 1;
    }
    bool frameTower() const {
        return address.world == 4 && address.course == 9 && address.area == 1;
    }
    bool frameArena() const {
        return address.world == 4 && address.course == 9 && address.area == 2;
    }
    bool climbingTower() const {
        return netTower() || frameTower();
    }
    bool netArena() const {
        return address.world == 3 && address.course == 8 && address.area == 2;
    }
    bool secondTower() const {
        return address.world == 2 && address.course == 8;
    }
    bool firstTower() const {
        return address.world == 1 && address.course == 7 && address.area == 1;
    }
    bool towerPipeExit() const {
        return (firstTower() && viewId == 0) ||
               (secondTower() && address.area == 1 && (viewId == 1 || viewId == 2));
    }
    bool wheelBonus() const {
        return secondTower() && address.area == 2;
    }
    bool wheelRoom() const {
        return secondTower() && address.area == 1 && viewId == 0;
    }
    bool squareRoom() const {
        return secondTower() && address.area == 1 && viewId == 1;
    }
    bool eruptionCourse() const {
        return address.world == 8 && address.course == 8 && address.area == 1;
    }
    bool brothersCourse() const {
        return address.world == 8 && address.course == 7 && address.area == 1;
    }
    bool volcanoShaft() const {
        return address.world == 8 && address.course == 6 && address.area == 1;
    }
    bool snakeHall() const {
        return address.world == 7 && address.course == 11 && address.area == 1;
    }
    bool thunderRoom() const {
        return address.world == 7 && address.course == 11 && address.area == 2;
    }
    bool swingHall() const {
        return address.world == 4 && address.course == 10 && address.area == 1;
    }
    bool kuriboRoom() const {
        return address.world == 4 && address.course == 10 && address.area == 2;
    }
    bool balanceHall() const {
        return address.world == 8 && address.course == 5 && address.area == 1;
    }
    bool dryHall() const {
        return address.world == 8 && address.course == 11 && address.area == 1;
    }
    bool dryBridge() const {
        return address.world == 8 && address.course == 11 && address.area == 2;
    }
    bool usesCameraLead() const {
        return swingCourse() || seesawCourse() || openingCourse() || firstDesertCourse() || cloudCourse() ||
               duneCourse() || blockCourse() || skyLiftCourse() || wheelRoom() || wheelBonus() || squareRoom() || ironHall() ||
               batteryHall() || mummyRoom() || beachCourse() || treetopsCourse() || skySpin() || fingerHouse() ||
               turntableHouse() || skyPipes() || wigglerRide() || railClouds() || skyVine() || pipeMaze() ||
               ghostHouse() || ghostSideRoom() || ghostStairwell() || ghostExit() || climbingTower() || skewerHall() ||
               skipperRoom() || snowCourse() || frostCourse() || iceHills() || pulseCourse() || vineRoom() ||
               iceFields() || brickCourse() || winterHouse() || iceCastleHall() || cliffCourse() || tideCourse() ||
               pipeForest() || firebarCourse() || spinCliffs() || spinRiver() || tankHall() || tankRoom() ||
               swingHall() || snakeHall() || dryHall() || balanceHall() || brothersCourse() || eruptionCourse() ||
               graveyard() || wigglerCourse() || bombBattery() || bombCave() || vineSwamp() || swampCourse() ||
               scuttleCourse() || peteyRoom() || liftTower() || spikeTower() || lavaTower() || crusherTower() ||
               snakeTower() || stoneTower() || finalHall() || frameArena() || netArena() ||
               (sewerCourse() && address.area == 1 && goal);
    }
    bool sewerRoom() const {
        return slideChute || (sewerCourse() && address.area == 2);
    }
    bool usesWalkingBounds() const {
        return swingCourse() || seesawCourse() || duneCourse() || blockCourse() || skyLiftCourse() || secondTower() ||
               ironHall() || batteryHall() || mummyRoom() || beachCourse() || treetopsCourse() || skySpin() ||
               wigglerRide() || fingerHouse() || turntableHouse() || skyPipes() || railClouds() || skyVine() ||
               pipeMaze() || ghostHouse() || ghostSideRoom() || ghostStairwell() || ghostExit() || climbingTower() ||
               skewerHall() || skipperRoom() || snowCourse() || frostCourse() || iceHills() || pulseCourse() ||
               vineRoom() || iceFields() || brickCourse() || winterHouse() || cliffCourse() || tideCourse() ||
               pipeForest() || firebarCourse() || spinCliffs() || spinRiver() || tankHall() || tankRoom() ||
               swingHall() || snakeHall() || dryHall() || balanceHall() || brothersCourse() || eruptionCourse() ||
               graveyard() || wigglerCourse() || bombBattery() || bombCave() || vineSwamp() || swampCourse() ||
               scuttleCourse() || spikeTower() || lavaTower() || crusherTower() || snakeTower() || stoneTower() ||
               finalHall() || peteyRoom();
    }
    int downPipeCameraOffset() const {
        return blockCourse() || (reefCourse() && underwater) ? walking.upper : 32;
    }
    bool slideChute = false;
    bool vineBlock = false;
    bool miniMaze = false;
    // EntranceCollider rectangles beyond a view edge, in course pixels.
    struct EntranceZone {
        int left, top, right, bottom;
        unsigned area, entry;
        bool immediate, climbing, standing;
        bool timedShot = false;
    };
    std::vector<EntranceZone> entranceZones;
    struct SideExit {
        int top;
        unsigned entry;
        bool left;
        unsigned area;
        bool pipe = false;
        std::uint8_t height = 32;
    };
    std::vector<SideExit> sideExits;
    unsigned viewId = 0, spawnId = 0;
    unsigned paletteIndex = 0, enemyPalette = 0;
    struct Spawn {
        int x, y;
    };
    struct Entrance {
        int x, y;
        unsigned id, view, type, flags, targetArea, targetId;
        Spawn cameraOrigin{};
        bool timed = false;
        // Index of the starting point and signed number of segments.
        int pathStart = 0, pathSteps = 0;
        Pipe pipe() const;
        // COURSE_ENTRY_TYPE_EXIT_PIPE_{UP,DOWN,LEFT,RIGHT}_SHORT
        bool shortPipe() const {
            return type >= 16 && type <= 19;
        }
        bool slideEntry() const {
            return type == 9;
        }
        bool acceptsPassage(bool fromDoor) const {
            return fromDoor ? type == 0 || door() : pipe() != Pipe::None || slideEntry() || type == 10;
        }
        bool door() const {
            return type == 2;
        }
        int edge(Pipe mouth) const {
            if (mouth == Pipe::Up || mouth == Pipe::Down) {
                return y + (mouth == Pipe::Down ? 16 : 0);
            }
            return x + (mouth == Pipe::Right ? 16 : 0);
        }
        Spawn position() const;
    };
    // The six drop zones in 1-5 return above the main view. Type 1
    // uses a different vertical origin from a standing type 0.
    bool dropArrival(const Entrance &e) const {
        return address.world == 1 && address.course == 5 && address.area == 1 && e.type == 1 && e.y < top;
    }
    bool wheelBonusDoor(const Entrance &e) const {
        // The lower doors are reciprocal. The upper exit has no door
        // on the other side, just a standing entry above the lifts.
        return secondTower() && e.door() && e.id == e.targetId &&
               ((address.area == 1 && e.targetArea == 2 && e.id == 3) ||
                (address.area == 2 && e.targetArea == 1 && (e.id == 3 || e.id == 8)));
    }
    std::vector<Entrance> entrances;
    std::vector<Spawn> pipePoints;
    struct DippingSurface {
        int x, y;
        unsigned count, depth;
    };
    std::optional<DippingSurface> dippingSurface;
    std::optional<Spawn> waveFloor;
    std::vector<Spawn> fingers;
    struct FingerTarget : Spawn {
        bool power;
    };
    std::optional<FingerTarget> fingerTarget;
    struct FlyingCoin : Spawn {
        bool stationary;
    };
    std::optional<FlyingCoin> flyingCoin;
    struct FlyingBlock : Spawn {
        bool life;
    };
    // Ordered by spawn X for the one-way camera in the 6-2 cloud room.
    std::vector<FlyingBlock> flyingRow;
    std::vector<std::array<std::uint16_t, 6>> doorBackgrounds;
    // Indices into entrances, in cartridge order. The rest are still
    // needed for arrivals, including doors that lead to another view.
    std::vector<unsigned> passages;
    const Entrance *find(unsigned id) const;
    // Only the crossing axis matters. Entry IDs are scoped to the area.
    struct Checkpoint {
        int line;
        unsigned entry;
        bool vertical;
    };
    std::optional<Checkpoint> checkpoint;
    struct TowerSpawn {
        int x, y;
        unsigned runSpeed;
    };
    std::optional<TowerSpawn> towerBoss;
    struct Islet {
        int x, y;
        bool wide;
    };
    std::vector<Islet> islets;
    std::optional<Spawn> tiltPlatform;
    struct Bridge {
        Spawn boss, button;
        int floor, trigger;
        bool dry = false;
        // Only the last castle uses a pot, a captive and two bosses.
        Spawn captive{};
        int arenaLeft = 0;
        bool paired() const {
            return arenaLeft != 0;
        }
    };
    std::optional<Bridge> bridge;
    struct SandArena {
        Spawn home, marker;
        int trigger;
        // Local fixed12 displacements, positive Y down. Each contact
        // follows a joint of the cartridge animation, even without a GPU.
        struct Point {
            int right, y, left;
            int x(int facing) const {
                return facing < 0 ? left : right;
            }
        };
        struct Joints {
            std::array<Point, 4> parts;
            Point head;
        };
        Point mouth{}, keyStart{};
        std::array<std::vector<Joints>, 5> clips;
    };
    std::optional<SandArena> sandArena;
    struct CastleArena {
        Spawn home{}, marker{};
        int trigger = 0, left = 0;
        // Animation-local centre of the body contact, in fixed12.
        struct Contact {
            int x, y, z;
        };
    };
    struct ThunderArena : CastleArena {
        static constexpr unsigned release = 0x37;
        // Hand joint in fixed12 course coordinates, through the release frame.
        std::array<Spawn, release + 1> hand;
    };
    std::shared_ptr<const ThunderArena> thunderArena;
    struct KuriboArena : CastleArena {
        int right = 0;
        Spawn button{};
        static constexpr unsigned frames[] = {30, 20, 25, 30, 50, 80};
        static constexpr int fullScale = 0x7330;
        std::array<Contact, frames[0]> walk;
        std::array<Contact, frames[1]> carry;
    };
    std::shared_ptr<const KuriboArena> kuriboArena;
    struct PeteyArena : CastleArena {
        // BossPackun::RefreshNodePositions samples joints 3 and 5.
        struct Frame {
            Contact collider, bounds;
        };
        static constexpr unsigned lengths[] = {22, 8, 20, 30, 26, 10, 16, 100, 80, 130, 51, 51, 30, 75};
        std::array<std::vector<Frame>, std::size(lengths)> clips;
    };
    std::shared_ptr<const PeteyArena> peteyArena;
    struct SkipperArena : CastleArena {
        std::array<std::vector<Contact>, 5> clips;
    };
    std::optional<SkipperArena> skipperArena;
    std::optional<CastleArena> tankArena;
    struct Snowfield {
        struct Drift {
            int x, y;
            unsigned spans;
        };
        struct Branch {
            int x, y, sign;
        };
        std::vector<Drift> drifts;
        std::vector<Branch> branches;
        std::vector<Spawn> spikes;
        // The two rows in 5-1 are alternate starting points for one
        // roaming visitor. The initial World 5 map puts it at node 10.
        bool hammerHere = false;
        std::array<std::optional<Spawn>, 2> hammerStarts;
        std::optional<Spawn> growing;
        // Pre-sampled Gabon hand and mouth positions in fixed12.
        struct Joint {
            int x, y;
        };
        struct Frame {
            Joint mouth, right, left;
        };
        std::array<std::vector<Frame>, 4> clips;
    };
    std::optional<Snowfield> snow;
    struct WalkerSpawn {
        int x, y;
        bool winged = false;
    };
    std::vector<WalkerSpawn> walkers;
    std::vector<Spawn> ceilingPipes;
    std::optional<Spawn> walkerPipe; // left-facing GoombaOrBombheiCreator
    // Half-pixel steps along a tile track, shared by every attempt.
    struct TileTrack {
        Spawn origin{};
        std::vector<Spawn> path;
        int start = 0;
        bool loop = false;
    };
    struct Swing : TileTrack {
        unsigned settings;
        bool mushroom;
        int length() const {
            return (4 + int(settings & 7)) * 16;
        }
        int widthIndex() const {
            return (settings >> 4) & 3;
        }
    };
    std::vector<Swing> swings;
    struct CloudSpan {
        int x, y;
        unsigned spans;
    };
    std::vector<CloudSpan> cloudSpans;
    std::vector<TileTrack> wheelTracks;
    struct LiftTrack : TileTrack {
        bool waitForRider, reverseAtEnd;
        // A falling frame can rejoin the same rail at an earlier sample.
        int returnIndex = -1;
    };
    std::vector<LiftTrack> liftTracks;
    void prepareTileTracks();
    std::vector<Spawn> seesaws, launchers, whomps, posts;
    struct BoneSpawn {
        int x, y;
        bool large;
    };
    std::vector<BoneSpawn> dryBones;
    struct LaunchPipe {
        int x, y; // centre of rim
        unsigned variant = 4;
        int bend() const; // signed steps of 1/256 turn, positive to the right
    };
    std::vector<LaunchPipe> cannons;
    struct Warp {
        int x, y;
        unsigned world;
    };
    std::optional<Warp> warp;
    struct Spark {
        int x, y;
        unsigned panel = 0; // bit of the panel that carries this spark
    };
    std::vector<Spark> sparks;
    std::vector<Spawn> netPanels;
    bool smallNet = false; // KaitenWaku and KaitenAmi can occur in different views of one area.
    struct PanelBounds {
        int halfWidth, halfHeight, offsetY;
    };
    PanelBounds panelBounds() const {
        // KaitenWaku and KaitenAmi use different contact rectangles.
        return smallNet ? PanelBounds{18, 18, 4} : PanelBounds{96, 32, 0};
    }
    struct NetKoopa {
        int x, y; // centre and feet in native pixels
        int low, high; // horizontal side probes or vertical net edges, in pixels
        bool red, behind, vertical;
    };
    std::vector<NetKoopa> netKoopas;
    struct Follow {
        int upper, lower; // distances from the top of the view, in pixels
    };
    Follow walking{96, 136}, launching{64, 128};
    bool towerShaft() const {
        return width == 256 && height > 192 && (!stones.empty() || volcanoShaft() || shiftingShaft());
    }
    struct Mushroom {
        int x, y; // centre and top of the level cap in course pixels
        unsigned settings;
        bool travels = false;
    };
    std::vector<Mushroom> mushrooms, springs, heightMushrooms, pulses;
    struct Pulley {
        int x, y, spacing, left, right; // wheel origin and hanging lengths in pixels
    };
    std::vector<Pulley> pulleys;
    struct BumpPlatform {
        int x, y, halfWidth;
    };
    std::vector<BumpPlatform> platforms;
    struct Battery {
        int x, base, extensions;
        // A fixed cannon has a stand and optional extensions. Rotating
        // columns consist of individually animated 16-pixel segments.
        unsigned char segments = 0, followers = 0, facing = 0, reverse = 0;
        std::array<unsigned char, 8> leader{};
        bool magnum = false;
        std::int8_t fixedDirection = 0; // zero aims at the player
        int top() const {
            return magnum ? base - 78 : segments ? base - 16 * segments : base - 33 - 16 * extensions;
        }
    };
    std::vector<Battery> batteries;
    struct HangTracks {
        struct Point {
            int x, y;
        };
        std::array<Point, 12> lower, up;
        std::array<Point, 10> grab;
        std::array<Point, 30> wait, left, right;
    };
    std::shared_ptr<const HangTracks> hangTracks;
    struct SpawnZone {
        int left, top, right, bottom, altitude;
    };
    std::vector<SpawnZone> cloudZones;
    std::vector<Spawn> tornadoes;
    struct BulletZone {
        SpawnZone bounds;
        bool aimAtPlayer;
    };
    std::vector<BulletZone> bulletZones;
    size_t bulletCapacity() const {
        // Cannons stop at ten active shots. A creator can fire again
        // after 240 ticks, before its previous shot leaves the view.
        return (batteries.empty() && !tankArena ? 0 : 10) + 2 * bulletZones.size();
    }
    struct PlantRim {
        int x, y;
        Pipe direction = Pipe::Up;
        bool shooting = false;
        bool horizontal() const {
            return direction == Pipe::Left || direction == Pipe::Right;
        }
    };
    std::vector<PlantRim> pipePlants;
    struct Arrow {
        int x, y;
        unsigned direction;
    };
    std::vector<Arrow> arrows;
    // Placed coins can overlap a decorative panel. The index follows
    // the actor's area-wide order, independently of the chosen view.
    struct PlacedCoin {
        std::uint16_t column : 9, behind : 1, halfX : 1, halfY : 1;
        std::uint8_t row, index;
    };
    std::vector<PlacedCoin> placedCoins;
    static constexpr unsigned placedCapacity = 128;
    // Large groups are ordered by height at load time. Skip distant
    // floors for both sensor probes and sprite submission.
    std::span<const PlacedCoin> coinsInRows(int first, int last) const {
        if (placedCoins.size() <= 32) {
            return placedCoins;
        }
        auto before = [](PlacedCoin coin, int row) { return coin.row < row; };
        auto begin = std::lower_bound(placedCoins.begin(), placedCoins.end(), first, before);
        return {begin, std::lower_bound(begin, placedCoins.end(), last + 1, before)};
    }
    void placeCoin(unsigned column, unsigned row, unsigned index, bool behind = false, bool halfX = false,
                   bool halfY = false) {
        placedCoins.push_back({std::uint16_t(column), behind, halfX, halfY, std::uint8_t(row), std::uint8_t(index)});
        pickups.include(column, row);
        if (halfX || halfY) {
            pickups.include(column + halfX, (row + halfY) & 255);
            if (halfX && halfY) {
                pickups.include(column + 1, row);
                pickups.include(column, (row + 1) & 255);
            }
        }
    }
    std::optional<Spawn> cameraFence;
    struct LeftStop {
        int x, top, bottom;
    };
    std::vector<LeftStop> leftStops;
    struct Water {
        int level, rise, speed;
        unsigned event, alpha;
        unsigned holds = 0; // Home and peak hold times in seconds, low nibble first.
        static constexpr unsigned opaque = 3, banks = opaque + 1;
        unsigned bank() const {
            return alpha == 31 ? opaque : alpha == 18 ? 2 : unsigned(alpha == 21);
        }
    };
    std::optional<Water> water;
    std::vector<int> barrelCenters;
    std::vector<Spawn> growingBlocks;
    // Sea grids put the entire view below the surface. They have no
    // moving waterline, switch or foreground wave strip.
    bool underwater = false;
    struct Switch {
        int x, y;
        unsigned event;
    };
    struct WaterSwitch : Switch {
        unsigned short resetDelay = 0; // Block::AdvanceHoldThenReset after the flag expires.
        bool inverted = false;
    };
    std::optional<WaterSwitch> waterSwitch, upperWaterSwitch;
    // SunaSurface and its controlling switch share a course event.
    std::vector<Switch> dunes;
    struct SandSwitch : Switch {
        bool inverted;
        bool hidden = false, retracts = false, blue = false, permanent = false;
    };
    // A single non-repeating FlagSequenceGate. The rectangles are
    // stored in event order so each step touches only the next span.
    struct BrickSequence {
        struct Rect {
            std::uint16_t column, row;
            std::uint8_t width, height, event;
        };
        std::vector<Rect> steps;
        unsigned first = 0, last = 0, period = 0;
        static constexpr unsigned tile = 0x2b;
    } bricks;
    std::vector<SandSwitch> sandSwitches;
    // Fixed anchor above the room. The actor row already includes the
    // spawn offset of (8,16) before HangingStripBlock raises it 136 px.
    struct StripBlock : Spawn {
        bool star;
    };
    std::vector<StripBlock> stripBlocks;
    struct BlueTile {
        std::uint16_t column, row, normal, active;
    };
    std::vector<BlueTile> blueTiles;
    struct BeetleSpawn {
        int x, y, side, direction;
    };
    std::vector<BeetleSpawn> beetles;
    std::vector<Spawn> snails;
    std::vector<Spawn> manholes, swoopers;
    struct WhirlpoolSpawn {
        int x, y;
        bool hides;
    };
    std::vector<WhirlpoolSpawn> whirlpools;
    struct Drain {
        int left, right, top;
        unsigned entry;
    };
    std::optional<Drain> drain;
    struct FishSpawn {
        int x, y;
        bool large;
        std::int16_t speed = 0x800;
        bool chase = false;
    };
    struct AngledCoin {
        int x, y, speedX, speedY;
        bool trail = false;
    };
    struct Current {
        int x, y; // Centre of the pipe opening, in pixels.
        enum Direction : std::uint8_t { Up, Down, Right, Left } direction;
        std::uint8_t event = 0;
        bool horizontal() const {
            return direction == Right || direction == Left;
        }
    };
    std::vector<Current> currents;
    std::vector<AngledCoin> angledCoins;
    std::vector<FishSpawn> fish;
    std::vector<SpawnZone> fishZones;
    // Sample the animation joints on load. Collision needs no GPU readback.
    std::vector<Spawn> bobOmbs, bombPipes, ceilingSpinies, drawbridges;
    bool hasBombs() const {
        return !bobOmbs.empty() || !bombPipes.empty();
    }
    struct WigglerSpawn : Spawn {
        bool wide;
    };
    std::vector<WigglerSpawn> wigglers;
    struct WebRoom {
        struct Nest {
            int x, y;
            int reach; // maximum thread length in pixels, zero for falling bugs
        };
        std::vector<Nest> nests;
        std::vector<SpawnZone> zones;
    };
    std::shared_ptr<const WebRoom> webs;
    struct SwampPath {
        struct Point {
            int x, y, speed, acceleration;
            unsigned headCue;
        };
        struct Joint {
            int x, y, z;
        };
        int scale;
        unsigned retryIndex;
        static constexpr unsigned frames = 60;
        std::vector<Point> points;
        // Joint 4 drives the moving head contact independently of drawing.
        std::array<std::array<Joint, frames>, 4> head;
    };
    std::shared_ptr<const SwampPath> swamp;
    std::vector<Spawn> bumpers;
    std::vector<SpawnZone> sharkZones;
    std::vector<int> sharkAmbushes;
    size_t sharkCapacity() const {
        // Allow six pairs per creator, plus the four independent ambushes.
        return sharkZones.size() * 12 + sharkAmbushes.size();
    }
    struct MorayRoom {
        struct Eel {
            int x, y;
            bool ambush, left, patrol, giant = false;
        };
        std::vector<Eel> eels;
        SpawnZone zone{};
        Spawn home{};
        struct Joints {
            std::array<Spawn, 6> head, spine;
        };
        std::array<Joints, 80> chase;
        std::array<std::array<int, 30>, 2> lunge;
    };
    std::shared_ptr<const MorayRoom> morays;
    std::vector<SpawnZone> chaseZones;
    struct Strider {
        int x;
        bool stationary;
    };
    std::vector<Strider> striders;
    std::vector<Spawn> surfaceJumpers;
    std::vector<SpawnZone> spinyFishZones;
    std::vector<Spawn> chomps;
    struct Balloon {
        static constexpr unsigned lengths[]{60, 30, 10};
        static constexpr unsigned first[]{0, lengths[0], lengths[0] + lengths[1]};
        Spawn origin;
        int left, top, right, bottom;
    };
    std::vector<Balloon> balloons;
    std::vector<Spawn> turntables;
    struct BlooperSpawn {
        int x, y;
        bool followFacing = false;
    };
    std::vector<BlooperSpawn> bloopers;
    std::vector<Spawn> kelp, boos, pumpkins, broozers, crows;
    // Local mouth translation at each half frame of the bite clip.
    std::vector<std::array<int, 3>> bitePath;
    static constexpr unsigned fishPerZone = 2;
    size_t movingCoinCapacity() const {
        return angledCoins.size() + 2 * std::ranges::count(angledCoins, true, &AngledCoin::trail);
    }
    size_t fishCapacity() const {
        return fish.size() + fishPerZone * fishZones.size() + 8 * chaseZones.size();
    }
    struct Sign {
        int x, y;
        bool small;
    };
    std::vector<Sign> rightSigns;
    struct PlantSpawn {
        int x, y;
        bool giant = false, shooting = false;
    };
    std::vector<PlantSpawn> groundPlants;
    // A red switch swaps the two outline variants for the same solid panel.
    static constexpr unsigned redPanel = 0x5ff;
    struct RedSwitch {
        int x, y;
        bool inverted = false;
    };
    std::optional<RedSwitch> redSwitch;
    struct RedTile {
        int column, row;
        std::uint16_t outline;
    };
    std::vector<RedTile> redTiles;
    // Six mirror-aware panels per image. Collision switches before the
    // first fade step, so the same image can have two different surfaces.
    struct Stairs {
        static constexpr unsigned first = 0x5d0, count = 6;
        struct Cell {
            std::uint16_t column, row, original, index;
        };
        std::vector<Cell> cells;
        unsigned event = 0;
        std::optional<size_t> doorSwitch;
        std::array<unsigned, 4> duration{};
        static constexpr unsigned panel(bool raised, unsigned step, unsigned index) {
            return first + ((raised ? 0 : 4) + step) * count + index;
        }
    } stairs;
    // Attack clip, one local head position per integral animation frame.
    struct HeadPosition {
        int x, y, z;
    };
    std::vector<HeadPosition> plantHeads;
    struct ShootingPose {
        HeadPosition head, muzzle;
    };
    std::vector<ShootingPose> shootingPoses;
    struct Gate {
        int x, y; // hinge, in pixels
        unsigned facing; // WBen creation parameter, low three bits
        bool horizontal() const {
            return facing >= 4;
        }
        bool opensDown() const {
            return facing & 1;
        }
    };
    std::vector<Gate> gates;
    std::optional<Spawn> upperStop, chuteCorner;
    struct ScrollLimit {
        int left, right, y;
        bool floor; // lower limit on the camera's top edge
    };
    std::vector<ScrollLimit> scrollLimits;
    struct Lift {
        enum Axis { Vertical, Horizontal, Stream, Rider, Climb, Fall, Track, Frame } axis;
        int x, y, width, range; // left edge, line height, width and travel in pixels
        int direction, speed; // course-space sign and fixed12 speed
        int margin() const {
            return axis == Horizontal ? 304 : 48;
        }
        int activationX() const {
            return x - 256 - margin();
        }
    };
    std::vector<Lift> lifts;
    // PathScroll uses view centres in pixels and fixed12 rates.
    struct ScrollPoint {
        int x, y, speed, acceleration;
    };
    struct WavePoint {
        int x, speed, acceleration, delay;
        bool low;
    };
    std::vector<WavePoint> wavePath;
    std::vector<ScrollPoint> scrollPath;
    // Only a one-way path can permanently retire lifts behind the view.
    bool forwardLifts() const {
        return !scrollPath.empty() && !switchbackCourse();
    }
    // PathTileChain in the second World 8 tower. The ordinary and
    // checkpoint entries share one list of tile-aligned positions.
    struct SnakePath {
        static constexpr unsigned tile = 0x28;
        unsigned length = 0;
        std::shared_ptr<const SnakePath> second;
        std::vector<Spawn> cells;
        unsigned checkpoint = 0;
        std::array<Spawn, 3> starters{};
    } snake;
    unsigned retrySegment = 0;
    struct BellowsPipe {
        Spawn base, pump; // pipe base and pump base, in course pixels
        unsigned area, entry;
    };
    std::optional<BellowsPipe> bellows;
    struct IronBall {
        int x, y;
        unsigned speed;
        bool large, right, elastic = false;
        std::uint8_t group = 0;
        int activationX() const {
            return x - (large ? 344 : 320);
        }
    };
    std::vector<IronBall> ironBalls;
    struct SpikeBall {
        int x, y;
        std::uint16_t phase;
        int step;
    };
    std::vector<SpikeBall> spikeBalls;
    struct Burner {
        int x, y;
        std::int8_t dx, dy;
        bool cycling;
    };
    std::vector<Burner> burners;
    struct Firebar {
        int x, y;
        std::int16_t step;
        std::uint8_t count;
        bool opposite;
        static constexpr int spacing = 12;
        int reach() const {
            return count * spacing;
        }
        unsigned flames() const {
            return 1 + count * (1 + opposite);
        }
    };
    std::vector<Firebar> firebars;
    struct RegionPart {
        struct Gate {
            int x, top, bottom;
        };
        struct Panel {
            int x, y;
            std::uint16_t normal, loop;
        };
        int left = 0, right = 0, top = 0, bottom = 0;
        std::vector<Gate> gates;
        std::vector<Panel> panels;
    };
    std::vector<RegionPart> regions;
    struct Skewer {
        // Axis is the fixed transverse coordinate. Home and tip lie along the stroke.
        int axis, home;
        unsigned delay, hold;
        bool negative, startRetracted;
        bool horizontal = false, shortCycle = false;
        unsigned travel = 16; // sixteenths of the full stroke
        int extension(unsigned age) const;
        bool touches(int tip, int playerX, int feet, int halfWidth, int height) const;
    };
    std::vector<Skewer> skewers;
    bool mixedSkewers = false;
    std::optional<Spawn> whompPatrol;
    struct Pendulum {
        int x, y, units;
    };
    std::optional<Pendulum> pendulum;
    std::vector<Pendulum> vines;
    struct RailHall {
        struct Start {
            int x, y, speed;
            unsigned flag;
            bool wait;
        };
        std::vector<Start> starts;
        unsigned initialFlags = 0;
        Pendulum second{};
        SpawnZone switchZone{};
    };
    std::shared_ptr<const RailHall> rails;
    struct LeadRamp {
        int start, width, offset;
    };
    std::optional<LeadRamp> leadRamp;
    struct Wheel {
        int x, y, step;
        bool river = false, rolling = false;
    };
    std::vector<Wheel> wheels;
    struct Square {
        int x, y, step, wait;
        unsigned flag;
        enum Shape : unsigned char { Box, Triangle, Rectangle };
        Shape shape = Box;
    };
    std::vector<Square> squares;
    struct Toggle {
        int x, y;
        unsigned flag;
    };
    std::vector<Toggle> toggles;
    // Sprite 228. A2DE places at most one in a view. The second
    // row awards a Mini Mushroom in place of the Blue Shell.
    struct Roulette {
        int x, y;
        bool mini;
    };
    std::optional<Roulette> roulette;
    std::optional<Spawn> jumpBoard, shaftLift;
    // ShiftingLift has a separate placement for a checkpoint restart.
    std::array<Spawn, 2> shiftingLifts{};
    struct Hopper {
        int x, y, heads;
    };
    std::vector<Hopper> hoppers;
    std::optional<Spawn> boomerangBro;
    struct BrotherSpawn {
        enum Kind { Boomerang, Fire, Sledge };
        Spawn at;
        Kind kind;
    };
    std::vector<BrotherSpawn> brothers;
    std::vector<Spawn> kabombs;
    struct SpikedSpawn {
        int x, y;
        int segments; // one for a Spiny, two to nine for a Pokey
    };
    std::vector<SpikedSpawn> spiked;
    struct Rope {
        int x, y, length, rise; // left pin and signed rise to the right pin, in pixels
    };
    std::vector<Rope> ropes;
    std::optional<int> lava, poison;
    int lavaSpeed = 0; // Fixed12 rise per tick for ungated lava.
    std::vector<Spawn> rollingLogs;
    bool hasPlantShots() const {
        return !shootingPoses.empty() || shootingPipes;
    }
    bool shootingPipes = false;
    // Pendulum decks have a fixed pivot and an absolute course clock.
    // Store dimensions in pixels and phases in 16-bit turns.
    struct SwingDeck {
        int x, y, halfWidth, drop, amplitude, rate, phase;
        int angle(unsigned tick) const;
    };
    struct ThwompSpawn {
        int x, y;
        bool big;
    };
    std::vector<SwingDeck> decks;
    std::vector<ThwompSpawn> thwomps;

    std::vector<Spawn> bubbles;
    struct RedRing {
        Spawn center;
        std::array<Spawn, 8> coins; // centre X, bottom Y
    };
    std::optional<RedRing> ring;
    struct Stone {
        Stone(int x, int y, unsigned settings);
        Stone(int x, int y, unsigned settings, bool vertical);
        int maxSpeed = 0; // Fixed12. Zero selects the damaging edge mover's timed path.
        int x, y, width, height, dx, dy; // pixels, origin and full travel
        unsigned spikes, scan;
        enum Edge : unsigned { Top = 1, Bottom = 2, Right = 4, Left = 8 };
        int ramp, step, duration, reverse, cycle;
        bool intersects(int left, int top, int right, int bottom) const;
    };
    std::vector<Stone> stones;
    struct KoopaSpawn {
        int x, y;
        bool red;
        bool winged = false;
        bool vertical = false;
        bool horizontal = false;
        enum Buzzy : std::uint8_t { None, Shell, Floor, Ceiling };
        Buzzy buzzy = None;
        enum Direction : std::uint8_t { Nearest, RightOrUp, LeftOrDown };
        Direction direction = Nearest;
        bool accelerate = false;
    };
    std::vector<KoopaSpawn> koopas;
    struct Goal {
        int x, y;
        bool secret;
    };
    std::optional<Goal> goal;
    struct StarCoin {
        int x, y;
        unsigned index;
        bool raised, behind = false;
    };
    std::vector<StarCoin> starCoins;
    // One bit per eight columns of a tile row. A set bit proves that none of the
    // player's sensors can reach a tile coin, sprite coin or outline block. Rooms
    // built without the cartridge decoder default to the full test.
    struct PickupAreas {
        std::array<std::uint64_t, 256> empty{};
        void beginDecode() {
            empty.fill(~std::uint64_t{0});
        }
        // coinContacts reaches one column either side and up to three
        // rows above the feet. Expand the tile to include every possible
        // foot position. Keep one mask per foot row to reject probes
        // above or below a coin without scanning the contact pattern.
        // Wrap both mark and query so probes just outside the map still
        // see edge tiles. The exact test rejects out-of-range cells.
        static constexpr std::uint64_t bit(unsigned column) {
            return std::uint64_t{1} << ((column & 511) / 8);
        }
        void include(unsigned column, unsigned row) {
            auto columns = bit(column - 1) | bit(column + 1);
            for (unsigned dy = 0; dy <= 3; ++dy) {
                empty[(row + dy) & 255] &= ~columns;
            }
        }
        bool possible(unsigned column, unsigned row) const {
            return !(empty[row & 255] & bit(column));
        }
    } pickups;
    static constexpr unsigned coinFlags = 0x20000;
    // Removals and overwritten rectangles leave a conservative match.
    // This also covers undoing edits when retrying from a checkpoint.
    void storeTile(unsigned column, unsigned row, std::uint16_t id) {
        terrain.cells[row][column] = id;
        if ((id & ~1u) == 0x20 || (id < std::size(terrain.flags) && (terrain.flags[id] & 0xffff0000u) == coinFlags)) {
            pickups.include(column, row);
        }
    }
    std::vector<int> balloonHeights;
    // Simulation only needs the clamped top left of the gameplay view.
    // Leave animation, wipes and counter packing to the display camera.
    struct ViewOrigin {
        int x, y;
    };
    ViewOrigin viewOrigin(int x, int y) const {
        return {std::clamp(x, left, left + std::max(0, width - 256)),
                std::clamp(y, top, top + std::max(0, height - 192))};
    }
    g3::Camera camera(int x, int y, unsigned frame = 0, bool collision = false) const;
};
using Bytes = std::span<const std::uint8_t>;
void decompress(Bytes source, std::span<std::uint8_t> output);

class Cartridge {
    friend class Models;
    std::vector<std::uint8_t> playerMotion, playerFinishing;
    std::shared_ptr<const PlayerHands> playerHands;
    void readPlayerMotion();
    void sampleBalloonHeights(Course &room) const;
    void sampleSwimmer(Course::SwampPath &path) const;
    void sampleMorays(Course::MorayRoom &room) const;
    std::vector<std::uint8_t> rom;
    Bytes file(unsigned id) const;
    std::array<std::uint8_t, 512> wipe;
    std::array<std::uint8_t, 128 * 128> iris;
    void readWipe();
    void readPlantHeads(Course &room) const;
    void readBitePath(Course &room) const;
    void readSnowSpike(Course::Snowfield &field) const;
    void readHangTracks(Course::HangTracks &tracks) const;
    void readThunder(Course::ThunderArena &room) const;
    void readKuribo(Course::KuriboArena &room) const;
    void readPetey(Course::PeteyArena &room) const;
    void readSkipper(Course::SkipperArena &room) const;
    void readSandWorm(Course::SandArena &room) const;

public:
    explicit Cartridge(const char *path);
    void load(Address address, Course &dest, std::optional<unsigned> entrance = {}) const;
};

// Own one decoded room per reachable (area, view) pair. Loading the level
// finishes all ROM reads before the first tick, including return trips.
class Level {
    std::vector<std::unique_ptr<Course>> rooms;
    std::unique_ptr<Level> following;

public:
    Level(const Cartridge &cart, Address address, std::optional<unsigned> entrance = {}, bool followPipes = true);
    // Follow supported normal exits while the ROM is resident.
    void preloadNext(const Cartridge &cart, unsigned count = 1);
    auto areas() const {
        return std::span(rooms);
    }
    const Level *nextCourse() const {
        return following.get();
    }
    Course &start() const {
        return *rooms.front();
    }
    Course *destination(unsigned area, unsigned id, bool door = false) const;
    size_t size() const {
        return rooms.size();
    }
};
} // namespace native
