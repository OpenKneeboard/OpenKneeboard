// OpenKneeboard
//
// Copyright (c) 2025 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.

#include <OpenKneeboard/KneeboardState.hpp>
#include <OpenKneeboard/TabsList.hpp>
#include <OpenKneeboard/WinMain.hpp>

#include <FredEmmott/GUI.hpp>

using namespace OpenKneeboard;
namespace fui = FredEmmott::GUI;
namespace fuii = fui::Immediate;

namespace {

struct TabPage final {
  ITab::RuntimeID mRuntimeID;
  bool operator==(const TabPage&) const noexcept = default;
};

struct AboutPage final {
  bool operator==(const AboutPage&) const noexcept = default;
};

struct SettingsPage final {
  bool operator==(const SettingsPage&) const noexcept = default;
};

using NavigationPage =
  std::variant<std::monostate, TabPage, AboutPage, SettingsPage>;

void AppTick(const KneeboardState& kneeboard) {
  // TODO: port window title logic from WinUI3 window
  fuii::WindowTitle("OKB FUI Rewrite");

  static NavigationPage currentPage {};

  const auto tabs = kneeboard.GetTabsList()->GetTabs();
  if (std::holds_alternative<std::monostate>(currentPage) && !tabs.empty()) {
    currentPage.emplace<TabPage>(tabs.front()->GetRuntimeID());
  }

  const auto nav =
    fuii::BeginNavigationView(&currentPage).IntegrateWithTitleBar().Scoped();

  for (auto&& tab: tabs) {
    const auto tabID = tab->GetRuntimeID();
    if (
      const auto page = fuii::BeginNavigationViewItem<NavigationPage>(
                          TabPage {tabID},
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
    const auto page = fuii::BeginNavigationViewItem<NavigationPage>(
                        AboutPage {}, "\ue897", "Help")
                        .Scoped()) {
    fuii::Label("Help").Title();
  }

  if (
    const auto page =
      fuii::BeginNavigationViewSettingsItem<NavigationPage>(SettingsPage {})
        .Scoped()) {
    fuii::Label("Settings").Title();
  }
}

task<int> FUIMain(
  const int showCommand,
  const audited_ptr<KneeboardState> kneeboard) {
  const auto dxr = kneeboard->GetDXResources();

  co_return fui::Win32Window::WinMain(
    static_cast<HINSTANCE>(GetModuleHandleW(nullptr)),
    nullptr,
    nullptr,
    showCommand,
    [kb = kneeboard.get()](fui::Win32Window&) { AppTick(*kb); },
    {
      .mHorizontalResizeMode = fui::Window::ResizeMode::AllowGrow,
      .mVerticalResizeMode = fui::Window::ResizeMode::Allow,
      .mAllowModernTitleBar = true,
      .mDXGIFactory = dxr->mDXGIFactory.get(),
      .mAdapterID = std::bit_cast<LUID>(dxr->mAdapterLUID),
    },
    {
      // OpenKneeboard's WinMain handles COM init/deinit
      .mCOMMode = fui::WinMainOptions::COMMode::Uninitialized,
      .mCOMCleanupMode = fui::WinMainOptions::COMCleanupMode::None,
    });
}

}// namespace

int __stdcall
wWinMain(const HINSTANCE instance, HINSTANCE, PWSTR, const int showCommand) {
  return OpenKneeboard::WinMain(
    instance, std::bind_front(&FUIMain, showCommand));
}
