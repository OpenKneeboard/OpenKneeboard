// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once
#include "HelpPage.hpp"
#include "TabPage.hpp"

#include <OpenKneeboard/IMainWindow.hpp>
#include <OpenKneeboard/KneeboardState.hpp>

#include <FredEmmott/GUI/Window.hpp>

namespace OpenKneeboard::FUIApp {
struct ViewKeys {
  using Tab = ITab::RuntimeID;
  struct Help : std::monostate {};
  struct Settings : std::monostate {};

  using Any = std::variant<std::monostate, Tab, Help, Settings>;
};

struct MainWindow final : IMainWindow {
  explicit MainWindow(KneeboardState&);
  ~MainWindow() override;

  task<void> BeforeMainLoop(FredEmmott::GUI::Window&);
  task<void> AfterMainLoop();

  void Tick(FredEmmott::GUI::Window&);

  HWND GetWindowHandle() const noexcept override { return mWindowHandle; }
  task<void> RenderContent() override;

  MainWindow() = delete;
  MainWindow(MainWindow&&) noexcept = delete;
  MainWindow(const MainWindow&) = delete;
  MainWindow& operator=(MainWindow&&) noexcept = delete;
  MainWindow& operator=(const MainWindow&) = delete;

 private:
  KneeboardState& mKneeboard;

  HelpPage mHelpPage;
  TabPage mTabPage;

  HWND mWindowHandle {nullptr};
  ViewKeys::Any mCurrentView {};

  bool mProfileMenuVisible {false};

  void Tick_ProfileSwitcher();
  void OnWindowClose();

  static LRESULT CALLBACK SubclassProc(
    HWND hWnd,
    UINT uMsg,
    WPARAM wParam,
    LPARAM lParam,
    UINT_PTR /*uIdSubclass*/,
    DWORD_PTR dwRefData);
};

}// namespace OpenKneeboard::FUIApp
