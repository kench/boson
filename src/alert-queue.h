#ifndef BOSON_SRC_ALERT_QUEUE_H_
#define BOSON_SRC_ALERT_QUEUE_H_

#include <chrono>
#include <cstddef>
#include <deque>
#include <optional>

#include "alert.h"

// Shows alerts one at a time, each for a fixed time with a short gap
// between them, in the order they arrived.
class AlertQueue {
 public:
  using Clock = std::chrono::steady_clock;

  static constexpr std::chrono::milliseconds kShowFor{6000};
  static constexpr std::chrono::milliseconds kGap{750};
  // Beyond this many waiting alerts, the oldest waiting one is dropped, so
  // a burst (a gift of 100 subs, say) can't keep the screen busy for ages.
  static constexpr std::size_t kMaxWaiting = 50;

  void Push(Alert alert);

  // The alert to show at `now`, or null between alerts. Call once a frame
  // with a `now` that doesn't go backwards.
  const Alert* Update(Clock::time_point now);

  std::size_t waiting() const { return waiting_.size(); }

 private:
  std::deque<Alert> waiting_;
  std::optional<Alert> current_;
  Clock::time_point current_ends_{};
  Clock::time_point next_starts_{};
};

#endif  // BOSON_SRC_ALERT_QUEUE_H_
