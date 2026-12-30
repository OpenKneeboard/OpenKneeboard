// OpenKneeboard
//
// Copyright (c) 2025 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once

#include "ISelectableToolbarItem.hpp"

#include <OpenKneeboard/task.hpp>

namespace OpenKneeboard {

class IExecutableToolbarItem : public virtual ISelectableToolbarItem {
 public:
  ~IExecutableToolbarItem() override = default;
  virtual task<void> Execute() = 0;
};

}// namespace OpenKneeboard
