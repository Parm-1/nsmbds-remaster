// SPDX-License-Identifier: GPL-3.0-or-later
#include "selector.hpp"
#include "gates.hpp"
#include <span>
#include <stdexcept>
#include <string_view>

namespace native {
namespace {
struct Node {
    std::uint8_t slot, kind;
};
constexpr Node nodes[8][12] = {
#include "selector.inc"
};

struct RouteStop {
    std::uint8_t slot, kind, x, y;
};
struct RouteLink {
    std::uint8_t a, b, path, forward, back, gate;
};
struct RouteReveal {
    unsigned slot;
    std::uint32_t normal, secret;
};
struct RouteMap {
    std::span<const RouteStop> stops;
    std::span<const RouteLink> links;
    std::span<const RouteReveal> reveals;
    std::uint32_t entry;
};
#include "routes.inc"

unsigned gateIndex(Address a) {
    for (unsigned i = 0; i < std::size(gates); ++i) {
        if (gates[i].world == a.world && gates[i].target == a.course) {
            return i;
        }
    }
    return std::size(gates);
}

Node at(unsigned world, unsigned cursor) {
    // Available only after a direct start. World 6 has no mapped cannon.
    if (world == 6 && cursor == 11) {
        return {12, 16};
    }
    return nodes[world - 1][cursor];
}
} // namespace

bool CourseSelector::open(Address a) const {
    if (a.world - 1 >= available.size() || a.course - 1 >= 12) {
        return false;
    }
    if (available[a.world - 1] & (1u << (a.course - 1))) {
        return true;
    }
    // A purchase can take effect while this selector remains open.
    auto i = gateIndex(a);
    return i < std::size(gates) && (progress.paidPaths & (1u << i));
}

unsigned CourseSelector::price(Address a) const {
    auto i = gateIndex(a);
    if (i == std::size(gates) || !available[a.world - 1] || open(a)) {
        return 0;
    }
    const auto &gate = gates[i];
    if (gate.source) {
        auto flags = progress.courses[(gate.world - 1) * 12 + gate.source - 1];
        unsigned exits = (gate.exits & 1 ? CourseProgress::normal : 0) | (gate.exits & 2 ? CourseProgress::secret : 0);
        if (!(flags & exits)) {
            return 0;
        }
    }
    return gate.cost;
}

CourseProgress CourseSelector::purchase(const CourseProgress &buyer) const {
    if (&buyer != &progress || !price() || !affordable()) {
        throw std::logic_error("Star Coin path unavailable");
    }
    auto result = buyer;
    result.paidPaths |= 1u << gateIndex(selected());
    return result;
}

void CourseSelector::unlock(Address a) {
    if (!Address::areaCount(a.world, a.course)) {
        throw std::logic_error("Invalid course selection");
    }
    available[a.world - 1] |= 1u << (a.course - 1);
}

unsigned CourseSelector::find(unsigned slot) const {
    for (unsigned i = 0; i < 12; ++i) {
        if (at(world, i).slot == slot) {
            return i;
        }
    }
    throw std::logic_error("Missing course in map order");
}

CourseSelector::CourseSelector(const CourseProgress &state, Address current, bool cleared)
    : progress(state), world(current.world), cursor(0) {
    unlock({1, 1, 1});
    unlock(current);
    unlock(state.next);
    for (unsigned i = 0; i < std::size(gates); ++i) {
        if (state.paidPaths & (1u << i)) {
            unlock({gates[i].world, gates[i].target, 1});
            if (!gates[i].source) {
                unlock({gates[i].world, 1, 1});
            }
        }
    }
    for (unsigned i = 0; i < state.courses.size(); ++i) {
        unsigned flags = state.courses[i];
        if (!flags) {
            continue;
        }
        Address a{i / 12 + 1, i % 12 + 1, 1};
        unlock(a);
        for (bool secret : {false, true}) {
            if (flags & (secret ? CourseProgress::secret : CourseProgress::normal)) {
                if (auto dest = mapDestination(a, secret)) {
                    unlock(*dest);
                }
            }
        }
        // A save retains only the latest destination. Recover earlier
        // cannon landings without loading their rooms. The cartridge
        // tests check these destinations against all six WCannon actors.
        constexpr unsigned landing[]{5, 5, 6, 7, 8, 8};
        if (a.world <= std::size(landing)) {
            for (unsigned j = 0; j < 12; ++j) {
                auto node = at(a.world, j);
                if (node.slot == a.course && node.kind == 16) {
                    unlock({landing[a.world - 1], 1, 1});
                }
            }
        }
    }
    if (cleared) {
        world = state.next.world;
    }
    cursor = find(cleared ? state.next.course : current.course);
}

Address CourseSelector::selected() const {
    // Slot zero denotes a waypoint. Enter can use a pipe here, but
    // cannot load a course until the cursor reaches a playable slot.
    if (inMap()) {
        return {world, routes[world - 1].stops[stop].slot, 1};
    }
    return {world, at(world, cursor).slot, 1};
}

bool CourseSelector::toggleMap() {
    if (inMap()) {
        stop = -1;
        return true;
    }
    const auto &map = routes[world - 1];
    auto slot = selected().course;
    for (unsigned i = 0; i < map.stops.size(); ++i) {
        if (map.stops[i].slot == slot) {
            stop = int(i);
            paths = map.entry;
            for (auto reveal : map.reveals) {
                unsigned flags = progress.courses[(world - 1) * 12 + reveal.slot - 1];
                if (flags & CourseProgress::normal) {
                    paths |= reveal.normal;
                }
                if (flags & CourseProgress::secret) {
                    paths |= reveal.secret;
                }
            }
            return true;
        }
    }
    // The spare World 6 cannon has no playable node.
    return false;
}

bool CourseSelector::pathOpen(unsigned path, unsigned gate) const {
    if (!gate) {
        return (paths & (1u << path)) != 0;
    }
    auto i = gateIndex({world, gate, 1});
    return i < std::size(gates) && (progress.paidPaths & (1u << i));
}

int CourseSelector::destination(Direction key) const {
    if (!inMap()) {
        return -1;
    }
    const auto &map = routes[world - 1];
    for (auto link : map.links) {
        int next;
        if (stop == link.a && link.forward == unsigned(key)) {
            next = link.b;
        } else if (stop == link.b && link.back == unsigned(key)) {
            next = link.a;
        } else {
            continue;
        }

        if (price()) {
            // An unpaid board can only return to the approach junction.
            return link.gate == selected().course ? next : -1;
        }
        // Stop on the board to offer a purchase. Never cross a closed
        // board in reverse, including after a direct course start.
        Address target{world, map.stops[next].slot, 1};
        if (!pathOpen(link.path, link.gate)) {
            if (link.gate && target.course == link.gate && price(target)) {
                return next;
            }
            return -1;
        }
        if (target.course && !open(target)) {
            return -1;
        }
        return next;
    }
    return -1;
}

bool CourseSelector::navigate(Direction key) {
    if (!inMap()) {
        switch (key) {
            case Direction::Left:
                return move(-1);
            case Direction::Right:
                return move(1);
            case Direction::Up:
                return changeWorld(-1);
            case Direction::Down:
                return changeWorld(1);
            case Direction::Pipe:
                return false;
        }
    }
    auto dest = destination(key);
    if (dest < 0) {
        return false;
    }
    stop = dest;
    if (auto slot = selected().course) {
        cursor = find(slot);
    }
    return true;
}

bool CourseSelector::move(int direction) {
    if (inMap()) {
        return false;
    }
    auto previous = cursor;
    do {
        cursor = (cursor + (direction < 0 ? 11 : 1)) % 12;
    } while (!open(selected()) && !price());
    return cursor != previous;
}

bool CourseSelector::changeWorld(int direction) {
    if (inMap()) {
        return false;
    }
    auto previous = world;
    do {
        world = (world - 1 + (direction < 0 ? 7 : 1)) % 8 + 1;
    } while (!available[world - 1]);
    if (world == previous) {
        return false;
    }
    cursor = 11;
    move(1);
    return true;
}

namespace {
using Color = std::uint32_t;
constexpr Color ink = 0x102442, navy = 0x183860, white = 0xfffcef, gold = 0xffd342, orange = 0xe98720;

// Five columns, low bit at the top. Drawn at integral LCD coordinates.
constexpr std::uint8_t letters[][5] = {
    {62, 65, 65, 65, 62}, {0, 66, 127, 64, 0},   {98, 81, 73, 73, 70}, {34, 65, 73, 73, 54},  {24, 20, 18, 127, 16},
    {39, 69, 69, 69, 57}, {62, 73, 73, 73, 50},  {1, 113, 9, 5, 3},    {54, 73, 73, 73, 54},  {38, 73, 73, 73, 62},
    {126, 9, 9, 9, 126},  {127, 73, 73, 73, 54}, {62, 65, 65, 65, 34}, {127, 65, 65, 34, 28}, {127, 73, 73, 73, 65},
    {127, 9, 9, 9, 1},    {62, 65, 73, 73, 122}, {127, 8, 8, 8, 127},  {0, 65, 127, 65, 0},   {32, 64, 65, 63, 1},
    {127, 8, 20, 34, 65}, {127, 64, 64, 64, 64}, {127, 2, 12, 2, 127}, {127, 4, 8, 16, 127},  {62, 65, 65, 65, 62},
    {127, 9, 9, 9, 6},    {62, 65, 81, 33, 94},  {127, 9, 25, 41, 70}, {38, 73, 73, 73, 50},  {1, 1, 127, 1, 1},
    {63, 64, 64, 64, 63}, {31, 32, 64, 32, 31},  {63, 64, 56, 64, 63}, {99, 20, 8, 20, 99},   {3, 4, 120, 4, 3},
    {97, 81, 73, 69, 67}, {8, 8, 8, 8, 8},       {2, 1, 81, 9, 6},     {0, 0, 0, 0, 0}};

struct Canvas {
    CourseSelector::Screen &pixels;
    void bar(int x, int y, int w, int h, Color c) {
        auto left = std::max(0, x), right = std::min(256, x + w);
        if (left >= right) {
            return;
        }
        for (int row = std::max(0, y); row < std::min(192, y + h); ++row) {
            std::fill(pixels.begin() + row * 256 + left, pixels.begin() + row * 256 + right, 0xff000000u | c);
        }
    }
    void panel(int x, int y, int w, int h, Color c) {
        bar(x + 2, y, w - 4, h, c);
        bar(x + 1, y + 1, w - 2, h - 2, c);
        bar(x, y + 2, w, h - 4, c);
    }
    void text(int x, int y, std::string_view str, Color c, int scale = 1) {
        for (char ch : str) {
            auto &glyph = letters[ch >= 'A' && ch <= 'Z'   ? ch - 'A' + 10
                                  : ch >= '0' && ch <= '9' ? ch - '0'
                                  : ch == '-'              ? 36
                                  : ch == '?'              ? 37
                                                           : 38];
            for (int col = 0; col < 5; col++) {
                for (int row = 0; row < 7; row++) {
                    if (glyph[col] & (1 << row)) {
                        bar(x + col * scale, y + row * scale, scale, scale, c);
                    }
                }
            }
            x += 6 * scale;
        }
    }
    void number(int x, int y, unsigned n, Color c, int scale = 1) {
        char digit = char('0' + n % 10);
        text(x, y, {&digit, 1}, c, scale);
    }
    void medal(int x, int y, bool won) {
        panel(x + 1, y, 11, 15, ink);
        panel(x, y + 1, 13, 13, ink);
        panel(x + 1, y + 1, 11, 12, won ? orange : 0x456080);
        panel(x + 1, y + 1, 11, 10, won ? gold : navy);
        if (won) {
            bar(x + 3, y + 2, 4, 1, white);
            bar(x + 2, y + 3, 1, 3, white);
            bar(x + 6, y + 4, 1, 5, 0xab551d);
            bar(x + 4, y + 6, 5, 1, 0xab551d);
            bar(x + 5, y + 5, 3, 3, 0xab551d);
        }
    }
    void sky(unsigned world) {
        constexpr Color themes[]{0x48bff8, 0xffad5b, 0x36d2d2, 0x47caa0, 0x9ac7f3, 0xff8c78, 0xa194ec, 0xbe586f};
        bar(0, 0, 256, 192, themes[world - 1]);
        for (int x : {-13, 34, 107, 191, 225}) {
            int y = 32 + (x + 16) % 39;
            panel(x, y, 47, 8, 0xc0eafa);
            panel(x + 9, y - 6, 27, 13, white);
            panel(x + 16, y - 11, 13, 12, white);
            panel(x + 2, y - 1, 42, 6, white);
        }
        for (int x = 0; x < 256; x++) {
            int d = (x + 22) % 81 - 40;
            int a = 85 + d * d / 40;
            int b = 106 + ((x + 13) % 45 - 22) * ((x + 13) % 45 - 22) / 25;
            bar(x, a, 1, 55, 0x8be3be);
            bar(x, b, 1, 45, 0x39b796);
        }
        bar(0, 0, 256, 27, ink);
        bar(0, 26, 256, 2, 0x38749b);
        text(10, 6, "WORLD", white, 2);
        number(80, 6, world, gold, 2);
        bar(0, 156, 256, 36, ink);
        bar(0, 164, 256, 1, 0x375474);
    }

    static char label(unsigned kind) {
        return kind < 9                   ? char('0' + kind)
               : kind < 12                ? char('A' + kind - 9)
               : kind == 12               ? 'G'
               : kind == 16               ? 'W'
               : kind == 13 || kind == 21 ? 'T'
                                          : 'C';
    }
    void road(const RouteStop &a, const RouteStop &b, const RouteLink &link, bool enabled, bool board) {
        // Draw the first and last segments along the DS exit directions.
        // The last two World 8 buildings both use Down, so the road bends
        // around below them. Pipe jumps have no visible surface segment.
        for (int pass = 0; pass < (enabled || board ? 2 : 1); ++pass) {
            auto segment = [&](int x, int y, int u, int v) {
                int w = std::abs(x - u), h = std::abs(y - v);
                x = std::min(x, u);
                y = std::min(y, v);
                if (!enabled && !board) {
                    for (int i = 0; i <= w + h; i += 5) {
                        bar(x + (w ? i : 0) - 1, y + (h ? i : 0) - 1, 3, 3, 0x53849a);
                    }
                } else {
                    int r = pass ? 1 : 2;
                    bar(x - r, y - r, w + 2 * r + 1, h + 2 * r + 1, pass ? (board ? orange : white) : ink);
                }
            };
            if (link.forward == 0 && link.back == 0) {
                segment(a.x, a.y, a.x, 100);
                segment(a.x, 100, b.x, 100);
                segment(b.x, 100, b.x, b.y);
            } else if (a.x == b.x || a.y == b.y) {
                segment(a.x, a.y, b.x, b.y);
            } else {
                int x = link.forward & 1 ? b.x : a.x;
                int y = link.forward & 1 ? a.y : b.y;
                segment(a.x, a.y, x, y);
                segment(x, y, b.x, b.y);
            }
        }
    }
    void marker(RouteStop node, bool enabled, bool board, bool chosen, unsigned flags) {
        int x = node.x, y = node.y;
        Color fill = chosen ? gold : board ? orange : !enabled ? 0x40658a : flags ? 0x35b283 : white;
        if (chosen) {
            panel(x - 9, y - 9, 19, 19, white);
            for (int i = 0; i < 5; ++i) {
                bar(x - 5 + i, y - 16 + i, 11 - 2 * i, 1, ink);
                if (i < 4) {
                    bar(x - 4 + i, y - 16 + i, 9 - 2 * i, 1, gold);
                }
            }
        }
        if (node.slot) {
            panel(x - 7, y - 7, 15, 16, ink);
            panel(x - 6, y - 6, 13, 13, fill);
            char ch = label(node.kind);
            text(x - 2, y - 3, {&ch, 1}, chosen || board || (!flags && enabled) ? ink : enabled ? white : 0x99bbd7);
            if (flags & CourseProgress::secret) {
                bar(x + 3, y - 8, 1, 6, ink);
                bar(x + 4, y - 8, 4, 3, 0xf94356);
            }
            if (board) {
                bar(x + 2, y + 4, 5, 4, ink);
                bar(x + 3, y + 4, 3, 3, gold);
            }
        } else if (node.kind == 15) {
            panel(x - 5, y - 4, 11, 11, ink);
            bar(x - 4, y, 9, 6, chosen ? gold : 0x2cb268);
            bar(x - 7, y - 6, 15, 7, ink);
            bar(x - 6, y - 5, 13, 5, chosen ? gold : 0x4fe898);
            bar(x - 4, y - 5, 2, 5, white);
        } else {
            panel(x - 4, y - 4, 9, 9, ink);
            panel(x - 3, y - 3, 7, 7, chosen ? gold : node.kind == 20 ? white : 0xff9278);
        }
    }
    void arrow(int x, int y, CourseSelector::Direction d, bool active) {
        auto color = active ? gold : 0x456080;
        using D = CourseSelector::Direction;
        for (int i = 0; i < 5; i++) {
            if (d == D::Left || d == D::Right) {
                bar(x + (d == D::Right ? i : -i), y - 4 + i, 1, 9 - 2 * i, color);
            } else {
                bar(x - 4 + i, y + (d == D::Down ? i : -i), 9 - 2 * i, 1, color);
            }
        }
    }
    void tile(int x, int y, unsigned kind, bool enabled, bool chosen, unsigned flags, unsigned cost) {
        Color edge = chosen ? 0xb35818 : ink;
        Color fill = chosen ? gold : cost ? 0xffac55 : !enabled ? 0x40658a : flags ? 0x35b283 : 0xf1faff;
        if (chosen) {
            y -= 2;
        }
        panel(x - 1, y + 1, 36, 34, ink);
        panel(x, y, 34, 33, edge);
        panel(x + 1, y + 1, 32, 29, fill);
        bar(x + 4, y + 1, 26, 2, chosen || cost ? white : !enabled ? 0x7196b2 : flags ? 0x85edb8 : white);
        if (cost) {
            medal(x + 5, y + 8, true);
            number(x + 20, y + 8, cost, ink, 2);
            return;
        }
        if (!enabled) {
            panel(x + 12, y + 8, 10, 11, 0xa8c8dd);
            panel(x + 14, y + 10, 6, 8, fill);
            panel(x + 10, y + 14, 14, 10, 0xa8c8dd);
            bar(x + 16, y + 17, 2, 4, navy);
            return;
        }
        char ch = label(kind);
        text(x + 12, y + 6, {&ch, 1}, chosen || !flags ? ink : white, 2);
        if (kind != 16) {
            for (unsigned i = 0; i < 3; ++i) {
                int dx = x + 7 + i * 8;
                bar(dx, y + 23, 5, 4, ink);
                bar(dx + 1, y + 22, 3, 6, ink);
                if (flags & (1 << i)) {
                    bar(dx + 1, y + 23, 3, 4, chosen ? white : gold);
                }
            }
        }
        if (flags & CourseProgress::secret) {
            bar(x + 26, y + 6, 1, 8, ink);
            bar(x + 27, y + 6, 5, 4, 0xf94356);
        }
    }
};

std::string_view name(unsigned kind) {
    constexpr std::string_view names[]{"",  "1", "2", "3",     "4",     "5",      "6", "7",     "8",
                                       "A", "B", "C", "GHOST", "TOWER", "CASTLE", "",  "CANNON"};
    return kind == 21 ? "TOWER 2" : kind == 22 ? "CASTLE 2" : kind < std::size(names) ? names[kind] : "?";
}
} // namespace

void CourseSelector::paint(Screen &screen, bool confirm, bool failed) const {
    Canvas c{screen};
    c.sky(world);
    unsigned total = progress.earned();
    unsigned balance = progress.balance();
    if (total != balance) {
        c.text(108, 10, "LEFT", white);
        for (unsigned i = 0, div = 100; i < 3; ++i, div /= 10) {
            c.number(141 + i * 12, 6, balance / div, gold, 2);
        }
    } else {
        for (unsigned i = 0; i < 8; ++i) {
            c.panel(108 + i * 10, 9, 7, 9, world == i + 1 ? gold : available[i] ? white : 0x335471);
        }
    }
    unsigned cost = price();
    c.medal(195, 6, true);
    for (unsigned i = 0, div = 100; i < 3; ++i, div /= 10) {
        c.number(214 + i * 12, 6, total / div, white, 2);
    }
    const auto &map = routes[world - 1];
    bool waypoint = inMap() && !selected().course;
    bool pipe = waypoint && map.stops[stop].kind == 15;
    if (inMap()) {
        for (auto link : map.links) {
            // The two pipe mouths connect underground.
            if (link.forward == unsigned(Direction::Pipe)) {
                continue;
            }
            c.road(map.stops[link.a], map.stops[link.b], link, pathOpen(link.path, link.gate),
                   link.gate && price({world, link.gate, 1}));
        }
        for (unsigned i = 0; i < map.stops.size(); ++i) {
            const auto &node = map.stops[i];
            Address a{world, node.slot, 1};
            unsigned flags = node.slot ? progress.courses[(world - 1) * 12 + node.slot - 1] : 0;
            c.marker(node, open(a), price(a) != 0, int(i) == stop, flags);
        }
    } else {
        auto visible = [&](unsigned i) {
            auto a = at(world, i);
            return a.slot && (world != 6 || i != 11 || open({6, 12, 1}));
        };
        unsigned count = 0;
        while (count < 12 && visible(count)) {
            ++count;
        }
        for (unsigned i = 0; i < count; ++i) {
            auto node = at(world, i);
            unsigned flags = progress.courses[(world - 1) * 12 + node.slot - 1];
            int offset = i < 6 ? 0 : 20 * (12 - int(count));
            c.tile(11 + offset + (i % 6) * 40, 38 + (i / 6) * 40, node.kind, open({world, node.slot, 1}), cursor == i,
                   flags, price({world, node.slot, 1}));
        }
    }
    c.panel(6, 119, 244, 44, ink);
    c.panel(8, 121, 240, 40, navy);
    auto node = at(world, cursor);
    unsigned flags = progress.courses[(world - 1) * 12 + node.slot - 1];
    if (waypoint) {
        c.text(16, 126, pipe ? "MAP PIPE" : "JUNCTION", white, 2);
        c.text(16, 147, pipe ? "ENTER TO USE PIPE" : "FOLLOW THE LIT ARROWS", 0x91edcc);
    } else if (failed) {
        c.text(16, 126, "SAVE FAILED", gold, 2);
        c.text(16, 147, "NO CHARGE - ENTER TO RETRY", white);
    } else if (confirm && cost) {
        c.text(16, 126, "SPEND", gold, 2);
        c.number(88, 126, cost, gold, 2);
        c.text(112, 126, "STAR COINS?", gold, 2);
        c.text(16, 147, "OPEN PATH TO", white);
        c.number(94, 147, world, white);
        c.text(100, 147, "-", white);
        c.text(106, 147, name(node.kind), white);
    } else if (confirm) {
        c.text(16, 126, "LEAVE COURSE?", gold, 2);
        c.text(16, 147, "UNSAVED PICKUPS WILL BE LOST", white);
    } else {
        c.number(16, 127, world, white, 2);
        c.text(28, 127, "-", white, 2);
        c.text(40, 127, name(node.kind), white, 2);
        if (cost) {
            c.text(16, 148, affordable() ? "OPEN FOR" : "NEED", gold);
            c.number(70, 148, cost, gold);
            c.text(82, 148, "STAR COINS", gold);
            c.text(175, 127, "BALANCE", white);
            for (unsigned i = 0, div = 100; i < 3; ++i, div /= 10) {
                c.number(178 + i * 12, 139, balance / div, gold, 2);
            }
        } else {
            bool normal = flags & CourseProgress::normal, secret = flags & CourseProgress::secret;
            c.text(16, 148,
                   normal && secret ? "BOTH EXITS"
                   : secret         ? "SECRET EXIT"
                   : normal         ? "CLEARED"
                                    : "OPEN",
                   0x91edcc);
            if (node.kind != 16) {
                for (unsigned i = 0; i < 3; ++i) {
                    c.medal(175 + i * 21, 133, flags & (1 << i));
                }
            }
        }
    }
    if (!confirm) {
        if (inMap()) {
            unsigned i = 0;
            for (auto d : {Direction::Left, Direction::Down, Direction::Up, Direction::Right}) {
                c.arrow(11 + 14 * i++, 178, d, destination(d) >= 0);
            }
        } else {
            c.arrow(9, 178, Direction::Left, true);
            c.arrow(13, 178, Direction::Right, true);
            c.text(19, 175, "LVL", white);
            c.arrow(42, 177, Direction::Up, true);
            c.arrow(42, 180, Direction::Down, true);
            c.text(48, 175, "WLD", white);
        }
        if (world != 6 || selected().course != 12) {
            c.panel(67, 171, 23, 15, 0x96c7e6);
            c.text(70, 175, "TAB", ink);
            c.text(94, 175, inMap() ? "LIST" : "MAP", white);
        }
    }
    if ((!waypoint || pipe) && (!cost || affordable())) {
        c.panel(122, 171, 37, 15, gold);
        c.text(126, 175, "ENTER", ink);
        c.text(164, 175, pipe ? "WARP" : failed ? "RETRY" : cost ? (confirm ? "YES" : "OPEN") : "PLAY", white);
    }
    c.panel(198, 171, 24, 15, 0x96c7e6);
    c.text(201, 175, "ESC", ink);
    c.text(226, 175, "BACK", white);
}
} // namespace native
