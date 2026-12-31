// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once

#include "OpenKneeboard/ITab.hpp"

#include <variant>

namespace OpenKneeboard::FUIApp {
struct ViewKeys {
  using Tab = ITab::RuntimeID;
  enum class Settings {
    Root,
    VirtualReality,
    Tabs,
    Input,
    Advanced,
  };

  struct Help : std::monostate {};

  using Any = std::variant<std::monostate, Tab, Help, Settings>;
};
}// namespace OpenKneeboard::FUIApp
