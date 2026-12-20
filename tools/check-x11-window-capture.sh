#!/usr/bin/env bash
# Runs Boson with the vertical overlay under a virtual X server and grabs
# its "Boson Vertical" window from outside the app, as OBS's Window Capture
# (XComposite) does on X11. Checks the grab shows the test alert's card on
# the key colour, and saves it to the path given (a PNG).
#
# Usage: tools/check-x11-window-capture.sh <boson executable> <output.png>
# Needs Xvfb, xwininfo (x11-utils) and ImageMagick. Wayland isn't covered.
set -euo pipefail

app=$1
out=$2
display=:99
title="Boson Vertical"

Xvfb "$display" -screen 0 1920x1200x24 -nolisten tcp &
xvfb=$!
app_pid=""
cleanup() {
  # Boson first, so it doesn't see the X server go away under it.
  if [[ -n "$app_pid" ]]; then
    kill "$app_pid" 2>/dev/null || true
    wait "$app_pid" 2>/dev/null || true
  fi
  kill "$xvfb" 2>/dev/null || true
}
trap cleanup EXIT
export DISPLAY=$display
for _ in $(seq 50); do
  xwininfo -root >/dev/null 2>&1 && break
  sleep 0.1
done

# No frame limit: the app runs until the grab is done. The test alert
# shows for 6 seconds, which leaves time to find the window.
SDL_VIDEO_DRIVER=x11 BOSON_NO_TWITCH=1 BOSON_TEST_ALERT=1 BOSON_VERTICAL=1 \
  "$app" &
app_pid=$!

window=""
for _ in $(seq 50); do
  window=$(xwininfo -name "$title" 2>/dev/null |
    awk '/Window id:/ { print $4 }') || true
  [[ -n "$window" ]] && break
  sleep 0.1
done
if [[ -z "$window" ]]; then
  echo "No window named \"$title\"" >&2
  exit 1
fi
xwininfo -id "$window" | grep -E 'Width|Height|Map State'
# Let a few frames draw after the window maps.
sleep 1

if command -v magick >/dev/null; then
  im=(magick)
  grab=(magick import)
else
  im=(convert)
  grab=(import)
fi
"${grab[@]}" -window "$window" "$out"

size=$("${im[@]}" "$out" -format '%wx%h' info:)
echo "Captured $size"
if [[ "$size" != "540x960" ]]; then
  echo "Expected 540x960" >&2
  exit 1
fi

pixel() { "${im[@]}" "$out" -format "%[pixel:p{$1,$2}]" info:; }
# The portrait layout at 540x960 (scale 0.75): the card spans x 45 to 495
# from y 165 down; the rest is the key colour.
corner=$(pixel 10 10)
below=$(pixel 270 800)
card=$(pixel 270 300)
echo "Corner: $corner, below the card: $below, card: $card"
is_green() { [[ "$1" == "srgb(0,255,0)" || "$1" == "lime" ]]; }
if ! is_green "$corner" || ! is_green "$below"; then
  echo "Expected the key colour (0,255,0) around the card" >&2
  exit 1
fi
if is_green "$card"; then
  echo "Expected the alert card at (270, 300)" >&2
  exit 1
fi
echo "Window capture OK"
