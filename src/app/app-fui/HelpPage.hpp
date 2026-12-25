// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once

#include <string>

namespace OpenKneeboard::FUIApp {

struct HelpPage final {
  HelpPage();

  void Tick();

 private:
  bool mAcceptedPrivacyWarning {false};
  std::string mVersionData;

  static void Tick_HelpAndSupport();
  static void Tick_VersionAndBuild();
  static void Tick_Licenses();
  void Tick_DebugInformation();
};

}// namespace OpenKneeboard::FUIApp
