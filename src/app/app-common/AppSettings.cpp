// OpenKneeboard
//
// Copyright (c) 2025 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#include "OpenKneeboard/MonitorInformation.hpp"
#include "OpenKneeboard/hresult.hpp"

#include <OpenKneeboard/AppSettings.hpp>
#include <OpenKneeboard/Filesystem.hpp>

#include <OpenKneeboard/json/Geometry2D.hpp>

#include <OpenKneeboard/json.hpp>

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(RECT, left, top, right, bottom);

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(
  WINDOWPLACEMENT,
  flags,
  showCmd,
  rcNormalPosition);

namespace OpenKneeboard {

OPENKNEEBOARD_DEFINE_SPARSE_JSON(
  AutoUpdateSettings::Testing,
  mBaseURI,
  mFakeCurrentVersion,
  mFakeUpdateVersion,
  mAlwaysCheck)
OPENKNEEBOARD_DEFINE_SPARSE_JSON(
  AutoUpdateSettings,
  mDisabledUntil,
  mSkipVersion,
  mChannel,
  mTesting)

OPENKNEEBOARD_DEFINE_SPARSE_JSON(
  AppSettings::Deprecated::DualKneeboardSettings,
  mEnabled)

OPENKNEEBOARD_DEFINE_JSON(
  AppSettings::WindowPosition::Monitor,
  mDeviceName,
  mMake,
  mModel,
  mSerialNumber,
  mDesktopArea,
  mWorkArea,
  mDpiX,
  mDpiY);

OPENKNEEBOARD_DEFINE_JSON(AppSettings::WindowPosition, mMonitor, mPlacement);

template <>
void from_json_postprocess<AppSettings>(
  const nlohmann::json& j,
  AppSettings& v) {
  ///// Special handling /////
  if (j.contains("WindowPositionV3")) {
    v.mWindowPosition.emplace(
      j.at("WindowPositionV3").get<AppSettings::WindowPosition>());
  }

  if (j.contains("DualKneeboards")) {
    from_json(j.at("DualKneeboards"), v.mDeprecated.mDualKneeboards);
  }

  ///// Backwards compatibility /////
  if (j.contains("AutoUpdate")) {
    auto au = j.at("AutoUpdate");
    if (au.value<bool>("HaveUsedPrereleases", false)) {
      v.mAutoUpdate.mChannel = AutoUpdateSettings::PreviewChannel;
    }
  }
}

template <>
void to_json_postprocess<AppSettings>(
  nlohmann::json& j,
  const AppSettings& /*parent_v*/,
  const AppSettings& v) {
  ///// Special handling /////
  if (v.mWindowPosition) {
    j["WindowPositionV3"] = *v.mWindowPosition;
  } else if (j.contains("WindowPositionV3")) {
    j.erase("WindowPositionV3");
  }
}

// mWindowRect is handled by `*_json_postprocess` functions above
OPENKNEEBOARD_DEFINE_SPARSE_JSON(
  AppSettings,
  mAutoUpdate,
  mLastRunVersion,
  mAlwaysShowDeveloperTools)

AppSettings::WindowPosition::Monitor::operator MonitorInformation()
  const noexcept {
  return {
    .mMake = mMake,
    .mModel = mModel,
    .mSerialNumber = mSerialNumber,
    .mGdiDeviceName = mDeviceName,
    .mDesktopArea = mDesktopArea,
    .mWorkArea = mWorkArea,
    .mDpiX = mDpiX,
    .mDpiY = mDpiY,
  };
}
AppSettings::WindowPosition::WindowPosition(const HWND hwnd) {
  const auto monitors = MonitorInformation::GetAll();
  const auto monitor = std::ranges::find(
    monitors,
    MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST),
    &MonitorInformation::mHandle);
  mMonitor = {
    .mDeviceName = monitor->mGdiDeviceName,

    .mMake = monitor->mMake,
    .mModel = monitor->mModel,
    .mSerialNumber = monitor->mSerialNumber,

    .mDesktopArea = monitor->mDesktopArea,
    .mWorkArea = monitor->mWorkArea,
    .mDpiX = monitor->mDpiX,
    .mDpiY = monitor->mDpiY,
  };

  GetWindowPlacement(hwnd, &mPlacement);
}

void AppSettings::WindowPosition::Restore(HWND) const {}

}// namespace OpenKneeboard
