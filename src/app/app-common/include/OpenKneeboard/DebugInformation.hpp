/*
 * OpenKneeboard
 *
 * Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
 *
 * This program is open source; see the LICENSE file in the root of the
 * OpenKneeboard repository.
 */
#pragma once

#include <filesystem>
#include <string>

namespace OpenKneeboard {
class KneeboardState;
}

namespace OpenKneeboard::DebugInformation {

std::string GetHumanReadableVersionInformation();

void Export(
  const std::filesystem::path& zipPath,
  const KneeboardState& kneeboard);

}// namespace OpenKneeboard::DebugInformation
