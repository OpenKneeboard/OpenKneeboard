// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once

#include "OpenKneeboard/audited_ptr.hpp"

#include <OpenKneeboard/DXResources.hpp>
#include <OpenKneeboard/TroubleshootingStore.hpp>

#include <OpenKneeboard/task.hpp>

#include <functional>
#include <memory>

namespace OpenKneeboard {

using GUIMain = std::move_only_function<task<int>(audited_ptr<KneeboardState>)>;
[[nodiscard]]
int WinMain(HINSTANCE, GUIMain);

void JoinTask(task<void> task);

}// namespace OpenKneeboard
