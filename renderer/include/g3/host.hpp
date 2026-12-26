#pragma once

namespace g3 {
class Geometry;
}

namespace g3 {

// Include the generated g3_ports.hpp before a host-compiled drawing unit.
class Capture {
    friend struct Port;
    inline static thread_local Geometry *active = nullptr;
    Geometry *previous;

public:
    explicit Capture(Geometry &target) : previous(active) {
        active = &target;
    }
    Capture(const Capture &) = delete;
    Capture &operator=(const Capture &) = delete;
    ~Capture() {
        active = previous;
    }
};

struct Port {
    unsigned address;
    void operator=(unsigned value) const;
};

} // namespace g3
