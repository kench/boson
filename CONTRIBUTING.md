# Contributing to Boson

## Code style

Boson follows the [Google C++ Style Guide](https://google.github.io/styleguide/cppguide.html),
which targets **C++20**. CMake requires C++20 on every compiler.

Formatting is enforced by `clang-format` with the repository's `.clang-format`
(`BasedOnStyle: Google`). CI checks every pull request with **clang-format
23.1.8**; other versions (including Apple's) can format slightly differently,
so use that one:

```
pip install clang-format==23.1.8
clang-format -i src/*.cc src/*.h test/*.cc
```

### Project rules on top of the guide

- **File names** use dashes (`main-sdl.cc`), which the guide allows as a
  project convention. Use `.cc` and `.h`.
- **Header guards** are `#define` guards named after the path from the
  repository root: `src/options.h` uses `BOSON_SRC_OPTIONS_H_`.
- **SDL callback names** (`SDL_AppInit`, `SDL_AppIterate`, `SDL_AppEvent`,
  `SDL_AppQuit`) are defined by SDL and keep their names.
- **No exceptions** in project code, as the guide says. Third-party code that
  throws must be called in its non-throwing form. For nlohmann/json, parse
  with `json::parse(text, nullptr, /*allow_exceptions=*/false)`, check
  `is_discarded()`, and use `contains()`/`find()` instead of `at()`. This
  matters most for data from the network.
- **Abseil is not a dependency yet.** Until it is, report errors with return
  values (`bool`, `std::optional`, or a small result type) instead of
  `absl::Status`. This will be revisited for the Twitch/HTTP work.
- **C++20 features the guide restricts**: don't use modules or
  `std::views`/range pipelines; use coroutines only through an approved
  library; use concepts sparingly.
- **File-local code** goes in an anonymous namespace. Globals must be
  trivially destructible (prefer `constexpr`).

## Tests

Tests are plain executables that use `assert`. Start each test file with
`#undef NDEBUG` before `#include <cassert>` so the asserts run in every build
type. Register tests inside `if(BUILD_TESTING)` in `CMakeLists.txt` and call
`boson_enable_coverage(<target>)` for new targets.

Put logic in plain functions that a unit test can call, rather than inside the
SDL callbacks. The Linux CI job fails if line coverage drops below 60%.

```
ctest --test-dir build -C Release --output-on-failure
```

## Commits and pull requests

- Use [Conventional Commits](https://www.conventionalcommits.org/) with an
  optional platform scope: `feat(windows): …`, `fix: …`, `ci: …`,
  `build(flatpak): …`.
- Work on a branch and open a pull request. CI builds and tests Linux, macOS,
  Windows, the Steam Runtime and the Flatpak on every pull request.
- Keep formatting-only changes in their own commit and add its hash to
  `.git-blame-ignore-revs`.
