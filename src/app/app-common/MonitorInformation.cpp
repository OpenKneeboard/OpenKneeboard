// OpenKneeboard
//
// Copyright (c) 2025 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#include <OpenKneeboard/MonitorInformation.hpp>
#include <OpenKneeboard/Win32.hpp>

#include <OpenKneeboard/utf8.hpp>

#include <winrt/base.h>

#include <wil/com.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <format>
#include <limits>
#include <string_view>

#include <shellscalingapi.h>

namespace OpenKneeboard {
namespace {

template <std::size_t N>
std::wstring_view buffer_view(const wchar_t (&buffer)[N]) noexcept {
  return {
    buffer,
    wcsnlen_s(buffer, N),
  };
}

BOOL CALLBACK
EnumerateMonitor(HMONITOR monitor, HDC, LPRECT, LPARAM data) noexcept {
  auto& monitors = *reinterpret_cast<std::vector<MonitorInformation>*>(data);
  try {
    MONITORINFOEXW info {};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info)) {
      return TRUE;
    }
    monitors.push_back(
      MonitorInformation {
        .mMonitor = monitor,
        .mGdiDeviceName = to_utf8(buffer_view(info.szDevice)),
        .mDesktopCoordinates =
          {
            Geometry2D::Point {
              static_cast<int32_t>(info.rcMonitor.left),
              static_cast<int32_t>(info.rcMonitor.top),
            },
            Geometry2D::Size {
              static_cast<int32_t>(info.rcMonitor.right - info.rcMonitor.left),
              static_cast<int32_t>(info.rcMonitor.bottom - info.rcMonitor.top),
            },
          },
        .mWorkAreaCoordinates =
          {
            Geometry2D::Point {
              static_cast<int32_t>(info.rcWork.left),
              static_cast<int32_t>(info.rcWork.top),
            },
            Geometry2D::Size {
              static_cast<int32_t>(info.rcWork.right - info.rcWork.left),
              static_cast<int32_t>(info.rcWork.bottom - info.rcWork.top),
            },
          },
      });
  } catch (...) {
    return FALSE;
  }
  return TRUE;
}

std::vector<DISPLAYCONFIG_PATH_INFO> GetActiveDisplayPaths() {
  for (int attempt = 0; attempt < 3; ++attempt) {
    UINT32 pathCount {};
    UINT32 modeCount {};
    if (
      GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount)
      != ERROR_SUCCESS) {
      return {};
    }

    std::vector<DISPLAYCONFIG_PATH_INFO> paths(pathCount);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
    const auto status = QueryDisplayConfig(
      QDC_ONLY_ACTIVE_PATHS,
      &pathCount,
      paths.data(),
      &modeCount,
      modes.data(),
      nullptr);
    if (status == ERROR_INSUFFICIENT_BUFFER) {
      continue;
    }
    if (status != ERROR_SUCCESS) {
      return {};
    }
    paths.resize(pathCount);
    return paths;
  }
  return {};
}

void SetDisplayNamesAndHDR(
  std::vector<MonitorInformation>& monitors,
  const std::vector<DISPLAYCONFIG_PATH_INFO>& paths) {
  for (const auto& path: paths) {
    DISPLAYCONFIG_SOURCE_DEVICE_NAME sourceName {};
    sourceName.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
    sourceName.header.size = sizeof(sourceName);
    sourceName.header.adapterId = path.sourceInfo.adapterId;
    sourceName.header.id = path.sourceInfo.id;
    if (DisplayConfigGetDeviceInfo(&sourceName.header) != ERROR_SUCCESS) {
      continue;
    }

    DISPLAYCONFIG_TARGET_DEVICE_NAME targetName {};
    targetName.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
    targetName.header.size = sizeof(targetName);
    targetName.header.adapterId = path.targetInfo.adapterId;
    targetName.header.id = path.targetInfo.id;
    const bool haveTargetName =
      DisplayConfigGetDeviceInfo(&targetName.header) == ERROR_SUCCESS;

    DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO advancedColorInfo {};
    advancedColorInfo.header.type =
      DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO;
    advancedColorInfo.header.size = sizeof(advancedColorInfo);
    advancedColorInfo.header.adapterId = path.targetInfo.adapterId;
    advancedColorInfo.header.id = path.targetInfo.id;
    const bool haveAdvancedColorInfo =
      DisplayConfigGetDeviceInfo(&advancedColorInfo.header) == ERROR_SUCCESS;

    DISPLAYCONFIG_SDR_WHITE_LEVEL sdrWhiteLevel {};
    sdrWhiteLevel.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SDR_WHITE_LEVEL;
    sdrWhiteLevel.header.size = sizeof(sdrWhiteLevel);
    sdrWhiteLevel.header.adapterId = path.targetInfo.adapterId;
    sdrWhiteLevel.header.id = path.targetInfo.id;
    const bool haveSDRWhiteLevel =
      DisplayConfigGetDeviceInfo(&sdrWhiteLevel.header) == ERROR_SUCCESS;

    const auto gdiDeviceName =
      to_utf8(buffer_view(sourceName.viewGdiDeviceName));
    for (auto& monitor: monitors) {
      if (monitor.mGdiDeviceName != gdiDeviceName) {
        continue;
      }
      if (haveTargetName) {
        monitor.mFriendlyName =
          to_utf8(buffer_view(targetName.monitorFriendlyDeviceName));
      }
      if (haveAdvancedColorInfo) {
        monitor.mHDR = advancedColorInfo.advancedColorEnabled;
      }
      if (haveSDRWhiteLevel && sdrWhiteLevel.SDRWhiteLevel > 0) {
        monitor.mSDRWhiteLevelInNits =
          static_cast<float>(sdrWhiteLevel.SDRWhiteLevel) / 1000.0f * 80.0f;
      }
    }
  }
}

std::string ReadEDIDText(const std::span<const uint8_t> edid) {
  const auto maxLen = std::min<std::size_t>(edid.size(), 13);
  std::string result;
  result.reserve(maxLen);
  for (const auto value: edid.subspan(0, maxLen)) {
    if (value == 0 || value == '\n' || value == '\r') {
      break;
    }
    if (value >= 0x20 && value <= 0x7e) {
      result.push_back(static_cast<char>(value));
    }
  }
  while (!result.empty() && result.back() == ' ') {
    result.pop_back();
  }
  return result;
}

std::vector<uint8_t> ReadEDID(std::wstring_view monitorDevicePath) {
  constexpr std::wstring_view devicePathPrefix {L"DISPLAY#"};
  const auto prefixOffset = monitorDevicePath.find(devicePathPrefix);
  if (prefixOffset == std::wstring_view::npos) {
    return {};
  }
  const auto hardwareIDStart = prefixOffset + devicePathPrefix.size();
  const auto hardwareIDEnd = monitorDevicePath.find(L'#', hardwareIDStart);
  if (hardwareIDEnd == std::wstring_view::npos) {
    return {};
  }
  const auto instanceIDStart = hardwareIDEnd + 1;
  const auto instanceIDEnd = monitorDevicePath.find(L'#', instanceIDStart);
  if (instanceIDEnd == std::wstring_view::npos) {
    return {};
  }

  const auto keyPath = std::format(
    L"SYSTEM\\CurrentControlSet\\Enum\\DISPLAY\\{}\\{}\\Device Parameters",
    monitorDevicePath.substr(hardwareIDStart, hardwareIDEnd - hardwareIDStart),
    monitorDevicePath.substr(instanceIDStart, instanceIDEnd - instanceIDStart));

  wil::unique_hkey key {};
  if (
    RegOpenKeyExW(
      HKEY_LOCAL_MACHINE, keyPath.c_str(), 0, KEY_QUERY_VALUE, key.put())
    != ERROR_SUCCESS) {
    return {};
  }
  DWORD size {};
  auto status =
    RegQueryValueExW(key.get(), L"EDID", nullptr, nullptr, nullptr, &size);
  if (status != ERROR_SUCCESS || size < 128) {
    return {};
  }
  std::vector<uint8_t> edid(size);
  status =
    RegQueryValueExW(key.get(), L"EDID", nullptr, nullptr, edid.data(), &size);
  key.reset();

  if (status != ERROR_SUCCESS || size < 128) {
    return {};
  }
  edid.resize(size);
  return edid;
}

void SetEDIDProperties(
  MonitorInformation& monitor,
  std::wstring_view monitorDevicePath) {
  const auto edid = ReadEDID(monitorDevicePath);
  if (edid.size() < 128) {
    return;
  }

  const auto manufacturer =
    static_cast<uint16_t>((static_cast<uint16_t>(edid[8]) << 8) | edid[9]);
  for (int shift: {10, 5, 0}) {
    const auto letter = static_cast<uint8_t>((manufacturer >> shift) & 0x1f);
    if (letter < 1 || letter > 26) {
      monitor.mMake.clear();
      break;
    }
    monitor.mMake.push_back(static_cast<char>('A' + letter - 1));
  }

  for (size_t offset = 54; offset + 18 <= 126; offset += 18) {
    if (edid[offset] != 0 || edid[offset + 1] != 0 || edid[offset + 2] != 0) {
      continue;
    }
    switch (edid[offset + 3]) {
      case 0xfc:
        monitor.mModel = ReadEDIDText(std::span {edid}.subspan(offset + 5));
        break;
      case 0xff:// ASCII serial number
        monitor.mSerialNumber =
          ReadEDIDText(std::span {edid}.subspan(offset + 5));
        break;
      default:
        break;
    }
  }

  if (monitor.mSerialNumber.empty()) {
    // Fall back to binary serial number
    const auto serial = static_cast<uint32_t>(edid[12])
      | (static_cast<uint32_t>(edid[13]) << 8)
      | (static_cast<uint32_t>(edid[14]) << 16)
      | (static_cast<uint32_t>(edid[15]) << 24);
    if (serial != 0) {
      monitor.mSerialNumber = std::to_string(serial);
    }
  }
}

void SetFallbackNamesAndEDID(std::vector<MonitorInformation>& monitors) {
  for (auto& monitor: monitors) {
    DISPLAY_DEVICEW device {};
    device.cb = sizeof(device);
    std::wstring monitorDevicePath;
    const auto wideGdiDeviceName =
      Win32::UTF8::or_throw::to_wide(monitor.mGdiDeviceName);
    if (
      EnumDisplayDevicesW(
        wideGdiDeviceName.c_str(), 0, &device, EDD_GET_DEVICE_INTERFACE_NAME)) {
      if (monitor.mFriendlyName.empty()) {
        monitor.mFriendlyName = to_utf8(buffer_view(device.DeviceString));
      }
      monitorDevicePath = buffer_view(device.DeviceID);
    }
    SetEDIDProperties(monitor, monitorDevicePath);
    if (monitor.mModel.empty()) {
      monitor.mModel = monitor.mFriendlyName;
    }
  }
}

void SetDPI(MonitorInformation& monitor) {
  UINT dpiX {};
  UINT dpiY {};
  if (
    SUCCEEDED(
      GetDpiForMonitor(monitor.mMonitor, MDT_EFFECTIVE_DPI, &dpiX, &dpiY))) {
    if (
      dpiX <= std::numeric_limits<uint16_t>::max()
      && dpiY <= std::numeric_limits<uint16_t>::max()) {
      monitor.mDpiX = static_cast<uint16_t>(dpiX);
      monitor.mDpiY = static_cast<uint16_t>(dpiY);
    }
  }
}

void SetDXGIProperties(std::vector<MonitorInformation>& monitors) {
  wil::com_ptr<IDXGIFactory1> factory;
  if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.put())))) {
    return;
  }

  for (UINT adapterIndex = 0;; ++adapterIndex) {
    wil::com_ptr<IDXGIAdapter1> adapter;
    const auto adapterStatus =
      factory->EnumAdapters1(adapterIndex, adapter.put());
    if (adapterStatus == DXGI_ERROR_NOT_FOUND) {
      break;
    }
    if (FAILED(adapterStatus)) {
      continue;
    }

    DXGI_ADAPTER_DESC1 adapterDesc {};
    if (FAILED(adapter->GetDesc1(&adapterDesc))) {
      continue;
    }
    for (UINT outputIndex = 0;; ++outputIndex) {
      wil::com_ptr<IDXGIOutput> output;
      const auto outputStatus = adapter->EnumOutputs(outputIndex, output.put());
      if (outputStatus == DXGI_ERROR_NOT_FOUND) {
        break;
      }
      if (FAILED(outputStatus)) {
        continue;
      }
      DXGI_OUTPUT_DESC outputDesc {};
      if (FAILED(output->GetDesc(&outputDesc))) {
        continue;
      }

      const auto monitor = std::ranges::find(
        monitors, outputDesc.Monitor, &MonitorInformation::mMonitor);
      if (monitor == monitors.end()) {
        continue;
      }
      monitor->mAdapterLUID = adapterDesc.AdapterLuid;
      monitor->mAdapterOutputIndex = outputIndex;

      const auto output2 = output.try_query<IDXGIOutput2>();
      if (!output2) {
        continue;
      }
      monitor->mSupportsOverlays = output2->SupportsOverlays();

      const auto output6 = output.try_query<IDXGIOutput6>();
      if (!output6) {
        continue;
      }
      DXGI_OUTPUT_DESC1 outputDesc1 {};
      if (SUCCEEDED(output6->GetDesc1(&outputDesc1))) {
        monitor->mWhitePoint = Geometry2D::Point<float> {
          outputDesc1.WhitePoint[0],
          outputDesc1.WhitePoint[1],
        };
        monitor->mHDR = monitor->mHDR
          || outputDesc1.ColorSpace
            == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020
          || outputDesc1.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709;
      }
    }
  }
}

}// namespace

std::vector<MonitorInformation> MonitorInformation::GetAll() {
  std::vector<MonitorInformation> monitors;
  EnumDisplayMonitors(
    nullptr, nullptr, EnumerateMonitor, reinterpret_cast<LPARAM>(&monitors));

  const auto paths = GetActiveDisplayPaths();
  SetDisplayNamesAndHDR(monitors, paths);
  SetFallbackNamesAndEDID(monitors);
  for (auto& monitor: monitors) {
    SetDPI(monitor);
  }
  SetDXGIProperties(monitors);
  return monitors;
}

}// namespace OpenKneeboard
