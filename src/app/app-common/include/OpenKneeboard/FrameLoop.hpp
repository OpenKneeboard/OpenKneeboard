// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once

#include <OpenKneeboard/task.hpp>

#include <stop_token>

namespace OpenKneeboard {
class KneeboardState;

task<void> FrameLoop(KneeboardState&, std::stop_token);

}// namespace OpenKneeboard
