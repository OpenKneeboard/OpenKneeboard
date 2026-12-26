// OpenKneeboard
//
// Copyright (c) 2025 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once

#include <OpenKneeboard/Events.hpp>

namespace OpenKneeboard {

class IToolbarItem {
 public:
  struct RuntimeID final : UniqueIDBase<RuntimeID> {};
  virtual ~IToolbarItem();

  Event<> evStateChangedEvent;

  [[nodiscard]]
  RuntimeID GetRuntimeID() const noexcept {
    return mID;
  }

 private:
  RuntimeID mID;
};

}// namespace OpenKneeboard
