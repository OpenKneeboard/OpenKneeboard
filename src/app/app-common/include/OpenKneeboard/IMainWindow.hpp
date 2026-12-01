// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once

#include <OpenKneeboard/task.hpp>

#include <Windows.h>

namespace OpenKneeboard {

struct IMainWindow {
  virtual ~IMainWindow() = default;
  virtual HWND GetWindowHandle() const noexcept = 0;
  virtual task<void> RenderContent() = 0;
};

}// namespace OpenKneeboard
