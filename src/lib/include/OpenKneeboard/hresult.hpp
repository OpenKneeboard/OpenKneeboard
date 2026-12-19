// OpenKneeboard
//
// Copyright (c) 2025 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once

#include <OpenKneeboard/dprint.hpp>

#include <shims/winrt/base.h>

#include <format>

namespace OpenKneeboard {

inline void check_hresult(const HRESULT code WINRT_IMPL_SOURCE_LOCATION_ARGS) {
  if (FAILED(code)) [[unlikely]] {
    dprint.Warning(
      "HRESULT 0x{:08X} at {}:{} in {}",
      code,
      sourceInformation.line(),
      sourceInformation.file_name() ? sourceInformation.file_name()
                                    : "[nullptr]",
      sourceInformation.function_name() ? sourceInformation.function_name()
                                        : "[nullptr]");
    winrt::throw_hresult(code WINRT_IMPL_SOURCE_LOCATION_FORWARD);
  }
}

}// namespace OpenKneeboard
