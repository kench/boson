// Keep assert() active in every build type.
#undef NDEBUG
#include "options.h"

#include <cassert>

int main() {
  assert(ParseFrameLimit(nullptr) == 0);
  assert(ParseFrameLimit("") == 0);
  assert(ParseFrameLimit("0") == 0);
  assert(ParseFrameLimit("1") == 1);
  assert(ParseFrameLimit("300") == 300);
  assert(ParseFrameLimit("18446744073709551615") == 18446744073709551615ULL);
  assert(ParseFrameLimit("18446744073709551616") == 0);
  assert(ParseFrameLimit("-5") == 0);
  assert(ParseFrameLimit(" 5") == 0);
  assert(ParseFrameLimit("5s") == 0);
  assert(ParseFrameLimit("abc") == 0);
  return 0;
}
