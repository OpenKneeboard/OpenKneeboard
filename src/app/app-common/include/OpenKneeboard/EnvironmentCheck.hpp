// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once

#include <string>
#include <vector>

namespace OpenKneeboard {

struct EnvironmentCheck {
  enum class Result {
    Pass,
    Info,// Neither pass nor fail
    Skipped,
    Warning,
    Fatal,
  };

  Result mResult {Result::Fatal};
  std::string mTitle;
  std::string mDetails;

  [[nodiscard]]
  static std::vector<EnvironmentCheck> GetAll();
};

}// namespace OpenKneeboard
