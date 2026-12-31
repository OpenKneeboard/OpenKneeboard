// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.

#include "HelpPage.hpp"

#include "OpenKneeboard/DebugInformation.hpp"
#include "OpenKneeboard/FilePicker.hpp"
#include "OpenKneeboard/LaunchURI.hpp"
#include "OpenKneeboard/Version.hpp"
#include "OpenKneeboard/Win32.hpp"
#include "OpenKneeboard/WinMain.hpp"
#include "OpenKneeboard/chrono.hpp"
#include "OpenKneeboard/filesystem.hpp"
#include "OpenKneeboard/utf8.hpp"

#include <FredEmmott/GUI.hpp>

namespace fui = FredEmmott::GUI;
namespace fuii = FredEmmott::GUI::Immediate;

namespace OpenKneeboard::FUIApp {
namespace {
task<void> LaunchOpenKneeboardURI(std::string_view v) {
  co_await LaunchURI(std::format("{}://{}", SpecialURIs::Scheme, v));
}

// Launch a go.openkneeboard.com URI
task<void> Go(std::string_view v) {
  co_await LaunchURI(std::format("https://go.openkneeboard.com/{}", v));
}

// Remove guaranteed-present leading and trailing newlines
template <std::size_t N>
constexpr std::string_view chomp(char const (&s)[N]) {
  FUI_ASSERT(s[0] == '\n');
  FUI_ASSERT(s[N - 1] == '\n');
  return std::string_view {s}.substr(1, N - 2);
}

std::vector<std::tuple<std::string, std::filesystem::path>> GetLicenses() try {
  static std::vector<std::tuple<std::string, std::filesystem::path>> ret;
  static bool initialized {false};
  if (std::exchange(initialized, true)) {
    return ret;
  }

  const auto docDir =
    Filesystem::GetRuntimeDirectory().parent_path() / "share" / "doc";
  if (!exists(docDir)) {
    return {};
  }

  ret.emplace_back("OpenKneeboard", docDir / "LICENSE.txt");

  for (auto&& entry: std::filesystem::directory_iterator(docDir)) {
    if (!entry.is_regular_file()) {
      continue;
    }
    auto label = to_utf8(entry.path().stem());
    if (!label.starts_with("LICENSE-ThirdParty-")) {
      continue;
    }
    label.erase(0, sizeof("LICENSE-ThirdParty-") - 1 /* trailing null */);

    ret.emplace_back(label, entry.path());
  }

  return ret;
} catch (...) {
  return {};
}

}// namespace

HelpPage::HelpPage(KneeboardState& kneeboard)
  : mKneeboard(kneeboard),
    mVersionData(DebugInformation::GetHumanReadableVersionInformation()) {}

void HelpPage::Tick_HelpAndSupport() {
  const auto card = fuii::BeginCard()
                      .Styled(
                        fui::Style()
                          .AlignItems(fui::Align::FlexStart)
                          .FlexDirection(fui::FlexDirection::Column)
                          .Gap(4.f)
                          .BorderRadius(4.f)
                          .Padding(8.f))
                      .Scoped();

  if (fuii::HyperlinkButton(_("Quick-start guide"))) {
    LaunchOpenKneeboardURI(SpecialURIs::Paths::QuickStartGuide).forget();
  }

  if (fuii::HyperlinkButton(_("Documentation"))) {
    Go("docs").forget();
  }

  if (fuii::HyperlinkButton("Troubleshooting guides")) {
    Go("troubleshooting").forget();
  }

  if (fuii::HyperlinkButton("Discord")) {
    Go("discord").forget();
  }

  if (fuii::HyperlinkButton("Bug reports and feature requests")) {
    Go("issues").forget();
  }

  static const auto TextStyle =
    fui::Style().Color(fui::StaticTheme::TextFillColorSecondary);

  fuii::TextBlock(chomp(R"EOF(
I make OpenKneeboard for my own use, and I share it in the hope others find it
useful; I’m not able to commit to support, bug fixes, or feature development. While
I try to be active, please do not @mention, email, or DM me for individual help - if
the troubleshooting guides don't solve a problem, use the #openkneeboard-help
channel in Discord instead.
)EOF"))
    .Styled(TextStyle)
    .Caption();

  fuii::TextBlock(chomp(R"EOF(
This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
license information below for details.
)EOF"))
    .Styled(TextStyle)
    .Caption();
}

void HelpPage::Tick_VersionAndBuild(const HWND w) {
  const auto expander = fuii::BeginExpander().Scoped();
  {
    const auto header = fuii::BeginExpanderHeader().Scoped();
    const auto layout = fuii::BeginHStackPanel()
                          .Styled(
                            fui::Style()
                              .AlignItems(fui::Align::Center)
                              .FlexGrow(1.f)
                              .Margin(0.f)
                              .Gap(8.f))
                          .Scoped();

    fuii::FontIcon("\ue74c").Subtitle().Styled(
      fui::Style().AlignSelf(fui::Align::Center));
    fuii::Label("Version and build")
      .Styled(fui::Style().FlexGrow(1.f))
      .Subtitle();

    if (fuii::Button("Check for updates")) {
      // TODO
    }

    if (fuii::Button("Copy")) {
      CopyVersionData(w);
    }
  }

  if (const auto content = fuii::BeginExpanderContent().Scoped()) {
    fuii::TextBlock(mVersionData);
  }
}
void HelpPage::Tick_Licenses() {
  const auto expander = fuii::BeginExpander().Scoped();
  {
    const auto header = fuii::BeginExpanderHeader().Scoped();
    const auto layout = fuii::BeginHStackPanel()
                          .Styled(
                            fui::Style()
                              .AlignItems(fui::Align::Center)
                              .FlexGrow(1.f)
                              .Margin(0.f)
                              .Gap(8.f))
                          .Scoped();

    fuii::FontIcon("\ueb51").Subtitle().Styled(
      fui::Style().AlignSelf(fui::Align::Center));

    fuii::Label("Acknowledgements and licenses")
      .Styled(fui::Style().FlexGrow(1.f))
      .Subtitle();
  }
  const auto body = fuii::BeginExpanderContent().Scoped();
  if (!body) {
    return;
  }

  const auto layout = fuii::BeginVStackPanel()
                        .Styled(fui::Style().AlignItems(fui::Align::FlexStart))
                        .Scoped();

  auto licenses = GetLicenses();
  if (licenses.empty()) {
    fuii::TextBlock(
      "No copyright files found; please file a bug if this is a released "
      "version.");
    return;
  }

  const auto [myLabel, myPath] = licenses.front();
  if (fuii::HyperlinkButton(myLabel)) {
    LaunchURI(myPath.string()).forget();
  }

  fuii::TextBlock(
    "OpenKneeboard uses and includes software from the following projects:");

  for (auto&& [i, entry]:
       licenses | std::views::drop(1) | std::views::enumerate) {
    const auto& [label, path] = entry;
    if (fuii::HyperlinkButton(label, fuii::ID {i}.Mixin())) {
      LaunchURI(path.string()).forget();
    }
  }
}

void HelpPage::Tick_DebugInformation(HWND window) {
  const auto expander = fuii::BeginExpander().Scoped();
  {
    const auto header = fuii::BeginExpanderHeader().Scoped();
    const auto layout = fuii::BeginHStackPanel()
                          .Styled(
                            fui::Style()
                              .AlignItems(fui::Align::Center)
                              .FlexGrow(1.f)
                              .Margin(0.f)
                              .Gap(8.f))
                          .Scoped();

    fuii::FontIcon("\ue81c").Subtitle().Styled(
      fui::Style().AlignSelf(fui::Align::Center));

    fuii::Label("Debug information")
      .Styled(fui::Style().FlexGrow(1.f))
      .Subtitle();
  }
  const auto body = fuii::BeginExpanderContent().Scoped();
  if (!body) {
    return;
  }

  fuii::TextBlock(chomp(R"EOF(
Debugging information and traces can include personal information,
such as your Windows username, language settings, installation paths,
graphics card make/model, VR headset make/model, OpenXR drivers or
tools, and your OpenKneeboard configuration. Sharing debugging information
or traces may share this information with others.
)EOF"))
    .Body()
    .Styled(fui::Style().Color(fui::StaticTheme::TextFillColorPrimary));

  const auto layout = fuii::BeginVStackPanel().Scoped();

  if (
    fuii::Button("I understand and agree")
      .Accent()
      .Enabled(!mAcceptedPrivacyWarning)) {
    mAcceptedPrivacyWarning = true;
  }

  bool exportClicked {};
  const auto exportButton =
    fuii::BeginButton(&exportClicked)
      .Enabled(mAcceptedPrivacyWarning)
      .Styled(fui::Style().FlexDirection(fui::FlexDirection::Row).Gap(8.f))
      .Scoped();
  fuii::FontIcon("\ue792").Styled(fui::Style().AlignSelf(fui::Align::Center));
  fuii::Label("Save as...");
  if (exportClicked) {
    ExportDebugInformation(window);
  }
}

void HelpPage::CopyVersionData(const HWND w) {
  const auto utf16 = Win32::UTF8::to_wide(mVersionData);
  if (!utf16) {
    return;
  }

  const auto byteCount = (utf16->size() + 1) * sizeof(wchar_t);
  wil::unique_hglobal_string global {
    static_cast<wchar_t*>(GlobalAlloc(GMEM_MOVEABLE, byteCount))};
  if (!global) {
    return;
  }

  {
    const auto lock = wil::unique_hglobal_locked {global.get()};
    if (!lock) {
      return;
    }
    std::memcpy(lock.get(), utf16->c_str(), byteCount);
  }

  const auto clipboard = wil::open_clipboard(w);
  if (!(clipboard && EmptyClipboard())) {
    return;
  }

  if (SetClipboardData(CF_UNICODETEXT, global.get())) {
    // SetClipboardData transferred ownership; don't free it
    global.release();
  }
}
void HelpPage::ExportDebugInformation(HWND window) {
  constexpr winrt::guid thisCall {
    0x02308bd3,
    0x2b00,
    0x4b7c,
    {0x84, 0xa8, 0x61, 0xfc, 0xcd, 0xb7, 0xe5, 0x42}};

  FilePicker picker(window);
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
    return;
  }
  const auto zipPath = *maybePath;
  const scope_exit openWhenDone(
    [zipPath]() { Filesystem::OpenExplorerWithSelectedFile(zipPath); });

  DebugInformation::Export(zipPath, mKneeboard);
}

void HelpPage::Tick(FredEmmott::GUI::Window& w) {
  const auto window = w.GetNativeHandle().mValue;

  const auto scrollView = fuii::BeginVScrollView().Scoped();
  const auto layout =
    fuii::BeginVStackPanel()
      .Styled(fui::Style().Margin(12.f).Gap(12.f).FlexGrow(1.f))
      .Scoped();

  fuii::Label("Help and support").Title();
  Tick_HelpAndSupport();
  fuii::Label("About").Title();
  Tick_VersionAndBuild(window);
  Tick_Licenses();
  Tick_DebugInformation(window);
}

}// namespace OpenKneeboard::FUIApp
