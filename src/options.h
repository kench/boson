#ifndef BOSON_SRC_OPTIONS_H_
#define BOSON_SRC_OPTIONS_H_

#include <cstdint>

// Name of the environment variable that makes Boson quit after a number of
// frames. Used by tests and CI so the app exits on its own.
inline constexpr char kQuitAfterFramesEnv[] = "BOSON_QUIT_AFTER_FRAMES";

// Parses a frame limit. Returns 0 (no limit) unless `value` is a non-empty
// string of decimal digits that fits in 64 bits.
std::uint64_t ParseFrameLimit(const char* value);

#endif  // BOSON_SRC_OPTIONS_H_
