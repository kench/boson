#ifndef BOSON_SRC_ALERT_H_
#define BOSON_SRC_ALERT_H_

#include <string>

// Something to celebrate on screen, such as a follow or a raid.
struct Alert {
  // One line, e.g. "Cool_User followed!".
  std::string title;
  // Optional detail under it, e.g. the viewer's resub message.
  std::string message;

  bool operator==(const Alert&) const = default;
};

#endif  // BOSON_SRC_ALERT_H_
