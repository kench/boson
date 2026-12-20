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
    * ✅ Add [WebSocket client](https://machinezone.github.io/IXWebSocket/)
    * ✅ Add Spout2 library (Windows)
    * ✅ HTTP requests: IXWebSocket's HTTP client, so HTTPS and WebSockets share one TLS setup
    * ✅ Add [SDL3_ttf](https://github.com/libsdl-org/SDL_ttf) and the [Source Sans 3](https://github.com/adobe-fonts/source-sans) font
* Functionality
    * ✅ Twitch sign-in with the [device code flow](https://dev.twitch.tv/docs/authentication/getting-tokens-oauth/#device-code-grant-flow) (no redirect or URL handler needed).
    * Add URL handler for Windows, macOS, and Linux build targets (not needed for sign-in; later, if ever).
    * ✅ Add Twitch EventSub integration (`stream.online` and `channel.update` for your channel, logged)
* ✅ Milestone 1
    * Twitch authorization flow and WebSocket connection works
* ✅ Milestone 2: the first alert on screen
    * ✅ Draw text in the window: a status bar with the Twitch sign-in code and the latest event
    * ✅ Subscribe to follows, subscriptions, gift subs, cheers and raids (asks for the scopes they need)
    * ✅ Queue alerts and show each one for a few seconds over a background colour OBS can key out
* ✅ Milestone 3: Spout2 on Windows
    * ✅ Share alerts with OBS over Spout2, with a transparent background instead of chroma keying
* Milestone 4: vertical streams
    * ✅ Draw a 9:16 overlay alongside the 16:9 one, with the same alerts; shared over Spout2 as **Boson Vertical** on Windows
    * ✅ Share both overlays over Syphon on macOS (**Boson** and **Boson Vertical**)
    * ✅ A second window to capture it on Linux, and a setting to turn it on (`"vertical"` in `settings.json`)
* Backlog
    * Weather forecast
        * Show the forecast for a chosen location on the overlay: current conditions and the next few hours or days
        * Providers that need no key or secret in the app, chosen by where the location is:
            * Japan: the Japan Meteorological Agency's forecast data (`https://www.jma.go.jp/bosai/forecast/data/forecast/{area code}.json`, area codes from `bosai/common/const/area.json`). It carries JMA's own weather codes and phrasing (such as 晴れ時々曇り), the basis for Japanese icons. It's what jma.go.jp itself loads, not a documented API, so expect format changes and check JMA's terms and attribution rules first.
            * United States: the [National Weather Service API](https://www.weather.gov/documentation/services-web-api) (`api.weather.gov`). Free and documented, US only, and asks for an identifying User-Agent.
        * Units and formats follow the region (°C or °F, km/h or mph)
    * Languages: English and Japanese
        * Translate all on-screen text and alert messages; follow the system's language (`SDL_GetPreferredLocales`), with a setting to override it
        * Add a Japanese font: Source Sans 3 has no Japanese characters. [Source Han Sans](https://github.com/adobe-fonts/source-han-sans) (also by Adobe, under the OFL) is designed to match it
        * Regionalized icons: icon sets chosen by region, not just language, such as weather icons in Japan's conventions (combined forms like 晴れ時々曇り, "sunny, then cloudy at times") or the usual Western ones
        * Format dates, times and numbers for the locale (for example 12月20日(日) and 24-hour time in Japanese)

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

CI uses the `ci-linux`, `ci-steamrt`, `ci-macos` and `ci-windows` presets in `CMakePresets.json`. SDL3 comes from vcpkg only when the `vcpkg-sdl3` manifest feature is on (Linux and Windows); macOS uses `SDL3.framework` and the Steam Runtime uses its own SDL3. SDL3_ttf follows SDL3 on each platform: on macOS, install `SDL3_ttf.xcframework` and its `share` folder from the [SDL3_ttf DMG](https://github.com/libsdl-org/SDL_ttf/releases) into `~/Library/Frameworks`, as for SDL3.

Set `BOSON_SCREENSHOT=<file>.bmp` together with `BOSON_QUIT_AFTER_FRAMES` to save the last frame as an image; CI uploads one per platform.

# Twitch sign-in

Every build signs in with Boson's own Twitch **Client ID** (`BOSON_TWITCH_CLIENT_ID`), which is public, so CI's builds (the downloadable Windows `Artifacts`, the macOS bundle and the Flatpak) can sign in too. Set the environment variable `BOSON_NO_TWITCH=1` to run without signing in; CI's own runs of the app and the `boson` test do, so they never start a sign-in. Pass `-DBOSON_TWITCH_CLIENT_ID=` (empty) to build without sign-in at all. For another Twitch application, register it at https://dev.twitch.tv/console with **Client Type: Public** (no client secret is used) and pass `-DBOSON_TWITCH_CLIENT_ID=<client id>`.

On start, Boson opens Twitch's activation page and logs a code to check; approve it there. Tokens are kept in `twitch-tokens.json` in SDL's per-user folder for the app (`SDL_GetPrefPath("tv.kenley", "Boson")`), readable only by your account on macOS and Linux. Delete that file to sign out. This file is temporary until tokens move to the system keychain.

Once signed in, Boson connects to [EventSub](https://dev.twitch.tv/docs/eventsub/handling-websocket-events/) over a WebSocket and logs when your channel goes live (`stream.online`) or its title or category changes (`channel.update`).

# Using Boson in OBS

Boson's window shows alerts over solid green (`#00FF00`). In OBS:

1. Add a **Window Capture** (macOS: **macOS Screen Capture**, method Window) source for Boson.
2. Right-click it, choose **Filters**, and add a **Chroma Key** effect filter with key colour **Green**.

Keys in the Boson window:

* **T** shows a test alert, to check the capture and keying.
* **H** shows or hides the status bar at the bottom, so it stays out of the stream.

## Windows: Spout2 instead of chroma keying

On Windows, Boson also shares its alerts over [Spout2](https://spout.zeal.co/) as a sender named **Boson**, with a transparent background, so OBS needs no Chroma Key filter and the card's edges stay exact. Install the [OBS Spout2 plugin](https://github.com/Off-World-Live/obs-spout2-plugin), add a **Spout2 Capture** source and pick **Boson**. The Spout frame is the size of Boson's window in pixels (1280×720 by default), and holds only the alert: the status bar stays in the window.

## macOS: Syphon instead of chroma keying

On macOS, Boson shares its alerts over [Syphon](https://syphon.github.io/) as a server named **Boson**, with a transparent background, like Spout2 on Windows. In OBS, add a **Syphon Client** source (built into OBS on macOS) and pick **Boson**; turn on **Allow Transparency** in its properties. The frame is the size of Boson's window in pixels and holds only the alert. With the vertical overlay on (see Vertical streams), it's shared too, as **Boson Vertical**. Frames reach OBS one frame (about 17 ms) after they're drawn, so the GPU has finished them.

To build on macOS, Syphon.framework has to be in `~/Library/Frameworks`. It has no binary release for Apple silicon, so build it from [source](https://github.com/Syphon/Syphon-Framework) with `xcodebuild -target Syphon -configuration Release ARCHS=arm64` (CI's `Build Syphon from source` step pins the commit) and copy `Syphon.framework` there.

## Settings

Boson reads its settings from `settings.json` in the same per-user folder as the Twitch tokens (`SDL_GetPrefPath("tv.kenley", "Boson")`: `~/Library/Application Support/tv.kenley/Boson` on macOS, `~/.local/share/tv.kenley/Boson` on Linux (`~/.var/app/tv.kenley.boson.Boson/data/tv.kenley/Boson` in the Flatpak), `%APPDATA%\tv.kenley\Boson` on Windows; the log names the file). If it's missing, Boson writes one with the defaults. Edit it while Boson is closed; changes apply at the next start.

```json
{
  "theme": "default",
  "vertical": false
}
```

* `theme`: the theme to draw with (see Themes): `default` for the built-in look, or the name of an installed theme.
* `vertical`: also draw the vertical overlay (see below).

Missing fields keep their defaults. If the file isn't valid JSON, Boson uses the defaults and leaves it as it is.

## Themes

A theme changes the overlay's colours, fonts, sizes and images. It's a folder with a `theme.json`, installed in `themes/` in the settings folder (so `themes/teal/theme.json` is the theme `teal`), and picked with `"theme"` in `settings.json`. To try a theme without installing it, point `BOSON_THEME` at its folder. [examples/themes/teal](examples/themes/teal/theme.json) is an example to start from, and [examples/themes/framed](examples/themes/framed/theme.json) one with images.

Only install themes from people you trust: themes carry font files and images, and Boson opens them as trusted files.

```json
{
  "name": "Teal",
  "colors": {"card": "#0E2A2F", "accent": "#2EC4B6", "status_bar": "#00000099"},
  "fonts": {"title": "fonts/MyDisplayFont.ttf"},
  "images": {
    "card": {"file": "card.png", "slices": {"left": 24, "right": 24, "top": 24, "bottom": 24}},
    "status_bar": {"file": "status-bar.png", "slices": {"top": 4}}
  },
  "landscape": {"card_width": 880, "card_top": 40},
  "portrait": {"card_top": 240}
}
```

Every field is optional; whatever a theme leaves out keeps the built-in look.

* `name`: shown in the log.
* `colors`: `card`, `accent` (the stripe down the card's left side), `title`, `message`, `status_bar`, `status` and `detail` (the status bar's two lines), each `"#RRGGBB"` or `"#RRGGBBAA"`. A colour that isn't fully opaque only shows as see-through in the Spout and Syphon output; in the window, over the key colour, it's drawn solid.
* `fonts`: `title`, `message`, `status` and `detail`, each a TrueType or OpenType file inside the theme's folder. Check the font's licence allows it to be shared with the theme.
* `images`: `card` and `status_bar`, each drawn in place of that element's colours (the card's image replaces its accent stripe too). Each is a PNG inside the theme's folder, at most 16 MiB and 4096 pixels a side, drawn as a 9-slice: stretched to fit, except that its corners keep their size and its edges stretch only along their length.
  * `file`: the PNG.
  * `slices`: `left`, `right`, `top` and `bottom`, how far in from each edge (in the image's pixels) the corners and edges end. Each defaults to 0; they must leave at least a pixel of middle. All 0 stretches the whole image.
  * `scale`: canvas units per image pixel for the corners and edges, default 1. Use 0.5 for an image drawn at twice the canvas's resolution.

  Text is still placed by `card_padding` and `card_accent_width`, so set those to clear the image's border (`card_accent_width` to 0 if it has no stripe). The card is as tall as its text, so it should look right at any height. In the window, the image's see-through pixels show the key colour, and partly see-through ones blend with it, which chroma keying handles badly: keep the card's edges hard (fully opaque or fully clear) if you use the window. The Spout and Syphon output keeps them.
* `landscape` and `portrait`: sizes and positions for the main (1280×720) and vertical (720×1280) overlays, in units of that canvas: `card_width`, `card_top`, `card_padding`, `card_accent_width`, `title_message_gap`, `title_size`, `message_size`, `status_bar_height`, `status_left`, `status_top`, `detail_top`, `status_size` and `detail_size`. Font sizes are in points on the canvas.

Boson logs each problem it finds in a theme (an unknown field, a colour it can't read, a file outside the theme's folder) and keeps the built-in value for that field. If `theme.json` can't be read, or a font can't be opened, it uses the built-in look. An image it can't load or draw is logged, and that element's colours are drawn instead. Themes are read once, at start.

## Vertical streams

Set `"vertical": true` in `settings.json` (or the environment variable `BOSON_VERTICAL=1`, which CI uses) to also draw a 9:16 version of the overlay for vertical streams (such as a second, vertical canvas in OBS). It shows the same alerts at the same time as the main overlay. The card sits in the upper part of the frame, clear of the buttons and captions vertical players draw over the lower part.

* Windows: shared over Spout2 as **Boson Vertical**, 1080×1920 with a transparent background.
* macOS: shared over Syphon as **Boson Vertical**, the same way (see above).
* Linux: shown in a second window, **Boson Vertical**, over the same green as the main window, for OBS's window capture and a Chroma Key filter. It opens at 540×960 and can be resized; the overlay is drawn at the window's real pixel size, so the larger the window, the sharper the capture once OBS scales it to the canvas. Closing it leaves the main window running; it opens again at the next start. CI checks that the window can be captured on X11 (it grabs it from outside the app under Xvfb, as OBS's Window Capture does); capturing it in OBS on a Linux desktop, and on Wayland, hasn't been tried yet.

`BOSON_VERTICAL_SCREENSHOT=<file>.bmp`, with a frame limit, saves the vertical overlay's last frame.

Alerts show one at a time for 6 seconds each, in the order they arrived. Gifted subs show once, as the gift (not once per recipient).

# Running tests

```
ctest --test-dir build -C Release --output-on-failure
```

`boson_https_smoke` needs the network (it makes one HTTPS request to Twitch); skip it with `ctest -LE network`.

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

[Source Sans 3](https://github.com/adobe-fonts/source-sans) is © Adobe, under the SIL Open Font License 1.1 ([`resources/shared/fonts/source-sans/LICENSE.md`](resources/shared/fonts/source-sans/LICENSE.md)). It ships unmodified.

[Syphon](https://github.com/Syphon/Syphon-Framework) is © bangnoise (Tom Butterworth) and vade (Anton Marini), under a BSD licence ([`resources/macos/syphon/LICENSE.txt`](resources/macos/syphon/LICENSE.txt)), bundled in the macOS app with its licence.