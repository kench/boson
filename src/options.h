#pragma once

#include <cstdint>

/* Name of the environment variable that makes Boson quit after a number of
   frames. Used by tests and CI so the app exits on its own. */
extern const char* const kQuitAfterFramesEnv;

/* Parses a frame limit. Returns 0 (no limit) unless value is a non-empty
   string of decimal digits that fits in 64 bits. */
std::uint64_t parseFrameLimit(const char* value);
