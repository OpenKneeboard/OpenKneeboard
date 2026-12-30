// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.

#include "MainWindow.hpp"
#include "OpenKneeboard/MonitorInformation.hpp"

#include <OpenKneeboard/KneeboardState.hpp>
#include <OpenKneeboard/TabsList.hpp>
#include <OpenKneeboard/WinMain.hpp>

#include <FredEmmott/GUI.hpp>

using namespace OpenKneeboard;
namespace fui = FredEmmott::GUI;
namespace fuii = fui::Immediate;

namespace {

task<int> FUIMain(
  const int showCommand,
  const audited_ptr<KneeboardState> kneeboard) {
  const auto dxr = kneeboard->GetDXResources();

  std::optional<WINDOWPLACEMENT> placement;
  if (const auto pos = kneeboard->GetAppSettings().mWindowPosition) {
    if (const auto monitor = MonitorInformation::GetBestMatch(pos->mMonitor)) {
      placement = WINDOWPLACEMENT {
        .length = sizeof(WINDOWPLACEMENT),
        .flags = pos->mPlacement.flags,
        .showCmd = pos->mPlacement.showCmd,
        .rcNormalPosition =
          monitor->Adopt(pos->mMonitor, pos->mPlacement.rcNormalPosition),
      };
    }
  }

  FUIApp::MainWindow mainWindow {*kneeboard};

  co_return fui::Win32Window::WinMain(
    static_cast<HINSTANCE>(GetModuleHandleW(nullptr)),
    nullptr,
    nullptr,
    showCommand,
    [&mainWindow](fui::Win32Window& w) { mainWindow.Tick(w); },
    {
      .mHorizontalResizeMode = fui::Window::ResizeMode::AllowGrow,
      .mVerticalResizeMode = fui::Window::ResizeMode::Allow,
      .mInitialPlacement = std::move(placement),
      .mAllowModernTitleBar = true,
      .mDXGIFactory = dxr->mDXGIFactory.get(),
      .mAdapterID = std::bit_cast<LUID>(dxr->mAdapterLUID),
    },
    {
      // OpenKneeboard's WinMain handles COM init/deinit
      .mCOMMode = fui::WinMainOptions::COMMode::Uninitialized,
      .mCOMCleanupMode = fui::WinMainOptions::COMCleanupMode::None,
      .mHooks = {
        .mBeforeMainLoop =
          [&mainWindow](fui::Window& w) {
            JoinTask(mainWindow.BeforeMainLoop(w));
          },
        .mAfterMainLoop =
          [&mainWindow](fui::Window&, [[maybe_unused]] int exitCode) {
            JoinTask(mainWindow.AfterMainLoop());
          },
      },
    });
}

}// namespace

int __stdcall
wWinMain(const HINSTANCE instance, HINSTANCE, PWSTR, const int showCommand) {
  return OpenKneeboard::WinMain(
    instance, std::bind_front(&FUIMain, showCommand));
}
