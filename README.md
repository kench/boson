# boson

Project Boson is a lightweight overlay, schedule, and alerts app designed to run without a reliance on third-party intermediary.

# Roadmap

* Quality
    * ✅ Add code coverage [generation](https://github.com/gcovr/gcovr) and [reporting](https://github.com/marketplace/actions/code-coverage-summary).
    * ✅ Add unit tests
    * ✅ Add coding and contribution guidelines ([CONTRIBUTING.md](CONTRIBUTING.md)).
* Integration
    * ✅ Add Windows build target
    * ✅ Add dependency on SDL 3
    * ✅ Add [JSON parser](https://github.com/nlohmann/json)
    * ✅ Add [WebSocket client](https://machinezone.github.io/IXWebSocket/) (linked, not used yet)
    * ✅ Add Spout2 library (Windows; linked, not used yet)
    * Figure out HTTP requests ([WinINet](https://learn.microsoft.com/en-us/windows/win32/wininet/portal), [libcurl](https://curl.se/libcurl/))
* Functionality
    * Add URL handler for Windows, macOS, and Linux build targets.
    * Implement Twitch API redirect flow.
    * Add Twitch EventSub integration
* Milestone 1
    * Twitch authorization flow and WebSocket connection works

# Install dependencies

# macOS/Linux

## vcpkg

Follow the vcpkg setup guide.

```
cd vendor/vcpkg && ./bootstrap-vcpkg.sh
```


# Building

Set `VCPKG_ROOT` in `CMakeUserPresets.json` (or add your own preset that inherits `vcpkg`), then:

```
cmake --preset=default
cmake --build build
```

CI uses the `ci-linux`, `ci-steamrt`, `ci-macos` and `ci-windows` presets in `CMakePresets.json`. SDL3 comes from vcpkg only when the `vcpkg-sdl3` manifest feature is on (Linux and Windows); macOS uses `SDL3.framework` and the Steam Runtime uses its own SDL3.

# Running tests

```
ctest --test-dir build -C Release --output-on-failure
```

The `boson` test runs the app with `BOSON_QUIT_AFTER_FRAMES=60` so it exits on its own. Configure with `-DBOSON_COVERAGE=ON` (GCC/Clang) for coverage data.

# Executing

```
./build/boson
```

# macOS build instructions

Ensure [Finch](https://runfinch.com) is installed first.

```
finch run --volume $PWD:/data --workdir /data \
    registry.gitlab.steamos.cloud/steamrt/steamrt4/sdk \
    sudo apt install -y nlohmann-json3-dev
finch run --volume $PWD:/data --workdir /data \
    registry.gitlab.steamos.cloud/steamrt/steamrt4/sdk \
    cmake -B build
finch run --volume $PWD:/data --workdir /data \
    registry.gitlab.steamos.cloud/steamrt/steamrt4/sdk \
    cmake --build build
````

# Attribution

The placeholder [application icon](https://icons.getbootstrap.com/icons/broadcast-pin/) is from Bootstrap under the MIT License.