/* Keep assert() active in every build type. */
#undef NDEBUG
#include <cassert>
#include "options.h"

int main() {
    assert(parseFrameLimit(nullptr) == 0);
    assert(parseFrameLimit("") == 0);
    assert(parseFrameLimit("0") == 0);
    assert(parseFrameLimit("1") == 1);
    assert(parseFrameLimit("300") == 300);
    assert(parseFrameLimit("18446744073709551615") == 18446744073709551615ULL);
    assert(parseFrameLimit("18446744073709551616") == 0);
    assert(parseFrameLimit("-5") == 0);
    assert(parseFrameLimit(" 5") == 0);
    assert(parseFrameLimit("5s") == 0);
    assert(parseFrameLimit("abc") == 0);
    return 0;
}
