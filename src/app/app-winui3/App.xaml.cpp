// OpenKneeboard
//
// Copyright (c) 2025 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
// clang-format off
#include "pch.h"
#include "App.xaml.h"
// clang-format on

#include "Globals.h"
#include "MainWindow.xaml.h"

#include <OpenKneeboard/APIEvent.hpp>
#include <OpenKneeboard/ChromiumApp.hpp>
#include <OpenKneeboard/ChromiumWorker.hpp>
#include <OpenKneeboard/DebugPrivileges.hpp>
#include <OpenKneeboard/Elevation.hpp>
#include <OpenKneeboard/EnvironmentCheck.hpp>
#include <OpenKneeboard/Filesystem.hpp>
#include <OpenKneeboard/GetMainHWND.hpp>
#include <OpenKneeboard/KneeboardState.hpp>
#include <OpenKneeboard/OpenXRMode.hpp>
#include <OpenKneeboard/ProcessShutdownBlock.hpp>
#include <OpenKneeboard/RuntimeFiles.hpp>
#include <OpenKneeboard/SHM.hpp>
#include <OpenKneeboard/TroubleshootingStore.hpp>
#include <OpenKneeboard/Win32.hpp>

#include <OpenKneeboard/bitflags.hpp>
#include <OpenKneeboard/chrono.hpp>
#include <OpenKneeboard/config.hpp>
#include <OpenKneeboard/dprint.hpp>
#include <OpenKneeboard/format/filesystem.hpp>
#include <OpenKneeboard/scope_exit.hpp>
#include <OpenKneeboard/tracing.hpp>
#include <OpenKneeboard/utf8.hpp>
#include <OpenKneeboard/version.hpp>

#include <Psapi.h>
#include <ShlObj.h>
#include <shellapi.h>

#include <winrt/Windows.System.Profile.h>

#include <wil/registry.h>

#include <chrono>
#include <exception>
#include <filesystem>
#include <set>

#include <Dbghelp.h>
#include <MddBootstrap.h>
#include <signal.h>
#include <zip.h>

#include <WindowsAppSDK-VersionInfo.h>

using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Navigation;
using namespace OpenKneeboardApp::implementation;
using namespace OpenKneeboardApp;
using namespace OpenKneeboard;

namespace OpenKneeboard {
/* PS > [System.Diagnostics.Tracing.EventSource]::new("OpenKneeboard.App")
 * cc76597c-1041-5d57-c8ab-92cf9437104a
 */
TRACELOGGING_DEFINE_PROVIDER(
  gTraceProvider,
  "OpenKneeboard.App",
  (0xcc76597c, 0x1041, 0x5d57, 0xc8, 0xab, 0x92, 0xcf, 0x94, 0x37, 0x10, 0x4a));
}// namespace OpenKneeboard

App::App() {
  InitializeComponent();
  UnhandledException(
    [](IInspectable const&, UnhandledExceptionEventArgs const& e) {
      fatal_with_hresult(e.Exception());
    });
}

task<void> App::CleanupAndExitAsync() {
  auto keepAlive = get_strong();
  winrt::apartment_context uiThread;
  dprint("Starting app shutdown");
  co_await mWindow.as<implementation::MainWindow>()->DisposeAsync();
  mWindow = {nullptr};

  const auto waitStart = std::chrono::steady_clock::now();

  winrt::handle event {CreateEventW(nullptr, TRUE, FALSE, nullptr)};
  ProcessShutdownBlock::SetEventOnCompletion(event.get());

  mWindow = {nullptr};

  dprint("Waiting for cleanup");

  if (!co_await winrt::resume_on_signal(event.get(), std::chrono::seconds(1))) {
    dprint("Failed to cleanup after 1 second, quitting anyway.");
    ProcessShutdownBlock::DumpActiveBlocks();
    auto kbs = gKneeboard.lock();
    if (kbs) {
      kbs.dump_refs("KneeboardState owners");
    }
  } else {
    const auto duration = std::chrono::steady_clock::now() - waitStart;
    dprint(
      "Shutdown blockers took {}ms",
      std::chrono::duration_cast<std::chrono::milliseconds>(duration).count());
  }

  dprint("Exiting app");

  co_await uiThread;

  /* TODO (Windows App SDK v1.5?): This should be implied by Exit(),
   but probalby broken by the WM_DESTROY hook; this should be replaced by
   DispatcherShutdownMode when available */
  ::PostQuitMessage(0);
  TraceLoggingWrite(gTraceProvider, "PostQuitMessage()");
}

OpenKneeboard::fire_and_forget App::OnLaunched(
  LaunchActivatedEventArgs) noexcept {
  DispatcherShutdownMode(
    winrt::Microsoft::UI::Xaml::DispatcherShutdownMode::OnExplicitShutdown);

  auto window = make<MainWindow>();
  mWindow = window;
  co_await winrt::get_self<implementation::MainWindow>(window)->Init();
}

static void MigrateBackups(const std::filesystem::path& backupsDirectory) {
  const auto oldBackupsDirectory =
    Filesystem::GetLocalAppDataDirectory() / "Backups";
  if (!std::filesystem::exists(oldBackupsDirectory)) {
    return;
  }

  // Is it a shortcut to the new backups directory?
  if (Filesystem::IsDirectoryShortcut(oldBackupsDirectory)) {
    return;
  }

  for (auto&& it:
       std::filesystem::recursive_directory_iterator(oldBackupsDirectory)) {
    if (!it.is_regular_file()) {
      continue;
    }
    const auto relative =
      std::filesystem::relative(it.path(), oldBackupsDirectory);
    std::filesystem::rename(it.path(), backupsDirectory / relative);
  }
  std::filesystem::remove_all(oldBackupsDirectory);
}

static void CreateBackupsShortcut(
  const std::filesystem::path& backupsDirectory) {
  const auto shortcutFrom = Filesystem::GetLocalAppDataDirectory() / "Backups";
  if (std::filesystem::exists(shortcutFrom)) {
    return;
  }

  Filesystem::CreateDirectoryShortcut(backupsDirectory, shortcutFrom);
}

static void BackupSettings() {
  const auto settingsPath = Filesystem::GetSettingsDirectory();
  if (std::filesystem::is_empty(settingsPath)) {
    return;
  }

  // Now we create backups outside of that so that people who manually delete
  // the entire `%LOCALAPPDATA%\OpenKneeboard` folder don't *accidentally*
  // delete the backups too
  const auto backupsDirectory =
    Filesystem::GetKnownFolderPath<FOLDERID_LocalAppData>()
    / "OpenKneeboard Backups";
  std::filesystem::create_directories(backupsDirectory);
  MigrateBackups(backupsDirectory);
  CreateBackupsShortcut(backupsDirectory);

  const auto lastVersion = wil::reg::try_get_value_string(
    HKEY_CURRENT_USER, Config::RegistrySubKey, L"AppVersionAtLastBackup");
  if (lastVersion == Version::ReleaseNameW) {
    return;
  }

  const auto now = std::chrono::zoned_time(
    chrono::current_zone_or_utc(),
    std::chrono::time_point_cast<std::chrono::seconds>(
      std::chrono::system_clock::now()));
  const auto backupFile = backupsDirectory
    / std::format("OpenKneeboard-Settings-{:%Y%m%dT%H%M}.zip", now);

  scope_success updateLastRun([backupFile]() {
    wil::reg::set_value_string(
      HKEY_CURRENT_USER,
      Config::RegistrySubKey,
      L"AppVersionAtLastBackup",
      Version::ReleaseNameW);
    dprint("🦺 Saved settings backup to `{}`", backupFile);
  });

  using unique_zip = std::unique_ptr<zip_t, decltype(&zip_close)>;
  int zipError {};
  unique_zip zip {
    zip_open(backupFile.string().c_str(), ZIP_CREATE | ZIP_TRUNCATE, &zipError),
    &zip_close};

  for (auto&& it: std::filesystem::recursive_directory_iterator(settingsPath)) {
    if (it.is_directory()) {
      continue;
    }
    if (it.path().extension() != ".json") {
      continue;
    }
    const auto relative = std::filesystem::relative(it.path(), settingsPath);
    zip_file_add(
      zip.get(),
      relative.string().c_str(),
      zip_source_file(
        zip.get(), it.path().string().c_str(), 0, ZIP_LENGTH_TO_END),
      ZIP_FL_ENC_UTF_8);
  }
}

[[nodiscard]]
static std::vector<EnvironmentCheck> LogSystemInformation() {
  const auto checks = EnvironmentCheck::GetAll();
  for (auto&& check: checks) {
    using Result = EnvironmentCheck::Result;
    const auto msg = check.mDetails.empty()
      ? check.mTitle
      : std::format("{}: {}", check.mTitle, check.mDetails);
    switch (check.mResult) {
      case Result::Pass:
        dprint("✅ {}", msg);
        continue;
      case Result::Info:
        dprint("ℹ️ {}", msg);
        continue;
      case Result::Skipped:
        dprint("❓ [skip] {}", msg);
        continue;
      default:
        dprint.Warning("{}", msg);
    }
  }
  return checks;
}

static void SetRegistryValues() {
  auto savePath = [](auto name, auto path) {
    const auto pathStr = path.wstring();
    RegSetKeyValueW(
      HKEY_CURRENT_USER,
      Config::RegistrySubKey,
      name,
      REG_SZ,
      pathStr.c_str(),
      static_cast<DWORD>((pathStr.size() + 1) * sizeof(wchar_t)));
  };

  const auto binPath = Filesystem::GetRuntimeDirectory();
  savePath(L"InstallationBinPath", binPath);

  auto utilitiesPath = binPath.parent_path() / "utilities";
  if (!std::filesystem::exists(utilitiesPath)) {
    if constexpr (!OpenKneeboard::Version::IsGithubActionsBuild) {
      utilitiesPath = binPath;
      while (utilitiesPath.has_parent_path()) {
        const auto parent = utilitiesPath.parent_path();
        if (parent == utilitiesPath) {
          // Uh, yeah, this is expected at `C:\` :/
          break;
        }
        const auto subdir = parent / "utilities" / Config::BuildType;
        if (std::filesystem::exists(subdir)) {
          dprint("Found utilities path: {}", subdir);
          utilitiesPath = subdir;
          break;
        }
        utilitiesPath = parent;
      }
    }
  }
  if (std::filesystem::exists(utilitiesPath)) {
    savePath(
      L"InstallationUtilitiesPath", std::filesystem::canonical(utilitiesPath));
  } else {
    dprint.Error("failed to find utilities path");
  }
}

static void LogInstallationInformation() {
  {
    const auto dir = Filesystem::GetSettingsDirectory();
    const auto dirStr = dir.wstring();
    dprint(L"Settings directory: {}", dirStr);
    RegSetKeyValueW(
      HKEY_CURRENT_USER,
      Config::RegistrySubKey,
      L"SettingsPath",
      REG_SZ,
      dirStr.c_str(),
      static_cast<DWORD>((dirStr.size() + 1) * sizeof(wchar_t)));
  }

  auto binDir = Filesystem::GetRuntimeDirectory();
  dprint(L"Runtime directory: {}", binDir);

  for (const auto& entry: std::filesystem::directory_iterator(binDir)) {
    if (!entry.is_regular_file()) {
      continue;
    }
    const auto path = entry.path();
    const auto ext = path.extension();
    if (ext != L".dll" && ext != L".exe") {
      continue;
    }
    if (!path.filename().wstring().starts_with(L"OpenKneeboard")) {
      continue;
    }

    const auto pathStr = path.wstring();
    DWORD ignored {};
    const auto versionSize = GetFileVersionInfoSizeExW(
      FILE_VER_GET_NEUTRAL, pathStr.c_str(), &ignored);
    if (versionSize == 0) {
      dprint(
        L"Failed to get version info size for {}: {}",
        path.filename().wstring(),
        GetLastError());
      continue;
    }

    std::vector<char*> versionBuf(versionSize);
    if (!GetFileVersionInfoExW(
          FILE_VER_GET_NEUTRAL | FILE_VER_GET_PREFETCHED,
          pathStr.c_str(),
          NULL,
          static_cast<DWORD>(versionBuf.size()),
          versionBuf.data())) {
      dprint(
        L"Failed to get version info for {}: {}",
        path.filename().wstring(),
        GetLastError());
      continue;
    }

    wchar_t* versionStr {nullptr};
    UINT versionStrSize {};
    if (!VerQueryValueW(
          versionBuf.data(),
          L"\\StringFileInfo\\040904E4\\FileVersion",
          reinterpret_cast<void**>(&versionStr),
          &versionStrSize)) {
      dprint(L"Failed to read FileVersion for {}", path.filename().wstring());
      continue;
    }
    const auto versionStrLen = versionStrSize - 1;

    const auto modifiedAt = std::filesystem::last_write_time(path);

    dprint(
      L"{:<48s} v{}\t{}",
      path.filename().wstring(),
      std::wstring_view {versionStr, versionStrLen},
      modifiedAt);
  }
  dprint("----------");
}

static void OptOutOfPowerSaving() {
  dprint("Opting out of power saving for event timers (frame intervals)");
  // Windows can automatically reduce the accuracy/frequency of event timers
  // when a Window-owning process has no visible windows, including when the
  // window is fully occluded or minimized.
  //
  // In Windows 11, this changed from opt-in to opt-out. Switch it back off
  // so we can run our frame loop properly
  PROCESS_POWER_THROTTLING_STATE powerThrottling {
    .Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION,
    .ControlMask = PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION,
    .StateMask = 0,
  };

  if (!SetProcessInformation(
        GetCurrentProcess(),
        ProcessPowerThrottling,
        &powerThrottling,
        sizeof(powerThrottling))) {
    dprint.Warning(
      "Failed to set process power throttling state: {}",
      winrt::hresult(HRESULT_FROM_WIN32(GetLastError())));
    return;
  }
  dprint("✅ opted out of power saving event timers");
}

[[nodiscard]]
static int AppMain(
  const HINSTANCE instance,
  [[maybe_unused]] int showCommand,
  void* cefSandbox) {
  TraceLoggingRegister(gTraceProvider);
  const scope_exit unregisterTraceProvider(
    []() { TraceLoggingUnregister(gTraceProvider); });

  const auto fullDumps =
    wil::reg::try_get_value_dword(
      HKEY_LOCAL_MACHINE, Config::RegistrySubKey, L"CreateFullDumps")
      .value_or(0);
  SetDumpType(fullDumps ? DumpType::FullDump : DumpType::MiniDump);

  // CreateMutex can set ERROR_ALREADY_EXISTS on success, so we need to
  // have a known-succeeding initial state.
  SetLastError(ERROR_SUCCESS);
  auto mutex =
    Win32::CreateMutex(nullptr, TRUE, OpenKneeboard::ProjectReverseDomainW);
  if (GetLastError() == ERROR_ALREADY_EXISTS) {
    // This can still be success
    const auto hwnd = GetMainHWND();
    if (!hwnd) {
      MessageBoxW(
        NULL,
        _(L"OpenKneeboard is already running, but can't find the existing "
          L"window to switch to it.\n\n"
          L"Switch to it with Alt-Tab or the Windows "
          L"task bar, or kill it with Task Manager, then try again."),
        _(L"OpenKneeboard"),
        MB_OK | MB_ICONERROR);
      return 0;
    }
    ShowWindow(*hwnd, SW_SHOWNORMAL);
    if (SetForegroundWindow(*hwnd)) {
      APIEvent::Send({
        .name = APIEvent::EVT_OKB_EXECUTABLE_LAUNCHED,
        .value = winrt::to_string(GetCommandLineW()),
      });
    } else {
      // error codes are not set, so no details :(
      MessageBoxW(
        NULL,
        _(L"OpenKneeboard is already running, but unable to switch to the "
          L"existing window .\n\n"
          L"Switch to it with Alt-Tab or the Windows "
          L"task bar, or kill it with Task Manager, then try again."),
        _(L"OpenKneeboard"),
        MB_OK | MB_ICONERROR);
    }
    return 0;
  } else if (mutex.has_value()) {
    gMutex = std::move(mutex).value();
  } else if (mutex.error()) {
    fatal(
      "Unexpected error creating mutex: {:#018x}",
      static_cast<uint32_t>(mutex.error()));
  }

  DPrintSettings::Set({
    .prefix = "OpenKneeboard-WinUI3",
  });

  divert_process_failure_to_fatal();

  winrt::init_apartment(winrt::apartment_type::single_threaded);
  SetThreadDescription(GetCurrentThread(), L"UI Thread");

  // Strong
  auto troubleshootingStore = TroubleshootingStore::Get();
  // Weak
  gTroubleshootingStore = troubleshootingStore;

  dprint("{} {}", ProjectReverseDomainA, Version::ReleaseName);
  dprint(L"Full path: {}", GetFullPathForCurrentExecutable());
  dprint(L"Command line: {}", GetCommandLineW());
  dprint("----------");

  const auto environmentChecks = LogSystemInformation();
  LogInstallationInformation();

  if (
    const auto it = std::ranges::find(
      environmentChecks,
      EnvironmentCheck::Result::Fatal,
      &EnvironmentCheck::mResult);
    it != std::ranges::end(environmentChecks)) {
    const auto title =
      std::format(L"OpenKneeboard - {}", winrt::to_hstring(it->mTitle));
    const auto message = std::format(
      L"{}\n\nOpenKneeboard is unable to open.",
      winrt::to_hstring(it->mDetails));
    MessageBoxW(
      nullptr,
      message.c_str(),
      title.c_str(),
      MB_OK | MB_ICONERROR | MB_SYSTEMMODAL);
    dprint.Warning(
      "Exiting with environment error: {}: {}", it->mTitle, it->mDetails);
    return EXIT_FAILURE;
  }

  SetRegistryValues();

  dprint("Cleaning up temporary directories...");
  Filesystem::CleanupTemporaryDirectories();

  try {
    Filesystem::MigrateSettingsDirectory();
  } catch (const std::filesystem::filesystem_error& e) {
    dprint.Warning(
      "A filesystem error occurred while migrating settings: {:#010x}, {}",
      std::bit_cast<uint32_t>(e.code().value()),
      e.what());
  }
  try {
    BackupSettings();
  } catch (const std::filesystem::filesystem_error& e) {
    dprint.Warning(
      "A filesystem error occurred while backing up settings: {:#010x}, {}",
      std::bit_cast<uint32_t>(e.code().value()),
      e.what());
  }

  try {
    for (auto&& dir:
         {Filesystem::GetLocalAppDataDirectory(),
          Filesystem::GetSettingsDirectory()}) {
      const auto warningFile = dir / "DO_NOT_PUT_YOUR_FILES_HERE-README.txt";
      if (std::filesystem::exists(warningFile)) {
        continue;
      }

      std::ofstream f(warningFile, std::ios::trunc | std::ios::binary);
      f << "Do not put any of your files here; this directory is for "
           "OpenKneeboard's internal use, and OpenKneeboard may delete any "
           "files you put here without warning.\n\n"
           "You might want to use the My Documents folder ("
        << Filesystem::GetKnownFolderPath<FOLDERID_Documents>().string()
        << ") or a new subfolder of your user folder ("
        << Filesystem::GetKnownFolderPath<FOLDERID_Profile>().string()
        << ") instead." << std::endl;
    }
  } catch (const std::filesystem::filesystem_error& e) {
    dprint.Warning(
      "Error creating DO_NOT_PUT_YOUR_FILES_HERE files: {:#010x} {}",
      std::bit_cast<uint32_t>(e.code().value()),
      e.what());
  }

  OptOutOfPowerSaving();

  try {
    gDXResources.reset(new DXResources());
  } catch (D3D11Resources::UnusableError& e) {
    dprint.Warning(e.what());
    MessageBoxA(
      nullptr,
      std::format(
        "{}\n\nSee https://go.openkneeboard.com/d3d11-unusable", e.what())
        .c_str(),
      "Direct3D11 is unusable",
      MB_OK | MB_ICONERROR);
    return EXIT_FAILURE;
  }

  const ChromiumApp cefApp {
    instance,
    std::bit_cast<LUID>(gDXResources->mAdapterLUID),
    cefSandbox,
  };

  DebugPrivileges privileges;

  dprint("Starting Xaml application");
  dprint("----------");

  ::winrt::Microsoft::UI::Xaml::Application::Start([](auto&&) {
    ::winrt::make<::winrt::OpenKneeboardApp::implementation::App>();
  });

  TraceLoggingWrite(gTraceProvider, "ApplicationExit");

  if (gDXResources.use_count() != 1) {
    dprint("----- POTENTIAL LEAK -----");
    gDXResources.dump_refs("gDXResources");
    OPENKNEEBOARD_BREAK;
  }
  gDXResources = nullptr;

  gTroubleshootingStore = {};

  return 0;
}

int __stdcall
wWinMain(const HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
  // Makes debuggers happier (e.g. CLion's 'stop' button), but has no effect
  // if there's no console attached
  AttachConsole(ATTACH_PARENT_PROCESS);

  {
    const auto thisExe = wil::GetModuleFileNameW();
    const auto cefPath =
      std::filesystem::path {thisExe.get()}.parent_path().parent_path()
      / "libexec" / "cef";
    SetDllDirectoryW(cefPath.c_str());
  }

  const auto cefSandbox = ChromiumApp::GetSandbox();
  if (
    const auto exitCode = ChromiumWorkerMain(instance, cefSandbox);
    exitCode >= 0) {
    return exitCode;
  }

  return AppMain(instance, showCommand, cefSandbox);
}
