// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.

#include "OpenKneeboard/DXResources.hpp"

#include <OpenKneeboard/Elevation.hpp>
#include <OpenKneeboard/EnvironmentCheck.hpp>

#include <OpenKneeboard/config.hpp>
#include <OpenKneeboard/utf8.hpp>

#include <Windows.h>
#include <shlobj_core.h>

#include <wil/registry.h>

#include <felly/numeric_cast.hpp>

#include <expected>
#include <format>

namespace OpenKneeboard {

using Result = EnvironmentCheck::Result;

namespace {

enum class Environment {
  Wine,
  Windows,
};

EnvironmentCheck CheckWine() {
  const auto isWine = static_cast<bool>(
    GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version"));
  if (!isWine) {
    return {
      .mResult = Result::Pass,
      .mTitle = "Wine",
      .mDetails = "Not running under Wine",
    };
  }
  return {
    .mResult = Result::Warning,
    .mTitle = "Wine",
    .mDetails =
      "Wine detected; this is unsupported, and some safety checks have been "
      "disabled.",
  };
}

EnvironmentCheck CheckOSVersion(const Environment env) {
  static constexpr auto Title = "Windows version";
  static constexpr auto MinimumMajorVersion = 10;

  if (env == Environment::Wine) {
    return {
      .mResult = Result::Skipped,
      .mTitle = Title,
      .mDetails = "Wine detected.",
    };
  }

  OSVERSIONINFOEXA osVersion {sizeof(OSVERSIONINFOEXA)};

  if (!GetVersionExA(reinterpret_cast<OSVERSIONINFOA*>(&osVersion))) {
    return {
      .mResult = Result::Fatal,
      .mTitle = Title,
      .mDetails = std::format("GetVersionExA failed: {}", GetLastError()),
    };
  }

  const auto humanMajorVersion =
    ((osVersion.dwMajorVersion == 10) && (osVersion.dwBuildNumber >= 22'000))
    ? 11
    : osVersion.dwMajorVersion;

  if (humanMajorVersion < MinimumMajorVersion) {
    return {
      .mResult = Result::Warning,
      .mTitle = Title,
      .mDetails = std::format(
        "Windows {} is too old to run OpenKneeboard. If you are running "
        "Windows {} or newer, turn off 'Compatibility Mode' in the shortcut "
        "properties.",
        humanMajorVersion,
        MinimumMajorVersion),
    };
  }

  const auto numericVersion = std::format(
    "v{}.{}.{}",
    osVersion.dwMajorVersion,
    osVersion.dwMinorVersion,
    osVersion.dwBuildNumber);

  DWORD productType {};
  if (!GetProductInfo(
        osVersion.dwMajorVersion,
        osVersion.dwMinorVersion,
        osVersion.wServicePackMajor,
        osVersion.wServicePackMinor,
        &productType)) {
    return {
      .mResult = Result::Warning,
      .mTitle = Title,
      .mDetails = std::format(
        "Fetching the OS edition via `GetProductInfo()` on Windows {} failed: "
        "{}",
        numericVersion,
        GetLastError()),
    };
  }

  switch (productType) {
    case PRODUCT_CORE:
      return {
        .mResult = Result::Pass,
        .mTitle = Title,
        .mDetails =
          std::format("Windows {} Home {}", humanMajorVersion, numericVersion),
      };
    case PRODUCT_PROFESSIONAL:
      return {
        .mResult = Result::Pass,
        .mTitle = Title,
        .mDetails =
          std::format("Windows {} Pro {}", humanMajorVersion, numericVersion),
      };
    default:
      return {
        .mResult = Result::Warning,
        .mTitle = Title,
        .mDetails = std::format(
          "Windows {} {} - unsupported edition {:#010x}",
          humanMajorVersion,
          numericVersion,
          productType),
      };
  }
}

EnvironmentCheck CheckElevation(const Environment env) {
  static constexpr auto Title = "Elevation";
  if (env == Environment::Wine) {
    return {
      .mResult = Result::Skipped,
      .mTitle = Title,
      .mDetails = "Check is not supported under Wine",
    };
  }

  if (IsElevated()) {
    return {
      .mResult = Result::Fatal,
      .mTitle = Title,
      .mDetails = "OpenKneeboard can not be ran as administrator.",
    };
  }

  return {
    .mResult = Result::Pass,
    .mTitle = Title,
    .mDetails = "Process is not elevated",
  };
}

void MarkUACAsDisabled() {
  std::ignore = wil::reg::set_value_dword_nothrow(
    HKEY_LOCAL_MACHINE, Config::RegistrySubKey, L"UacWasPreviouslyDisabled", 1);
}

EnvironmentCheck CheckUAC(const Environment env) {
  static constexpr auto Title = "User Account Control (UAC)";

  if (env == Environment::Wine) {
    return {
      .mResult = Result::Skipped,
      .mTitle = Title,
      .mDetails = "Wine detected.",
    };
  }

  wil::unique_hkey hkey;
  if (
    const auto hr = wil::reg::open_unique_key_nothrow(
      HKEY_LOCAL_MACHINE,
      L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Policies\\System",
      hkey);
    hr != ERROR_SUCCESS) {
    return {
      .mResult = Result::Warning,
      .mTitle = Title,
      .mDetails = "Failed to open system policies registry key.",
    };
  }

  const auto enableLua =
    wil::reg::try_get_value_dword(hkey.get(), L"EnableLUA").value_or(0);

  if (enableLua != 1) {
    MarkUACAsDisabled();
    return {
      .mResult = Result::Fatal,
      .mTitle = Title,
      .mDetails = "OpenKneeboard can not be ran with UAC disabled.",
    };
  }

  const auto cpba =
    wil::reg::try_get_value_dword(hkey.get(), L"ConsentPromptBehaviorAdmin")
      .value_or(0);

  if (cpba < 1 || cpba > 5) {
    MarkUACAsDisabled();
    return {
      .mResult = Result::Fatal,
      .mTitle = Title,
      .mDetails = std::format(
        "OpenKneeboard can not be ran without functional UAC. UAC is enabled, "
        "but ConsentPromptBehaviorAdmin is set to {}; try changing the UAC "
        "level to any value except fully off, then changing it back.",
        cpba),
    };
  }
  if (
    wil::reg::try_get_value_dword(
      HKEY_LOCAL_MACHINE, Config::RegistrySubKey, L"UacWasPreviouslyDisabled")
      .value_or(0)) {
    return {
      .mResult = Result::Warning,
      .mTitle = Title,
      .mDetails = "UAC was previously disabled, but is currently enabled.",
    };
  }

  return {
    .mResult = Result::Pass,
    .mTitle = Title,
    .mDetails = "UAC is enabled",
  };
}

EnvironmentCheck CheckCodePage() {
  static constexpr auto Title = "Code Page";

  CPINFOEXA processCodePage {};
  GetCPInfoExA(CP_ACP, 0, &processCodePage);

  if (processCodePage.CodePage != CP_UTF8) {
    return {
      .mResult = Result::Fatal,
      .mTitle = Title,
      .mDetails = std::format(
        "The process code page is {}; UTF-8 ({}) is required.",
        processCodePage.CodePage,
        CP_UTF8),
    };
  }

  DWORD systemCodePage {}, userCodePage {};
  GetLocaleInfoW(
    LOCALE_SYSTEM_DEFAULT,
    LOCALE_IDEFAULTCODEPAGE | LOCALE_RETURN_NUMBER,
    reinterpret_cast<LPWSTR>(&systemCodePage),
    sizeof(systemCodePage));
  GetLocaleInfoW(
    LOCALE_USER_DEFAULT,
    LOCALE_IDEFAULTCODEPAGE | LOCALE_RETURN_NUMBER,
    reinterpret_cast<LPWSTR>(&userCodePage),
    sizeof(userCodePage));

  CPINFOEXA scpInfo {}, ucpInfo {};
  GetCPInfoExA(systemCodePage, 0, &scpInfo);
  GetCPInfoExA(userCodePage, 0, &ucpInfo);

  return {
    .mResult = Result::Pass,
    .mTitle = Title,
    .mDetails = std::format(
      "process = {}, system = {}, user = {}",
      processCodePage.CodePageName,
      scpInfo.CodePageName,
      ucpInfo.CodePageName),
  };
}

std::expected<std::string, HRESULT> GetLocaleName(const LCID locale) {
  wchar_t buf[LOCALE_NAME_MAX_LENGTH];
  const auto count = LCIDToLocaleName(locale, buf, sizeof(buf), 0);
  if (count == 0) {
    return std::unexpected {HRESULT_FROM_WIN32(GetLastError())};
  }

  return to_utf8(
    std::wstring_view {buf, felly::numeric_cast<size_t>(count - 1)});
}

EnvironmentCheck CheckLocale() {
  static constexpr auto Title = "Locale";
  static constexpr auto Failure = Result::Warning;

  const auto system = GetLocaleName(LOCALE_SYSTEM_DEFAULT);
  const auto user = GetLocaleName(LOCALE_USER_DEFAULT);
  if (!system) {
    return {
      .mResult = Failure,
      .mTitle = Title,
      .mDetails =
        std::format("Failed to retrieve system locale: {}", system.error()),
    };
  }

  if (!user) {
    return {
      .mResult = Failure,
      .mTitle = Title,
      .mDetails =
        std::format("Failed to retrieve user locale: {}", user.error()),
    };
  }

  return {
    .mResult = Result::Info,
    .mTitle = Title,
    .mDetails =
      std::format("system = {}, user = {}", system.value(), user.value()),
  };
}

EnvironmentCheck CheckSavedGames() {
  static constexpr auto Title = "Saved Games";
  wil::unique_cotaskmem_ptr<wchar_t> buf;
  const auto hr = SHGetKnownFolderPath(
    FOLDERID_SavedGames, KF_FLAG_CREATE, NULL, std::out_ptr(buf));
  if (FAILED(hr)) {
    return {
      .mResult = Result::Fatal,
      .mTitle = Title,
      .mDetails = std::format(
        "Windows was unable to find your 'Saved Games' folder; "
        "SHGetKnownFolderPath() returned {}",
        hr),
    };
  }
  return {
    .mResult = Result::Pass,
    .mTitle = Title,
    .mDetails = to_utf8(buf.get()),
  };
}

EnvironmentCheck CheckRAM() {
  uint64_t totalMemoryKB {0};
  GetPhysicallyInstalledSystemMemory(&totalMemoryKB);
  return {
    .mResult = Result::Info,
    .mTitle = "RAM",
    .mDetails = std::format("{} MiB", totalMemoryKB / 1024),
  };
}

EnvironmentCheck CheckD3D11() {
  static constexpr auto Title = "Direct3D 11";
  try {
    std::ignore = D3D11Resources();
    return {
      .mResult = Result::Pass,
      .mTitle = Title,
    };
  } catch (const std::exception& e) {
    return {
      .mResult = Result::Fatal,
      .mTitle = Title,
      .mDetails = std::format(
        "Direct3D 11 is not usable: {}\n\nSee "
        "https://go.openkneeboard.com/d3d11-unusable",
        e.what()),
    };
  }
}

}// namespace

std::vector<EnvironmentCheck> EnvironmentCheck::GetAll() {
  const auto wine = CheckWine();
  const auto environment =
    (wine.mResult == Result::Pass) ? Environment::Windows : Environment::Wine;

  return {
    wine,
    CheckOSVersion(environment),

    CheckUAC(environment),
    CheckElevation(environment),

    CheckCodePage(),
    CheckLocale(),

    CheckSavedGames(),
    CheckRAM(),

    CheckD3D11(),
  };
}

}// namespace OpenKneeboard
