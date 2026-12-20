cmake_minimum_required(VERSION 3.31)

if (APPLE)
  set(CMAKE_OSX_ARCHITECTURES "arm64")
  set(VCPKG_OSX_ARCHITECTURES "arm64")
endif()

project(Boson VERSION 0.0.1 LANGUAGES CXX)
if (APPLE)
  # The Syphon sender is Objective-C++ (src/syphon-sender.mm). It takes the
  # C++ standard from CMAKE_CXX_STANDARD.
  enable_language(OBJCXX)
endif()

# Google C++ style targets C++20 (see CONTRIBUTING.md). Without this, MSVC
# builds as C++14 while GCC and Clang default to C++17.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(nlohmann_json 3.11.3 REQUIRED)
find_package(Threads REQUIRED)
find_package(ixwebsocket CONFIG REQUIRED)
# Twitch needs wss:// and https://, and IXWebSocket builds without TLS unless
# asked. Fail at configure time rather than at the first connection.
get_target_property(BOSON_IXWEBSOCKET_DEFINITIONS ixwebsocket::ixwebsocket
  INTERFACE_COMPILE_DEFINITIONS)
if(NOT BOSON_IXWEBSOCKET_DEFINITIONS MATCHES "IXWEBSOCKET_USE_TLS")
  message(FATAL_ERROR "IXWebSocket was built without TLS support.")
endif()
if(WIN32)
  # vcpkg's static mbedTLS (IXWebSocket's TLS backend on Windows) calls
  # BCryptGenRandom, but the package doesn't link bcrypt for its users.
  target_link_libraries(ixwebsocket::ixwebsocket INTERFACE bcrypt)
endif()
find_package(SDL3 3.4.4 REQUIRED)
find_package(SDL3_ttf 3.2.2 REQUIRED)
find_package(OpenXR CONFIG REQUIRED)

if(WIN32)
find_package(Spout2 CONFIG REQUIRED)
endif()

# Boson doesn't use C++20 modules (CONTRIBUTING.md), so CMake needn't scan
# for them. Scanning also adds GCC-only flags to compile_commands.json that
# clang-tidy rejects.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

include(CTest)

option(BOSON_COVERAGE "Instrument Boson and its tests for coverage (GCC/Clang)" OFF)

# Adds coverage instrumentation to a target when BOSON_COVERAGE is on.
# Compiler warnings for Boson's own code (dependencies are built separately,
# and their headers are included as system headers, so they're unaffected).
# CI makes them errors; local builds only warn, so a newer compiler with new
# warnings doesn't stop a build.
option(BOSON_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
if(MSVC)
  add_compile_options(/W4)
  if(BOSON_WARNINGS_AS_ERRORS)
    add_compile_options(/WX)
  endif()
  # std::getenv is standard C++; MSVC's "may be unsafe" warning (C4996)
  # suggests a non-portable replacement.
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
  if(BOSON_WARNINGS_AS_ERRORS)
    add_compile_options(-Werror)
  endif()
endif()

function(boson_enable_coverage target)
  if(BOSON_COVERAGE)
    target_compile_options(${target} PRIVATE --coverage)
    target_link_options(${target} PRIVATE --coverage)
  endif()
endfunction()

# Reverse-DNS app ID: SDL app metadata and the macOS bundle identifier. The
# Linux .desktop file and Flatpak manifest spell it out too.
set(BOSON_APP_ID "tv.kenley.boson.Boson")

# Boson's own Twitch application. It's a public client (no secret), so the ID
# isn't confidential; every build, CI's included, can sign in.
set(BOSON_TWITCH_CLIENT_ID "qr8nqqncm1tslw2zjab53wxva6fpvs" CACHE STRING
  "Client ID of Boson's Twitch application (a public client). Empty turns Twitch sign-in off.")

# Code shared by the app and its tests. Keep SDL out of it so tests can link it
# without a window.
add_library(boson_core STATIC
  src/alert-queue.cc
  src/options.cc
  src/resources.cc
  src/screen-layout.cc
  src/settings.cc
  src/theme.cc
  src/twitch/auth.cc
  src/twitch/auth-worker.cc
  src/twitch/authenticator.cc
  src/twitch/eventsub.cc
  src/twitch/eventsub-worker.cc
  src/twitch/ix-http-client.cc
  src/twitch/status.cc
  src/twitch/token-store.cc
)
target_include_directories(boson_core PUBLIC src)
target_link_libraries(boson_core PUBLIC
  nlohmann_json::nlohmann_json
  ixwebsocket::ixwebsocket
  Threads::Threads
)
boson_enable_coverage(boson_core)

set(BOSON_SOURCES src/main.cc src/main-sdl.cc src/overlay.cc)

# Fonts the app loads at run time (see src/resources.h for where it looks).
set(BOSON_FONT_FILES
  resources/shared/fonts/source-sans/SourceSans3-Regular.ttf
  resources/shared/fonts/source-sans/SourceSans3-Semibold.ttf
  resources/shared/fonts/source-sans/LICENSE.md
)

if (APPLE)
  set(APP_SOURCES ${BOSON_SOURCES})
  set(APP_RESOURCES resources/macos/Boson.icns)
  add_executable(Boson MACOSX_BUNDLE
    ${APP_SOURCES}
    ${APP_RESOURCES}
    ${BOSON_FONT_FILES}
  )
  set_source_files_properties(${BOSON_FONT_FILES} PROPERTIES
    MACOSX_PACKAGE_LOCATION Resources/fonts/source-sans
  )
  set_target_properties(Boson PROPERTIES
    MACOSX_BUNDLE_TRUE ON
    MACOSX_BUNDLE_INFO_PLIST "resources/macos/Info.plist"
    RESOURCE "${APP_RESOURCES}"
    # Xcode checks that Info.plist's CFBundleIdentifier matches this.
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${BOSON_APP_ID}"
  )
  set(MACOSX_BUNDLE_BUNDLE_NAME "Boson")
  set(MACOSX_BUNDLE_GUI_IDENTIFIER "${BOSON_APP_ID}")
  set(MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}")
  set(MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
  set(MACOSX_BUNDLE_LONG_VERSION_STRING "Boson ${PROJECT_VERSION}")
  set(MACOSX_BUNDLE_COPYRIGHT "Copyright © 2026 Kenley Cheung")
  set(MACOSX_BUNDLE_ICON_FILE "Boson.icns")

  target_link_libraries(Boson PRIVATE boson_core)
  target_link_libraries(Boson PRIVATE OpenXR::headers OpenXR::openxr_loader)

  find_library(SDL3_FRAMEWORK
    NAMES SDL3
    PATHS "~/Library/Frameworks"
    # Not a Homebrew SDL3 from /opt/homebrew, which isn't a framework.
    NO_DEFAULT_PATH
  )

  if(NOT SDL3_FRAMEWORK)
    message(FATAL_ERROR "SDL3.framework could not be found!")
  else()
    message(STATUS "Using SDL3_FRAMEWORK at: ${SDL3_FRAMEWORK}")
  endif()

  set_source_files_properties("${SDL3_FRAMEWORK}" PROPERTIES
    MACOSX_PACKAGE_LOCATION Frameworks
  )
  target_sources(Boson PRIVATE "${SDL3_FRAMEWORK}")
  target_link_libraries(Boson PRIVATE ${SDL3_FRAMEWORK})
  target_include_directories(Boson PRIVATE ${SDL3_FRAMEWORK}/Headers)

  # SDL3_ttf comes from its official DMG, like SDL3.
  find_library(SDL3_TTF_FRAMEWORK
    NAMES SDL3_ttf
    PATHS "~/Library/Frameworks"
    # Not a Homebrew SDL3_ttf from /opt/homebrew, which isn't a framework.
    NO_DEFAULT_PATH
  )
  if(NOT SDL3_TTF_FRAMEWORK)
    message(FATAL_ERROR "SDL3_ttf.framework could not be found!")
  endif()
  message(STATUS "Using SDL3_TTF_FRAMEWORK at: ${SDL3_TTF_FRAMEWORK}")
  set_source_files_properties("${SDL3_TTF_FRAMEWORK}" PROPERTIES
    MACOSX_PACKAGE_LOCATION Frameworks
  )
  target_sources(Boson PRIVATE "${SDL3_TTF_FRAMEWORK}")
  target_link_libraries(Boson PRIVATE ${SDL3_TTF_FRAMEWORK})
  target_include_directories(Boson SYSTEM PRIVATE ${SDL3_TTF_FRAMEWORK}/Headers)

  # Syphon has no binary release for Apple silicon, so it's built from
  # source and installed to ~/Library/Frameworks (CI does this; see
  # CONTRIBUTING.md), then bundled like SDL3.
  find_library(SYPHON_FRAMEWORK
    NAMES Syphon
    PATHS "~/Library/Frameworks"
    NO_DEFAULT_PATH
  )
  if(NOT SYPHON_FRAMEWORK)
    message(FATAL_ERROR "Syphon.framework could not be found!")
  endif()
  message(STATUS "Using SYPHON_FRAMEWORK at: ${SYPHON_FRAMEWORK}")
  set_source_files_properties("${SYPHON_FRAMEWORK}" PROPERTIES
    MACOSX_PACKAGE_LOCATION Frameworks
  )
  # Objective-C objects in C++ structs need automatic reference counting.
  set_source_files_properties(src/syphon-sender.mm PROPERTIES
    COMPILE_OPTIONS "-fobjc-arc"
  )
  set(BOSON_SYPHON_LIBRARIES ${SYPHON_FRAMEWORK} "-framework Metal"
    "-framework QuartzCore" "-framework CoreVideo" "-framework IOSurface"
    "-framework Foundation")
  # Syphon's BSD licence asks for its notice to ship with binaries.
  set_source_files_properties(resources/macos/syphon/LICENSE.txt PROPERTIES
    MACOSX_PACKAGE_LOCATION Resources/licenses/syphon
  )
  target_sources(Boson PRIVATE src/syphon-sender.mm "${SYPHON_FRAMEWORK}"
    resources/macos/syphon/LICENSE.txt)
  target_link_libraries(Boson PRIVATE ${BOSON_SYPHON_LIBRARIES})

  set_target_properties(Boson PROPERTIES
    BUILD_WITH_INSTALL_RPATH TRUE
    INSTALL_RPATH "@executable_path/../Frameworks"
  )
  set(BOSON_APP_TARGET Boson)
else()
  add_executable(boson ${BOSON_SOURCES})
  target_link_libraries(boson PRIVATE boson_core)
  target_link_libraries(boson PRIVATE SDL3::SDL3 SDL3_ttf::SDL3_ttf)
  # Fonts go next to the executable in the build tree, and to share/boson
  # when installed.
  add_custom_command(TARGET boson POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      "${CMAKE_CURRENT_SOURCE_DIR}/resources/shared/fonts"
      "$<TARGET_FILE_DIR:boson>/fonts"
  )
  install(DIRECTORY resources/shared/fonts DESTINATION share/boson)
  if(WIN32)
    target_sources(boson PRIVATE src/spout-sender.cc)
    target_link_libraries(boson PRIVATE Spout2::SpoutDX)
  endif()

  install(TARGETS boson DESTINATION bin)
  set(BOSON_APP_TARGET boson)
endif()
boson_enable_coverage(${BOSON_APP_TARGET})
target_compile_definitions(${BOSON_APP_TARGET} PRIVATE
  BOSON_VERSION="${PROJECT_VERSION}"
  BOSON_APP_ID="${BOSON_APP_ID}"
  BOSON_TWITCH_CLIENT_ID="${BOSON_TWITCH_CLIENT_ID}"
)

if(BUILD_TESTING)
  # The app runs until quit, so the test sets a frame limit to make it exit.
  add_test(NAME boson COMMAND ${BOSON_APP_TARGET})
  set_tests_properties(boson PROPERTIES
    ENVIRONMENT "BOSON_QUIT_AFTER_FRAMES=60;BOSON_NO_TWITCH=1"
    TIMEOUT 60
  )

  add_executable(boson_json_parse_test test/json-parse.cc)
  target_link_libraries(boson_json_parse_test PRIVATE nlohmann_json::nlohmann_json)
  boson_enable_coverage(boson_json_parse_test)
  add_test(NAME boson_json_parse COMMAND boson_json_parse_test)

  add_executable(boson_options_test test/options.cc)
  target_link_libraries(boson_options_test PRIVATE boson_core)
  boson_enable_coverage(boson_options_test)
  add_test(NAME boson_options COMMAND boson_options_test)

  add_executable(boson_settings_test test/settings.cc)
  target_link_libraries(boson_settings_test PRIVATE boson_core)
  boson_enable_coverage(boson_settings_test)
  add_test(NAME boson_settings COMMAND boson_settings_test)

  add_executable(boson_theme_test test/theme.cc)
  target_link_libraries(boson_theme_test PRIVATE boson_core)
  target_compile_definitions(boson_theme_test PRIVATE
    BOSON_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
  boson_enable_coverage(boson_theme_test)
  add_test(NAME boson_theme COMMAND boson_theme_test)

  add_executable(boson_alerts_test test/alerts.cc)
  target_link_libraries(boson_alerts_test PRIVATE boson_core)
  boson_enable_coverage(boson_alerts_test)
  add_test(NAME boson_alerts COMMAND boson_alerts_test)

  if(WIN32)
    # Sends a frame over Spout and receives it back; needs Direct3D 11.
    add_executable(boson_spout_test test/spout.cc src/spout-sender.cc)
    target_include_directories(boson_spout_test PRIVATE src)
    target_link_libraries(boson_spout_test PRIVATE SDL3::SDL3 Spout2::SpoutDX)
    add_test(NAME boson_spout COMMAND boson_spout_test)
    set_tests_properties(boson_spout PROPERTIES TIMEOUT 60)
  endif()

  if(APPLE)
    # Publishes a frame over Syphon and receives it back with a Syphon
    # client. It loads SDL3 and Syphon from the app bundle's Frameworks.
    add_executable(boson_syphon_test test/syphon.mm src/syphon-sender.mm)
    set_source_files_properties(test/syphon.mm PROPERTIES
      COMPILE_OPTIONS "-fobjc-arc"
    )
    target_include_directories(boson_syphon_test PRIVATE src)
    target_include_directories(boson_syphon_test PRIVATE
      ${SDL3_FRAMEWORK}/Headers)
    target_link_libraries(boson_syphon_test PRIVATE ${SDL3_FRAMEWORK}
      ${BOSON_SYPHON_LIBRARIES})
    set_target_properties(boson_syphon_test PROPERTIES
      BUILD_WITH_INSTALL_RPATH TRUE
      INSTALL_RPATH "@executable_path/Boson.app/Contents/Frameworks"
    )
    add_dependencies(boson_syphon_test Boson)
    add_test(NAME boson_syphon COMMAND boson_syphon_test)
    set_tests_properties(boson_syphon PROPERTIES TIMEOUT 60)
  endif()

  # Against the Twitch CLI's mock EventSub server; skipped (exit 77) unless
  # BOSON_TWITCH_CLI is set. CI's Linux job runs it with the server started.
  add_executable(boson_eventsub_twitch_cli_test test/eventsub-twitch-cli.cc)
  target_link_libraries(boson_eventsub_twitch_cli_test PRIVATE boson_core)
  boson_enable_coverage(boson_eventsub_twitch_cli_test)
  add_test(NAME boson_eventsub_twitch_cli
    COMMAND boson_eventsub_twitch_cli_test)
  set_tests_properties(boson_eventsub_twitch_cli PROPERTIES
    LABELS twitch-cli
    SKIP_RETURN_CODE 77
    TIMEOUT 180
  )

  add_executable(boson_resources_test test/resources.cc)
  target_link_libraries(boson_resources_test PRIVATE boson_core)
  boson_enable_coverage(boson_resources_test)
  add_test(NAME boson_resources COMMAND boson_resources_test)

  add_executable(boson_twitch_auth_test test/twitch-auth.cc)
  target_link_libraries(boson_twitch_auth_test PRIVATE boson_core)
  boson_enable_coverage(boson_twitch_auth_test)
  add_test(NAME boson_twitch_auth COMMAND boson_twitch_auth_test)

  add_executable(boson_twitch_eventsub_test test/twitch-eventsub.cc)
  target_link_libraries(boson_twitch_eventsub_test PRIVATE boson_core)
  boson_enable_coverage(boson_twitch_eventsub_test)
  add_test(NAME boson_twitch_eventsub COMMAND boson_twitch_eventsub_test)

  # Makes a real HTTPS request to Twitch, so it needs the network. Skip with
  # `ctest -LE network`.
  add_executable(boson_https_smoke_test test/https-smoke.cc)
  target_link_libraries(boson_https_smoke_test PRIVATE
    ixwebsocket::ixwebsocket nlohmann_json::nlohmann_json)
  boson_enable_coverage(boson_https_smoke_test)
  add_test(NAME boson_https_smoke COMMAND boson_https_smoke_test)
  set_tests_properties(boson_https_smoke PROPERTIES LABELS network TIMEOUT 60)
endif()
