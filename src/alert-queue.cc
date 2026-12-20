#include "alert-queue.h"

#include <utility>

void AlertQueue::Push(Alert alert) {
  waiting_.push_back(std::move(alert));
  if (waiting_.size() > kMaxWaiting) {
    waiting_.pop_front();
  }
}

const Alert* AlertQueue::Update(Clock::time_point now) {
  if (current_ && now >= current_ends_) {
    current_.reset();
    next_starts_ = current_ends_ + kGap;
  }
  if (!current_ && !waiting_.empty() && now >= next_starts_) {
    current_ = std::move(waiting_.front());
    waiting_.pop_front();
    current_ends_ = now + kShowFor;
  }
  return current_ ? &*current_ : nullptr;
}
