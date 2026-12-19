#include "options.h"

#include <limits>

const char* const kQuitAfterFramesEnv = "BOSON_QUIT_AFTER_FRAMES";

std::uint64_t parseFrameLimit(const char* value) {
    if (value == nullptr || *value == '\0') {
        return 0;
    }
    const std::uint64_t max = std::numeric_limits<std::uint64_t>::max();
    std::uint64_t result = 0;
    for (const char* c = value; *c != '\0'; ++c) {
        if (*c < '0' || *c > '9') {
            return 0;
        }
        const std::uint64_t digit = static_cast<std::uint64_t>(*c - '0');
        if (result > (max - digit) / 10) {
            return 0;  /* overflow */
        }
        result = result * 10 + digit;
    }
    return result;
}
