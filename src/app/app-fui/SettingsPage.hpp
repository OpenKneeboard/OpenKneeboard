// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once

#include "ViewKeys.hpp"

namespace OpenKneeboard::FUIApp {
struct SettingsPage final {
  // Returns the page to navigate to
  [[nodiscard]]
  static ViewKeys::Settings Tick();
};
}// namespace OpenKneeboard::FUIApp
