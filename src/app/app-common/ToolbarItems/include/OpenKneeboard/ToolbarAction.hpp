// OpenKneeboard
//
// Copyright (c) 2025 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once

#include "IExecutableToolbarItem.hpp"

#include <OpenKneeboard/Events.hpp>
#include <OpenKneeboard/ISelectableToolbarItem.hpp>

#include <OpenKneeboard/utf8.hpp>

#include <shims/winrt/base.h>

#include <winrt/Windows.Foundation.h>

namespace OpenKneeboard {

class ToolbarAction : public virtual IExecutableToolbarItem {
 public:
  ~ToolbarAction() override;

  std::string_view GetGlyph() const final;
  std::string_view GetLabel() const final;

 protected:
  ToolbarAction() = delete;
  ToolbarAction(std::string glyph, std::string label);

 private:
  std::string mGlyph;
  std::string mLabel;
};

}// namespace OpenKneeboard
