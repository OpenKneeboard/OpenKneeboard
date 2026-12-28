// OpenKneeboard
//
// Copyright (c) 2025 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
// clang-format off
#include "pch.h"
#include "HelpPage.xaml.h"
#include "HelpPage.g.cpp"
// clang-format on

#include <OpenKneeboard/FilePicker.hpp>
#include "CheckForUpdates.h"
#include "Globals.h"

#include <OpenKneeboard/DebugInformation.hpp>
#include <OpenKneeboard/Filesystem.hpp>
#include <OpenKneeboard/KneeboardState.hpp>
#include <OpenKneeboard/LaunchURI.hpp>
#include <OpenKneeboard/RuntimeFiles.hpp>

#include <OpenKneeboard/chrono.hpp>
#include <OpenKneeboard/config.hpp>
#include <OpenKneeboard/scope_exit.hpp>
#include <OpenKneeboard/utf8.hpp>
#include <OpenKneeboard/version.hpp>

#include <shims/winrt/base.h>

#include <shellapi.h>

#include <winrt/Windows.ApplicationModel.DataTransfer.h>

#include <microsoft.ui.xaml.window.h>

#include <format>
#include <string>

using namespace OpenKneeboard;

namespace winrt::OpenKneeboardApp::implementation {

bool HelpPage::mAgreedToPrivacyWarning = false;

HelpPage::HelpPage() {
  InitializeComponent();

  this->PopulateVersion();
  this->PopulateLicenses();

  QuickStartLink().Click([]() -> OpenKneeboard::fire_and_forget {
    const auto quickStartPath =
      RuntimeFiles::GetInstallationDirectory() / RuntimeFiles::QUICK_START_PDF;

    co_await LaunchURI(to_utf8(quickStartPath));
  } | drop_winrt_event_args());
}

HelpPage::~HelpPage() { this->RemoveAllEventListeners(); }

void HelpPage::PopulateVersion() {
  auto details = DebugInformation::GetHumanReadableVersionInformation();
  VersionText().Text(winrt::to_hstring(details));

  mVersionClipboardData = details;
}

static inline void SetClipboardText(std::string_view text) {
  winrt::Windows::ApplicationModel::DataTransfer::DataPackage package;
  package.SetText(winrt::to_hstring(text));
  winrt::Windows::ApplicationModel::DataTransfer::Clipboard::SetContent(
    package);
}

static inline void SetClipboardText(std::wstring_view text) {
  winrt::Windows::ApplicationModel::DataTransfer::DataPackage package;
  package.SetText(text);
  winrt::Windows::ApplicationModel::DataTransfer::Clipboard::SetContent(
    package);
}

void HelpPage::OnCopyVersionDataClick(
  const IInspectable&,
  const RoutedEventArgs&) noexcept {
  SetClipboardText(mVersionClipboardData);
}

OpenKneeboard::fire_and_forget HelpPage::OnExportClick(
  IInspectable,
  RoutedEventArgs) noexcept {
  constexpr winrt::guid thisCall {
    0x02308bd3,
    0x2b00,
    0x4b7c,
    {0x84, 0xa8, 0x61, 0xfc, 0xcd, 0xb7, 0xe5, 0x42}};

  FilePicker picker(gMainWindow);
  picker.SettingsIdentifier(thisCall);
  picker.SuggestedStartLocation(FOLDERID_Desktop);
  picker.AppendFileType(_(L"Zip archive"), {L".zip"});
  picker.SuggestedFileName(
    std::format(
      L"OpenKneeboard-v{}.{}.{}.{}-{:%Y%m%dT%H%M}.zip",
      Version::Major,
      Version::Minor,
      Version::Patch,
      Version::Build,
      std::chrono::zoned_time(
        chrono::current_zone_or_utc(), std::chrono::system_clock::now())));

  const auto maybePath = picker.PickSaveFile();
  if (!maybePath) {
    co_return;
  }
  const auto zipPath = *maybePath;
  const scope_exit openWhenDone(
    [zipPath]() { Filesystem::OpenExplorerWithSelectedFile(zipPath); });

  const auto kneeboard = gKneeboard.lock();
  DebugInformation::Export(zipPath, *kneeboard);
}

OpenKneeboard::fire_and_forget HelpPage::OnCheckForUpdatesClick(
  IInspectable,
  RoutedEventArgs) noexcept {
  co_await CheckForUpdates(UpdateCheckType::Manual, this->XamlRoot());
}

void HelpPage::PopulateLicenses() noexcept {
  const auto docDir =
    Filesystem::GetRuntimeDirectory().parent_path() / "share" / "doc";

  if (!std::filesystem::exists(docDir)) {
    return;
  }

  auto children = Licenses().Children();
  children.Clear();

  auto addEntry =
    [&](const std::string& label, const std::filesystem::path& path) {
      Controls::HyperlinkButton link;
      link.Content(box_value(to_hstring(label)));
      link.Click(
        [=](const auto&, const auto&) { this->DisplayLicense(label, path); });
      children.Append(link);
    };

  addEntry("OpenKneeboard", docDir / "LICENSE.txt");

  Controls::TextBlock ackBlock;
  ackBlock.TextWrapping(TextWrapping::WrapWholeWords);
  ackBlock.Text(
    _(L"OpenKneeboard uses and includes software from the following "
      L"projects:"));
  children.Append(ackBlock);

  for (const auto& entry: std::filesystem::directory_iterator(docDir)) {
    if (!entry.is_regular_file()) {
      continue;
    }
    auto label = to_utf8(entry.path().stem());
    if (!label.starts_with("LICENSE-ThirdParty-")) {
      continue;
    }
    label.erase(0, sizeof("LICENSE-ThirdParty-") - 1 /* trailing null */);

    addEntry(label, entry.path());
  }
}

bool HelpPage::AgreeButtonIsEnabled() noexcept {
  return !mAgreedToPrivacyWarning;
}

bool HelpPage::AgreedToPrivacyWarning() noexcept {
  return mAgreedToPrivacyWarning;
}

void HelpPage::OnAgreeClick(
  const IInspectable&,
  const RoutedEventArgs&) noexcept {
  if (mAgreedToPrivacyWarning) {
    return;
  }
  mAgreedToPrivacyWarning = true;
  mPropertyChangedEvent(*this, PropertyChangedEventArgs(L""));
}

void HelpPage::DisplayLicense(
  const std::string& /* title */,
  const std::filesystem::path& path) {
  if (!std::filesystem::is_regular_file(path)) {
    return;
  }

  ShellExecuteW(NULL, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

}// namespace winrt::OpenKneeboardApp::implementation
