// OpenKneeboard
//
// Copyright (c) 2025 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once

#include <OpenKneeboard/MonitorInformation.hpp>
#include <OpenKneeboard/UISettings.hpp>

#include <OpenKneeboard/json_fwd.hpp>

#include <shims/optional>

#include <Windows.h>

#include <filesystem>

namespace OpenKneeboard {

struct AutoUpdateSettings final {
  static constexpr std::string_view StableChannel {"stable"};
  static constexpr std::string_view PreviewChannel {"preview"};

  uint64_t mDisabledUntil {0};
  std::string mSkipVersion {};
  std::string mChannel {StableChannel};

  struct Testing final {
    std::string mBaseURI {};
    std::string mFakeCurrentVersion {};
    std::string mFakeUpdateVersion {};
    bool mAlwaysCheck {false};

    constexpr bool operator==(const Testing&) const noexcept = default;
  };

  Testing mTesting {};

  constexpr bool operator==(const AutoUpdateSettings&) const noexcept = default;
};

struct AppSettings final {
  struct WindowPosition {
    // Window/Monitor positions can be negative if a secondary monitor is to the
    // left of or above the primary
    using Rect = Geometry2D::Rect<int32_t>;

    struct Monitor {
      std::string mDeviceName;

      std::string mMake;
      std::string mModel;
      std::string mSerialNumber;

      Rect mDesktopArea {};
      Rect mWorkArea {};

      uint16_t mDpiX {};
      uint16_t mDpiY {};

      constexpr bool operator==(const Monitor&) const noexcept = default;
      operator MonitorInformation() const noexcept;
    };

    Monitor mMonitor {};

    WINDOWPLACEMENT mPlacement {sizeof(WINDOWPLACEMENT)};

    constexpr WindowPosition() = default;
    explicit WindowPosition(HWND);
    void Restore(HWND) const;

    constexpr bool operator==(const WindowPosition& rhs) const noexcept {
      if (mMonitor != rhs.mMonitor) {
        return false;
      }
      const auto& lp = mPlacement;
      const auto& rp = rhs.mPlacement;

      if ((lp.flags != rp.flags) || (lp.showCmd != rp.showCmd)) {
        return false;
      }

      const auto [l1, l2, l3, l4] = lp.rcNormalPosition;
      const auto [r1, r2, r3, r4] = rp.rcNormalPosition;
      return (l1 == r1) && (l2 == r2) && (l3 == r3) && (l4 == r4);
    }
  };
  std::optional<WindowPosition> mWindowPosition;
  AutoUpdateSettings mAutoUpdate {};
  std::string mLastRunVersion;
  bool mAlwaysShowDeveloperTools {false};

  struct Deprecated {
    struct DualKneeboardSettings final {
      bool mEnabled = false;
      constexpr bool operator==(const DualKneeboardSettings&) const noexcept =
        default;
    };
    DualKneeboardSettings mDualKneeboards {};

    constexpr bool operator==(const Deprecated&) const noexcept = default;
  };
  Deprecated mDeprecated;

  bool operator==(const AppSettings&) const noexcept = default;
};

OPENKNEEBOARD_DECLARE_SPARSE_JSON(AppSettings);

}// namespace OpenKneeboard
