// OpenKneeboard
//
// Copyright (c) 2025 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once

#include <OpenKneeboard/Geometry2D.hpp>

#include <Windows.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <dxgi1_6.h>

namespace OpenKneeboard {

struct MonitorInformation {
  static std::vector<MonitorInformation> GetAll();
  static std::optional<MonitorInformation> GetBestMatch(
    const MonitorInformation&);

  RECT Adopt(const MonitorInformation&, const RECT&) const;

  HMONITOR mHandle {};
  LUID mAdapterLUID {};
  size_t mAdapterOutputIndex {};

  std::string mMake;
  std::string mModel;
  std::string mSerialNumber;
  std::string mGdiDeviceName;
  std::string mFriendlyName;

  Geometry2D::Rect<int32_t> mDesktopArea {};
  Geometry2D::Rect<int32_t> mWorkArea {};
  uint16_t mDpiX {96};
  uint16_t mDpiY {96};

  bool mHDR {};
  std::optional<float> mSDRWhiteLevelInNits;
  std::optional<Geometry2D::Point<float>> mWhitePoint;

  bool mSupportsOverlays {};
};

}// namespace OpenKneeboard
