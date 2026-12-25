// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.

#include "HelpPage.hpp"

#include "OpenKneeboard/DebugInformation.hpp"
#include "OpenKneeboard/LaunchURI.hpp"
#include "OpenKneeboard/WinMain.hpp"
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

}// namespace

HelpPage::HelpPage() {
  mVersionData = DebugInformation::GetHumanReadableVersionInformation();
}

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
void HelpPage::Tick_VersionAndBuild() { /* TODO */ }
void HelpPage::Tick_Licenses() { /* TODO */ }
void HelpPage::Tick_DebugInformation() { /* TODO */ }

void HelpPage::Tick() {
  const auto layout = fuii::BeginVStackPanel()
                        .Styled(fui::Style().Margin(12.f).Gap(12.f))
                        .Scoped();

  fuii::Label("Help and support").Title();
  Tick_HelpAndSupport();

  fuii::Label("About").Title();
  Tick_VersionAndBuild();
  Tick_Licenses();
  Tick_DebugInformation();
}

}// namespace OpenKneeboard::FUIApp
