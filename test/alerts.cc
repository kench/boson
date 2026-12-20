// Tests for the alert queue and the overlay's screen layout.

// Keep assert() active in every build type.
#undef NDEBUG
#include <cassert>
#include <chrono>
#include <cstdio>
#include <string>

#include "alert-queue.h"
#include "screen-layout.h"

namespace {

using std::chrono::milliseconds;

const auto kStart = AlertQueue::Clock::time_point{} + std::chrono::hours(1);

Alert Make(const std::string& title) { return {title, ""}; }

void TestEmpty() {
  AlertQueue queue;
  assert(queue.Update(kStart) == nullptr);
  assert(queue.waiting() == 0);
}

void TestShowsInOrderWithGaps() {
  AlertQueue queue;
  queue.Push(Make("a"));
  queue.Push(Make("b"));
  assert(queue.waiting() == 2);

  // The first shows straight away, for kShowFor.
  assert(queue.Update(kStart)->title == "a");
  assert(queue.waiting() == 1);
  assert(queue.Update(kStart + AlertQueue::kShowFor - milliseconds(1))->title ==
         "a");
  // Then nothing for kGap.
  assert(queue.Update(kStart + AlertQueue::kShowFor) == nullptr);
  const auto next = kStart + AlertQueue::kShowFor + AlertQueue::kGap;
  assert(queue.Update(next - milliseconds(1)) == nullptr);
  // Then the next one.
  assert(queue.Update(next)->title == "b");
  assert(queue.Update(next + AlertQueue::kShowFor) == nullptr);
  assert(queue.waiting() == 0);
}

void TestLateFramesDontShortenTheGap() {
  AlertQueue queue;
  queue.Push(Make("a"));
  queue.Push(Make("b"));
  assert(queue.Update(kStart)->title == "a");
  // A frame long after both the alert and the gap shows the next at once.
  const auto late = kStart + AlertQueue::kShowFor * 3;
  assert(queue.Update(late)->title == "b");
  // And it gets its full time from when it appeared.
  assert(queue.Update(late + AlertQueue::kShowFor - milliseconds(1))->title ==
         "b");
}

void TestAlertArrivingAfterQuietShowsAtOnce() {
  AlertQueue queue;
  assert(queue.Update(kStart) == nullptr);
  queue.Push(Make("a"));
  assert(queue.Update(kStart + milliseconds(5))->title == "a");
}

void TestDropsOldestWhenFull() {
  AlertQueue queue;
  for (std::size_t i = 0; i < AlertQueue::kMaxWaiting + 5; ++i) {
    queue.Push(Make(std::to_string(i)));
  }
  assert(queue.waiting() == AlertQueue::kMaxWaiting);
  assert(queue.Update(kStart)->title == "5");
}

void TestScreenLayout() {
  ScreenLayout layout = ScreenLayout::Fit(1280, 720);
  assert(layout.scale == 1 && layout.offset_x == 0 && layout.offset_y == 0);

  // Retina: twice the pixels.
  layout = ScreenLayout::Fit(2560, 1440);
  assert(layout.scale == 2 && layout.X(10) == 20 && layout.Size(30) == 60);

  // Wider than 16:9: bars at the sides.
  layout = ScreenLayout::Fit(1920, 720);
  assert(layout.scale == 1 && layout.offset_x == 320 && layout.offset_y == 0);
  assert(layout.X(0) == 320 && layout.Y(0) == 0);

  // Taller: bars above and below.
  layout = ScreenLayout::Fit(640, 720);
  assert(layout.scale == 0.5f && layout.offset_x == 0 &&
         layout.offset_y == 180);

  // A minimised window has no size.
  layout = ScreenLayout::Fit(0, 0);
  assert(layout.scale == 1);
}

}  // namespace

int main() {
  TestEmpty();
  TestShowsInOrderWithGaps();
  TestLateFramesDontShortenTheGap();
  TestAlertArrivingAfterQuietShowsAtOnce();
  TestDropsOldestWhenFull();
  TestScreenLayout();
  std::puts("alerts: all tests passed");
  return 0;
}
