// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once

#include <Windows.h>

#include <string>

namespace OpenKneeboard {
class KneeboardState;
}
namespace FredEmmott::GUI {
class Window;
}
namespace OpenKneeboard::FUIApp {

struct HelpPage final {
  HelpPage() = delete;
  HelpPage(KneeboardState&);

  void Tick(FredEmmott::GUI::Window& w);

 private:
  KneeboardState& mKneeboard;
  bool mAcceptedPrivacyWarning {false};
  std::string mVersionData;

  static void Tick_HelpAndSupport();
  void Tick_VersionAndBuild(HWND);
  static void Tick_Licenses();
  void Tick_DebugInformation(HWND);

  void CopyVersionData(HWND);
  void ExportDebugInformation(HWND);
};

}// namespace OpenKneeboard::FUIApp
