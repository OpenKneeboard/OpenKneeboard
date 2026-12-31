// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#include "SettingsPage.hpp"

#include <FredEmmott/GUI.hpp>

namespace fui = FredEmmott::GUI;
namespace fuii = fui::Immediate;

namespace OpenKneeboard::FUIApp {

namespace {

[[nodiscard]]
bool SubpageButton(
  const std::string_view glyph,
  const std::string_view title,
  const std::string_view text,
  const fuii::ID id = fuii::ID {std::source_location::current()}) {
  using namespace fui::StaticTheme;

  // TODO: add a "ButtonBase" to FUI
  static constexpr fui::LiteralStyleClass ButtonBaseStyleClass {
    "OKB/ButtonBase"};
  const auto button =
    FredEmmott::GUI_detail::immediate_detail::BeginWidget<fui::Widgets::Button>(
      id, ButtonBaseStyleClass, fui::ImmutableStyle {}, fui::StyleClasses {});
  const auto endButton =
    scope_exit {&FredEmmott::GUI_detail::immediate_detail::EndWidget<>};

  const auto card = fuii::BeginCard()
                      .Styled(
                        fui::Style()
                          .Height(96.f)
                          .Width(360.f)
                          .Padding(12.f)
                          .BorderWidth(1.f)
                          .BorderColor(CardStrokeColorDefaultBrush)
                          .Cursor(fui::Cursor::Pointer))
                      .Scoped();

  {
    const auto iconBox =
      fuii::BeginVStackPanel()
        .Styled(
          fui::Style()
            .AlignItems(fui::Align::Center)
            .JustifyContent(fui::Justify::Center)
            .BackgroundColor(SolidBackgroundFillColorSecondaryBrush)
            .BorderRadius(8.f)
            .Width(72.f)
            .Height(72.f))
        .Scoped();
    fuii::FontIcon(glyph).TitleLarge().Styled(
      fui::Style().AlignSelf(fui::Align::Center));
  }

  const auto inner =
    fuii::BeginVStackPanel()
      .Styled(
        fui::Style().MarginLeft(8.f).FlexGrow(1.f).FlexShrink(1.f).Gap(4.f))
      .Scoped();

  fuii::Label(title).BodyStrong();
  fuii::TextBlock(text).Caption().Styled(
    fui::Style().Color(TextFillColorSecondaryBrush));

  return button->ConsumeWasActivated();
}

}// namespace

ViewKeys::Settings SettingsPage::Tick() {
  using Target = ViewKeys::Settings;

  const auto layout = fuii::BeginHStackPanel()
                        .Styled(
                          fui::Style().Margin(16.f).Gap(8.f)
                          /* TODO: FUI Update .FlexWrap(fui::FlexWrap::Wrap) */)
                        .Scoped();

  if (
    SubpageButton(
      "\uf571",
      "Tabs",
      "Add, remove, and re-order sections in your kneeboard.")) {
    return Target::Tabs;
  }

  if (
    SubpageButton(
      "\uf119",
      "Virtual Reality",
      "Adjust how OpenKneeboard appears in games and applications when using a "
      "virtual reality headset.")) {
    return Target::VirtualReality;
  }

  if (
    SubpageButton(
      "\ue961",
      "Input",
      "Control your kneeboard with your keyboard, joystick, or graphics tablet "
      "buttons.")) {
    return Target::Input;
  }

  if (
    SubpageButton(
      "\ue9e9", "Advanced", "Advanced features and behavior tweaks.")) {
    return Target::Advanced;
  }

  return Target::Root;
}

}// namespace OpenKneeboard::FUIApp
