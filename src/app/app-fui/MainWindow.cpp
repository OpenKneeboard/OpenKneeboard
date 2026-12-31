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
#include "SettingsPage.hpp"

#include <FredEmmott/GUI.hpp>

namespace fui = FredEmmott::GUI;
namespace fuii = FredEmmott::GUI::Immediate;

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

LRESULT CALLBACK MainWindow::SubclassProc(
  const HWND hWnd,
  const UINT uMsg,
  const WPARAM wParam,
  const LPARAM lParam,
  const UINT_PTR /*uIdSubclass*/,
  const DWORD_PTR dwRefData) {
  if (uMsg == WM_CLOSE) {
    auto& self = *std::bit_cast<MainWindow*>(dwRefData);
    self.OnWindowClose();
  }
  return DefSubclassProc(hWnd, uMsg, wParam, lParam);
}

MainWindow::MainWindow(KneeboardState& kneeboard)
  : mKneeboard(kneeboard),
    mHelpPage(kneeboard),
    mTabPage(kneeboard) {}

MainWindow::~MainWindow() {
  dprint("~MainWindow()");
  OPENKNEEBOARD_ASSERT(
    !mWindowHandle,
    "Window handle should have been cleaned up by AfterMainLoop()");
}

task<void> MainWindow::BeforeMainLoop(FredEmmott::GUI::Window& window) {
  mTabPage.BeforeMainLoop(window);
  co_return;
}

task<void> MainWindow::AfterMainLoop() {
  RemoveWindowSubclass(mWindowHandle, &MainWindow::SubclassProc, 0);
  mTabPage.AfterMainLoop();
  co_await mKneeboard.SetMainWindow(nullptr);
  mWindowHandle = nullptr;
}

task<void> MainWindow::RenderContent() {
  co_await mTabPage.RenderContent();
  co_return;
}

void MainWindow::Tick(FredEmmott::GUI::Window& window) {
  if ((!mWindowHandle) && window.GetNativeHandle().mValue) {
    mWindowHandle = window.GetNativeHandle().mValue;
    SetWindowSubclass(
      mWindowHandle,
      &MainWindow::SubclassProc,
      0,
      std::bit_cast<DWORD_PTR>(this));
    mKneeboard.SetMainWindow(this).forget();
  }

  fuii::WindowTitle("OpenKneeboard");
  if constexpr (!Version::IsStableRelease) {
    if constexpr (Version::IsTaggedVersion) {
      std::ignore = fuii::WindowSubtitle("Prerelease {}", Version::TagName);
    } else if constexpr (Version::IsGithubActionsBuild) {
      std::ignore =
        fuii::WindowSubtitle("Development build #GHA{}", Version::Build);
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

  this->Tick_ProfileSwitcher();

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
      fuii::BeginNavigationViewItem(
        ViewKeys::Help {}, "\ue897", "Help", std::string_view {})
        .Scoped()) {
    mHelpPage.Tick(window);
  }

  if (
    const auto page =
      fuii::BeginNavigationViewSettingsItem(ViewKeys::Settings {}).Scoped()) {
    mCurrentView = SettingsPage::Tick();
  }
}

void MainWindow::Tick_ProfileSwitcher() {
  const auto profiles = mKneeboard.GetProfileSettings();
  if (!profiles.mEnabled) {
    return;
  }
  const auto header = fuii::BeginNavigationViewHeaderItems().Scoped();
  bool clicked {false};
  {
    const auto button = fuii::BeginButton(&clicked)
                          .Styled(
                            fui::Style()
                              .AlignSelf(fui::Align::Stretch)
                              .Margin(4.f, 4.f, 32.f, 4.f)
                              .PaddingTop(8.f)
                              .PaddingBottom(8.f))
                          .Scoped();
    fuii::FontIcon("\ue748", fuii::FontIconSize::Subtitle);
    fuii::Label(profiles.GetActiveProfile().mName)
      .Styled(fui::Style().MarginLeft(8.f));
  }
  if (clicked) {
    mProfileMenuVisible = true;
  }
  if (const auto menu = fuii::BeginMenuFlyout(&mProfileMenuVisible).Scoped()) {
    for (auto&& profile: profiles.GetSortedProfiles()) {
      if (
        fuii::MenuFlyoutItem(
          (profile.mGuid == profiles.mActiveProfile) ? "\ue73e" /* checkmark */
                                                     : std::string_view {},
          profile.mName,
          fuii::ID {profile.mGuid})) {
        mKneeboard.EnqueueOrderedEvent(
          std::bind_front(
            [](KneeboardState& kb, const winrt::guid guid) -> task<void> {
              auto v = kb.GetProfileSettings();
              v.mActiveProfile = guid;
              co_await kb.SetProfileSettings(v);
            },
            std::reference_wrapper {mKneeboard},
            profile.mGuid));
      }
    }
    fuii::MenuFlyoutSeparator();
    // TODO: create an 'edit profiles' page, jump to it
    std::ignore = fuii::MenuFlyoutItem("Edit profiles...");
  }
}

void MainWindow::OnWindowClose() {
  auto settings = mKneeboard.GetAppSettings();
  settings.mWindowPosition.emplace(mWindowHandle);
  mKneeboard.EnqueueOrderedEvent(
    std::bind_front(
      [](KneeboardState& kb, const auto settings) -> task<void> {
        co_await kb.SetAppSettings(settings);
      },
      std::reference_wrapper {mKneeboard},
      std::move(settings)));
}

}// namespace OpenKneeboard::FUIApp
