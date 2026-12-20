// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.

#include "MainWindow.hpp"

#include "OpenKneeboard/TabsList.hpp"

#include <FredEmmott/GUI.hpp>

namespace fui = FredEmmott::GUI;
namespace fuii = FredEmmott::GUI::Immediate;

namespace OpenKneeboard::FUIApp {

MainWindow::MainWindow(KneeboardState* kneeboard) : mKneeboard(kneeboard) {}

MainWindow::~MainWindow() {
  OPENKNEEBOARD_ASSERT(
    !mWindowHandle,
    "Window handle should have been cleaned up by AfterMainLoop()");
}

task<void> MainWindow::BeforeMainLoop(FredEmmott::GUI::Window& window) {
  mWindowHandle = window.GetNativeHandle().mValue;
  co_await mKneeboard->SetMainWindow(this);
}

task<void> MainWindow::AfterMainLoop() {
  co_await mKneeboard->SetMainWindow(nullptr);
  mWindowHandle = nullptr;
}

task<void> MainWindow::RenderContent() { co_return; }

void MainWindow::Tick() {
  // TODO: port window title logic from WinUI3 window
  fuii::WindowTitle("OKB FUI Rewrite");

  const auto tabs = mKneeboard->GetTabsList()->GetTabs();
  if (std::holds_alternative<std::monostate>(mCurrentView) && !tabs.empty()) {
    mCurrentView = ViewIDs::Tab(tabs.front()->GetRuntimeID());
  }

  const auto nav = fuii::BeginNavigationView(&mCurrentView).Scoped();

  for (auto&& tab: tabs) {
    const auto tabID = tab->GetRuntimeID();
    if (
      const auto page = fuii::BeginNavigationViewItem<ViewIDs::Any>(
                          ViewIDs::Tab {tabID},
                          tab->GetGlyph(),
                          tab->GetTitle(),
                          /* header text = */ {},
                          fuii::ID {tabID.GetTemporaryValue()})
                          .Scoped()) {
      fuii::Label(tab->GetTitle()).Title();
      fuii::Label("TODO");
    }
  }

  const auto navFooter = fuii::BeginNavigationViewFooterItems().Scoped();
  if (
    const auto page = fuii::BeginNavigationViewItem<ViewIDs::Any>(
                        ViewIDs::Help {}, "\ue897", "Help")
                        .Scoped()) {
    fuii::Label("Help").Title();
  }

  if (
    const auto page =
      fuii::BeginNavigationViewSettingsItem<ViewIDs::Any>(ViewIDs::Settings {})
        .Scoped()) {
    fuii::Label("Settings").Title();
  }
}

}// namespace OpenKneeboard::FUIApp
