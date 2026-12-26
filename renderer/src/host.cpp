#include "g3/host.hpp"
#include "g3/geometry.hpp"
#include <stdexcept>

void g3::Port::operator=(unsigned value) const {
    if (!Capture::active) {
        throw std::logic_error("G3 register write outside capture");
    }
    Capture::active->write(address, value);
}
