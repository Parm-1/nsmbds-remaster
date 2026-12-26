#pragma once

#include <stdexcept>
#include <string>

#define CHECK(expr)                                                                                                    \
    do {                                                                                                               \
        if (!(expr))                                                                                                   \
            throw std::runtime_error(std::string(__FILE__) + " line " + std::to_string(__LINE__) + " failed " #expr);  \
    } while (false)

template <class Error, class F> void expectError(F f) {
    try {
        f();
    } catch (const Error &) {
        return;
    }
    throw std::runtime_error("expected exception");
}
