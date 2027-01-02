#pragma once
#include "movement.hpp"
#include "g3/actors.hpp"

namespace native {
// Immutable pose ranges in the resident mesh buffer. The draw list reuses
// storage reserved at stage load.
class Models {
    // Only the synthetic rendering tests construct a bank without cartridge data.
    friend struct ProjectionFixture;
    // Live play passes the finished vector to the tracker without a copy.
    friend class FrameChanges;
    Models() = default;

    struct Character {
        g3::Actor idle{}, jump{}, fall{}, spin{}, wall{}, shoot{};
        std::array<g3::Actor, 12> run{};
        std::array<g3::Actor, 8> swim{}, traverse{};
        g3::Actor grip{};
        using CarryPoses = CarryMotion::Clips<g3::Actor>;
        std::unique_ptr<CarryPoses> carry;
        struct LedgePoses {
            g3::Actor stand{}, hang{};
            std::array<g3::Actor, 12> lower{}, up{};
            std::array<g3::Actor, 10> grab{};
            std::array<std::array<g3::Actor, 6>, 4> steps{};
        };
        std::unique_ptr<LedgePoses> ledge;
        std::array<g3::Actor, 8> climb{}, across{};
        std::array<g3::Actor, 4> punch{};
        g3::Actor netWait{};
        struct PlantPoses {
            g3::Actor wait;
            std::array<g3::Actor, 6> grab;
            std::array<g3::Actor, 8> climb;
        };
        std::unique_ptr<PlantPoses> plant;
        std::array<g3::Actor, 8> swing{};
        std::array<g3::Actor, 9> paddle{};
        g3::Actor floatPose{};
        std::array<g3::Actor, 10> flip{};
        std::array<g3::Actor, 4> dive{};
        std::array<g3::Actor, 6> impact{};
        std::array<g3::Actor, 3> grab{}, leap{};
        std::array<g3::Actor, 2> land{};
        std::array<g3::Actor, 5> celebrate{};
        g3::Actor slide{}, slip{}, wait{}, stoop{};
    } small, large;
    std::array<g3::Actor, FireAttack::frames / FireAttack::step> fireAttack{};
    std::vector<g3::Actor> swimDeath;
    using Rising = std::array<g3::Actor, 16>;
    Rising mushroom{}, mini{}, flower{}, star{}, life{};
    std::array<g3::Actor, 4> coin{}, shot{}, question{};
    std::array<g3::Actor, 2> coinGlint{};
    g3::Actor currentBubble{};
    std::array<g3::Actor, 6> boo{};
    std::vector<g3::Actor> turntable, balloon;
    std::array<g3::Actor, 3> thwomp{};
    g3::Actor spikeBall{};
    g3::Actor snakeBlock{}, brick{}, starCoin{}, rememberedCoin{}, board{};
    g3::Actor launcher{}, cannon{}, manhole{}, gate{};
    std::vector<g3::Actor> warpPoses;
    std::vector<g3::Actor> bentPipes;
    g3::Actor panel{}, netFrame{}, netBacking{}, spark{};
    struct DipArt {
        g3::Actor flat, left, middle, right;
    };
    std::unique_ptr<DipArt> dipArt;
    g3::Actor waveFloor{};
    std::array<std::vector<g3::Actor>, std::size(Stage::NetKoopa::frames)> netKoopa;
    std::array<g3::Actor, 2> electricity{};
    g3::Actor pump{}, cork{}, rightSign{};
    std::array<g3::Actor, 3> arrows{};
    struct Winter {
        std::array<std::vector<g3::Actor>, 4> spikes;
        std::array<g3::Actor, 2> branches, caps;
        std::array<g3::Actor, 8> brothers;
        g3::Actor patch, landed, ball, hammer;
        std::array<g3::Actor, 33> strips;
        g3::Actor bend;
    };
    std::unique_ptr<Winter> winter;
    std::array<std::vector<g3::Actor>, 2> finger;
    struct ShellArt {
        std::vector<g3::Actor> attachments;
        g3::Actor slide, item;
        Rising emerging{};
    };
    std::unique_ptr<ShellArt> shell;
    std::vector<g3::Actor> flyingBlock;
    g3::Actor revealedBlock;
    void drawFlyingCoin(const Snowfield::FlyingCoin &, g3::Camera);
    std::array<g3::Actor, 2> growing;
    void drawGrowing(Course::Spawn, const Snowfield::Growing &, g3::Camera);
    void drawSnow(const Stage &, g3::Camera);
    struct Sewer {
        g3::Actor barrel{}, strip{};
        std::array<g3::Actor, Course::Water::banks> surface{}, submerged{};
        std::array<g3::Actor, 4> dune{};
        std::array<g3::Actor, 3> button{}, redButton{}, blueButton{};
        std::array<g3::Actor, 8> perch{}, bank{};
        std::array<g3::Actor, 12> flight{};
        std::array<g3::Actor, 30> plant{};
        std::vector<g3::Actor> shooting;
    };
    std::unique_ptr<Sewer> sewer;
    std::vector<g3::Actor> beetleFrames, buzzyFrames;
    g3::Actor buzzyShell{};
    std::array<std::vector<g3::Actor>, 3> snailFrames;
    struct ChompPoses {
        std::array<g3::Actor, 24> posts;
        std::array<std::vector<g3::Actor>, 2> jaws;
        g3::Actor link;
    };
    std::unique_ptr<ChompPoses> chainChomp;
    struct SeaModels {
        g3::Actor bumper;
        std::vector<g3::Actor> shark;
        std::array<std::vector<g3::Actor>, 5> clips;
    };
    std::unique_ptr<SeaModels> sea;
    std::vector<g3::Actor> kelp, whirlpool, tornado;
    std::array<std::vector<g3::Actor>, std::size(Blooper::frames)> blooper;
    struct River {
        g3::Actor axle{}, deck{};
        std::array<std::vector<g3::Actor>, 3> skater;
        std::vector<g3::Actor> bomb;
    };
    std::unique_ptr<River> river;
    std::vector<g3::Actor> spinyFish;
    std::array<std::vector<g3::Actor>, 2> fish;
    std::array<std::vector<g3::Actor>, 2> chomp;
    g3::Actor pulleyWheel{}, pulleyLift{}, cable{}, crossbar{};
    std::array<g3::Actor, 2> toggle{};
    g3::Actor rouletteFrame{};
    std::unique_ptr<std::array<g3::Actor, 7>> shiftingDecks;
    g3::Actor axle{}, wheelPlatform{}, squareLift{}, jumpBoard{}, shaftLift{};
    std::array<g3::Actor, 2> ironBalls{};
    struct BurnerSet {
        g3::Actor cannon{};
        std::array<g3::Actor, BurnerMotion::frames> flames{};
        float stretch = 1;
    };
    std::unique_ptr<BurnerSet> burners;
    std::array<g3::Actor, 4> firebar{};
    g3::Actor skewer{}, tiltDeck{}, tiltChain{}, balanceIslet{}, rollingLog{}, poison{};
    using WhompPoses = std::array<g3::Actor, Whomp::poseCount + WhompPatrol::walkFrames>;
    std::unique_ptr<WhompPoses> whomp;
    g3::Actor swingSpan{};
    std::array<g3::Actor, 3> vineSpans{};
    struct BatterySet {
        // Each of the two castle heights has an idle and recoil pose.
        std::array<g3::Actor, 3> idle{}, stand{};
        g3::Actor largeStand{}, largeBullet{};
        std::vector<g3::Actor> largeBarrel;
        g3::Actor barrel{}, bullet{}, rollingBullet{};
        std::array<g3::Actor, 2> segment{};
    };
    std::unique_ptr<BatterySet> battery;
    using CrowPoses = std::array<std::vector<g3::Actor>, 4>;
    std::unique_ptr<CrowPoses> crow;
    g3::Actor ring{};
    struct Castle {
        g3::Actor deck{};
        std::array<std::vector<g3::Actor>, std::size(Kuribo::frames)> kuribo;
        g3::Actor surface{}, pin{};
        std::array<g3::Actor, 11> bubbles{};
        std::vector<std::array<g3::Actor, 2>> ropes;
    };
    std::unique_ptr<Castle> castle;
    struct Volcano {
        std::array<std::array<std::array<g3::Actor, 10>, 3>, 2> bombs{};
        g3::Actor rock{};
    };
    std::unique_ptr<Volcano> volcano;
    struct Desert {
        g3::Actor head{}, body{};
        std::array<g3::Actor, 6> spiny{};
        std::array<g3::Actor, 5> stacks{};
        g3::Actor feet{}, boomerang{}, frame{}, frameHub{};
        std::array<g3::Actor, 8> thrower{}, fireBro{}, sledge{};
        g3::Actor hammer{};
        // Width in 16-pixel quads, including the two end caps.
        std::array<g3::Actor, 17> lifts{}, platforms{};
    };
    std::unique_ptr<Desert> desert;
    struct CloudModels {
        g3::Actor egg{};
        std::array<g3::Actor, 8> plant{}, emerge{}, cloud{}, idle{};
        std::array<g3::Actor, 16> throwing{};
        std::array<g3::Actor, 4> falling{};
    };
    std::unique_ptr<CloudModels> sky;
    std::array<g3::Actor, Stage::Door::opening> doorOpen{}, doorClose{};
    struct BossPoses {
        std::array<g3::Actor, 9> intro{};
        std::array<g3::Actor, 10> run{}, recover{};
        std::array<g3::Actor, 7> hurt{};
        std::array<g3::Actor, 8> guard{};
        std::array<g3::Actor, 6> defeat{};
        std::array<g3::Actor, 4> launch{};
        g3::Actor flight{};
        g3::Actor pose(const TowerBoss &) const;
    };
    struct Arena : BossPoses {
        std::array<g3::Actor, Stage::Door::opening> open{}, close{};
    };
    struct MaskedBoss : BossPoses {
        std::array<g3::Actor, 8> windup{};
        std::array<g3::Actor, 7> hold{}, toss{};
        g3::Actor pose(const TowerBoss &) const;
    };
    std::unique_ptr<Arena> arena;
    std::unique_ptr<MaskedBoss> maskedBoss;
    struct Bridge {
        std::array<g3::Actor, 3> button{};
        std::array<g3::Actor, 10> walk{};
        std::array<g3::Actor, 14> roar{};
        std::array<g3::Actor, 8> breathe{}, jump{}, defeat{}, rise{}, bones{};
        g3::Actor idle{}, flame{};
        g3::Actor pose(const CastleBoss &) const;
    };
    struct Dry {
        std::array<g3::Actor, 10> walk{};
        std::array<g3::Actor, 16> roar{};
        std::array<g3::Actor, 8> breathe{}, jump{}, defeat{}, toss{};
        std::array<g3::Actor, 5> pieces{};
        g3::Actor pose(const CastleBoss &) const;
    };
    std::unique_ptr<Dry> dry;
    g3::Actor triangleLift{}, rectangleLift{};
    std::unique_ptr<Bridge> bridge;
    struct Reunion {
        std::array<g3::Actor, 14> roar;
        std::array<std::vector<g3::Actor>, 7> junior;
        std::array<std::vector<g3::Actor>, 3> pot;
        std::array<std::vector<g3::Actor>, 12> peach;
        std::array<g3::Actor, 5> pieces;
    };
    std::unique_ptr<Reunion> reunion;
    struct Mummy {
        std::array<std::vector<g3::Actor>, 7> poses;
        std::array<unsigned, 4> defeatCounts{};
        g3::Actor rock{};
    };
    std::unique_ptr<Mummy> mummy;
    std::array<std::vector<g3::Actor>, std::size(Thunder::lengths)> thunderClips;
    g3::Actor castleKey{};
    std::array<std::vector<g3::Actor>, std::size(Course::PeteyArena::lengths)> peteyClips;
    std::array<std::vector<g3::Actor>, 5> skipperClips;
    struct TankModels {
        std::array<g3::Actor, 32> wheels;
        std::array<std::vector<g3::Actor>, 3> decks;
        std::array<std::vector<g3::Actor>, 8> pilot;
        std::array<g3::Actor, 16> bomb;
    };
    std::unique_ptr<TankModels> tankModels;
    std::array<g3::Actor, 8> springs{};
    std::vector<g3::Actor> pulsePoses;
    std::vector<std::uint16_t> pulseIndex;
    struct RoomPoses {
        const Course *room;
        std::vector<g3::Actor> poses;
        explicit RoomPoses(const Course *room) : room(room) {}
    };
    std::vector<RoomPoses> stoneSets, heightSets;
    struct SwingMeshes {
        g3::Actor hub{};
        std::array<g3::Actor, 8> rods{};
        std::array<g3::Actor, 4> caps{};
    };
    std::unique_ptr<SwingMeshes> swingMeshes;
    struct CloudMeshes {
        std::array<g3::Actor, CloudPlatform::maxSpans - 1> flat{};
        std::array<g3::Actor, 3> bent{};
    };
    std::unique_ptr<CloudMeshes> cloudMeshes;
    std::array<std::array<g3::Actor, 8>, 2> platforms{};
    std::array<g3::Actor, 30> flag[2];
    std::array<g3::Actor, 15> checkpoint{};
    std::array<g3::Actor, 8> walk{};
    using Pumpkins = std::array<std::array<g3::Actor, Pumpkin::frames>, 2>;
    std::unique_ptr<Pumpkins> pumpkin;
    std::array<std::vector<g3::Actor>, 4> broozer;
    std::array<g3::Actor, 6> boneWalk{};
    std::array<g3::Actor, 4> boneFall{};
    std::vector<g3::Actor> boneShake;
    std::array<g3::Actor, 23> koopa{};
    std::unique_ptr<std::array<g3::Actor, 12>> wings;
    std::unique_ptr<std::array<g3::Actor, 16>> flyingWalk;
    std::vector<g3::Actor> visible;
    void drawMushrooms(const Stage &, g3::Camera);
    void drawNets(const Stage &, g3::Camera);
    void drawMechanisms(const Stage &, g3::Camera);
    struct ScuttlePoses {
        std::array<std::vector<g3::Actor>, 2> clips;
        g3::Actor thread;
    };
    std::unique_ptr<ScuttlePoses> web;
    struct BombPoses {
        g3::Actor body, flight;
        std::array<std::vector<g3::Actor>, 3> parts;
    };
    std::unique_ptr<BombPoses> bombs;
    std::array<std::vector<g3::Actor>, 2> megaMushroom;
    std::vector<g3::Actor> ceilingWalk;
    g3::Actor ceilingShell{}, bridgeLeaf{};
    void drawCave(const Stage &, g3::Camera);
    void drawBobOmbs(const Stage &, g3::Camera);
    struct PathWigglerPoses {
        std::array<g3::Actor, 4> body;
        std::array<std::array<g3::Actor, 25>, 2> head;
    };
    std::unique_ptr<PathWigglerPoses> pathWiggler;
    struct WigglerPoses {
        std::array<std::array<std::vector<g3::Actor>, 3>, 5> parts;
    };
    std::unique_ptr<WigglerPoses> wiggler;
    void drawWigglers(const Stage &, g3::Camera);
    std::vector<g3::Actor> swimPoses;
    void drawScuttlebugs(const Stage &, g3::Camera);

public:
    Models(const Cartridge &cart, g3::ActorUpload &gpu, const Level &level, bool replayable = false,
           bool withShell = false);
    std::span<const g3::Actor> draw(const Stage &stage, g3::Camera camera);
};
} // namespace native
