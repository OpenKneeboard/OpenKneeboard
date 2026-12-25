// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.

#include "MainWindow.hpp"

#include "OpenKneeboard/TabView.hpp"
#include "OpenKneeboard/TabsList.hpp"
#include "OpenKneeboard/hresult.hpp"
#include "OpenKneeboard/version.hpp"

#include <FredEmmott/GUI.hpp>

namespace {
template <class T, class V>
struct is_variant_alternative : std::false_type {};
template <class T, class... Vs>
struct is_variant_alternative<T, std::variant<Vs...>>
  : std::disjunction<std::is_same<T, Vs>...> {};
template <class T, class V>
concept variant_alternative = is_variant_alternative<T, V>::value;
}// namespace

namespace FredEmmott::GUI::Immediate {
template <variant_alternative<OpenKneeboard::FUIApp::ViewKeys::Any> T>
  requires selectable_key_storage<T>
struct selectable_key_traits<T> {
  static auto to_key(auto x) noexcept {
    return OpenKneeboard::FUIApp::ViewKeys::Any {x};
  }
};

template <>
struct id_traits<OpenKneeboard::ITab::RuntimeID> {
  static ID to_id(const OpenKneeboard::ITab::RuntimeID x) noexcept {
    return ID {x.GetTemporaryValue()};
  }
};

}// namespace FredEmmott::GUI::Immediate

namespace OpenKneeboard::FUIApp {

MainWindow::MainWindow(KneeboardState& kneeboard)
  : mKneeboard(kneeboard),
    mTabPage(kneeboard) {}

MainWindow::~MainWindow() {
  dprint("~MainWindow()");
  OPENKNEEBOARD_ASSERT(
    !mWindowHandle,
    "Window handle should have been cleaned up by AfterMainLoop()");
}

task<void> MainWindow::BeforeMainLoop(FredEmmott::GUI::Window& window) {
  mWindowHandle = window.GetNativeHandle().mValue;
  co_await mKneeboard.SetMainWindow(this);
  mTabPage.BeforeMainLoop(window);
}

task<void> MainWindow::AfterMainLoop() {
  mTabPage.AfterMainLoop();
  co_await mKneeboard.SetMainWindow(nullptr);
  mWindowHandle = nullptr;
}

task<void> MainWindow::RenderContent() {
  co_await mTabPage.RenderContent();
  co_return;
}

void MainWindow::Tick() {
  namespace fuii = FredEmmott::GUI::Immediate;

  fuii::WindowTitle("OpenKneeboard");
  if constexpr (!Version::IsStableRelease) {
    if constexpr (Version::IsTaggedVersion) {
      std::ignore =
        fuii::WindowSubtitle(std::format("Prerelease {}", Version::TagName));
    } else if constexpr (Version::IsGithubActionsBuild) {
      std::ignore = fuii::WindowSubtitle(
        std::format("Development build #GHA{}", Version::Build));
    } else {
      std::ignore = fuii::WindowSubtitle("Local development build");
    }
  }

  const auto tabs = mKneeboard.GetTabsList()->GetTabs();
  if (std::holds_alternative<std::monostate>(mCurrentView) && !tabs.empty()) {
    mCurrentView = ViewKeys::Tab(tabs.front()->GetRuntimeID());
  }

  const auto nav =
    fuii::BeginNavigationView(&mCurrentView).IntegrateWithTitleBar().Scoped();
  // TODO: profile switching (and window title/subtitle to match WinUI3
  // version?)

  for (auto&& tab: tabs) {
    const auto tabID = tab->GetRuntimeID();
    if (
      const auto page = fuii::BeginNavigationViewItem(
                          ViewKeys::Tab {tabID},
                          tab->GetGlyph(),
                          tab->GetTitle(),
                          /* header text = */ {},
                          fuii::ID {tabID})
                          .Scoped()) {
      mTabPage.Tick(tab.get());
    }
  }

  const auto navFooter = fuii::BeginNavigationViewFooterItems().Scoped();
  if (
    const auto page =
      fuii::BeginNavigationViewItem(ViewKeys::Help {}, "\ue897", "Help")
        .Scoped()) {
    fuii::Label("Help").Title();
  }

  if (
    const auto page =
      fuii::BeginNavigationViewSettingsItem(ViewKeys::Settings {}).Scoped()) {
    fuii::Label("Settings").Title();
  }
}

}// namespace OpenKneeboard::FUIApp
