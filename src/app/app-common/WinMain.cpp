// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#include "OpenKneeboard/KneeboardState.hpp"
#include "OpenKneeboard/task/resume_on_signal.hpp"

#include <OpenKneeboard/APIEvent.hpp>
#include <OpenKneeboard/ChromiumApp.hpp>
#include <OpenKneeboard/ChromiumWorker.hpp>
#include <OpenKneeboard/DebugPrivileges.hpp>
#include <OpenKneeboard/EnvironmentCheck.hpp>
#include <OpenKneeboard/Filesystem.hpp>
#include <OpenKneeboard/GetMainHWND.hpp>
#include <OpenKneeboard/Win32.hpp>
#include <OpenKneeboard/WinMain.hpp>

#include <OpenKneeboard/chrono.hpp>
#include <OpenKneeboard/format/filesystem.hpp>
#include <OpenKneeboard/task.hpp>
#include <OpenKneeboard/task/resume_after.hpp>
#include <OpenKneeboard/utf8.hpp>
#include <OpenKneeboard/version.hpp>

#include <Windows.h>
#include <roapi.h>
#include <shlobj_core.h>

#include <wil/registry.h>

#include <chrono>
#include <filesystem>

#include <Dbghelp.h>
#include <zip.h>

namespace OpenKneeboard {

/* PS > [System.Diagnostics.Tracing.EventSource]::new("OpenKneeboard.App")
 * cc76597c-1041-5d57-c8ab-92cf9437104a
 */
TRACELOGGING_DEFINE_PROVIDER(
  gTraceProvider,
  "OpenKneeboard.App",
  (0xcc76597c, 0x1041, 0x5d57, 0xc8, 0xab, 0x92, 0xcf, 0x94, 0x37, 0x10, 0x4a));

namespace {

void MigrateBackups(const std::filesystem::path& backupsDirectory) {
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

void CreateBackupsShortcut(const std::filesystem::path& backupsDirectory) {
  const auto shortcutFrom = Filesystem::GetLocalAppDataDirectory() / "Backups";
  if (std::filesystem::exists(shortcutFrom)) {
    return;
  }

  Filesystem::CreateDirectoryShortcut(backupsDirectory, shortcutFrom);
}

void BackupSettings() {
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
std::vector<EnvironmentCheck> LogSystemInformation() {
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

void SetRegistryValues() {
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

void OptOutOfPowerSaving() {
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

void LogInstallationInformation() {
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

task<int> AppMain(const HINSTANCE instance, void* cefSandbox, GUIMain guiMain) {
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
      co_return 0;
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
    co_return 0;
  }
  if (!mutex) {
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

  const auto troubleshootingStore = TroubleshootingStore::Get();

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
    co_return EXIT_FAILURE;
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

  audited_ptr<DXResources> dxr {new DXResources()};

  const ChromiumApp cefApp {
    instance,
    std::bit_cast<LUID>(dxr->mAdapterLUID),
    cefSandbox,
  };

  DebugPrivileges privileges;

  auto kneeboard = co_await KneeboardState::Create(dxr);

  std::stop_source eventLoopStopper;
  auto eventLoop = [](KneeboardState& kb, std::stop_token stop) -> task<void> {
    static constexpr auto Interval = std::chrono::microseconds(1'000'000 / 60);
    using clock = std::chrono::steady_clock;
    auto nextTick = clock::now() + Interval;
    while (!stop.stop_requested()) {
      const auto duration = nextTick - clock::now();
      if (duration > clock::duration::zero()) {
        co_await resume_after(duration);
      }
      nextTick += Interval;
      co_await kb.FlushOrderedEventQueue(nextTick);
    }
    co_return;
  }(*kneeboard, eventLoopStopper.get_token());

  const auto exitCode = co_await guiMain(kneeboard);

  dprint("Stopping event loop....");
  eventLoopStopper.request_stop();
  co_await std::move(eventLoop);

  dprint("Stopping event system...");
  {
    auto event = Win32::CreateEvent(nullptr, TRUE, FALSE, nullptr);
    if (!event) {
      fatal_with_hresult(event.error());
    }
    EventBase::Shutdown(event->get());
    co_await resume_on_signal(event->get());
  }

  {
    dprint("Waiting for process shutdown blockers");
    const auto waitStart = std::chrono::steady_clock::now();

    wil::unique_handle event {CreateEventW(
      nullptr,
      /* manual reset = */ TRUE,
      /* initial value = */ FALSE,
      nullptr)};
    ProcessShutdownBlock::SetEventOnCompletion(event.get());

    if (!co_await resume_on_signal(event.get(), {}, std::chrono::seconds(1))) {
      dprint("Failed to cleanup after 1 second, quitting anyway.");
      ProcessShutdownBlock::DumpActiveBlocks();
    } else {
      const auto duration = std::chrono::steady_clock::now() - waitStart;
      dprint(
        "Shutdown blockers took {}ms",
        std::chrono::duration_cast<std::chrono::milliseconds>(duration)
          .count());
    }
  }

  dprint("Cleaning up kneeboard...");
  co_await kneeboard->DisposeAsync();

  audited_weak_ptr weakKneeboard {std::move(kneeboard)};
  if (const auto it = weakKneeboard.lock()) {
    dprint("KneeboardState leaks:");
    it.dump_refs("KneeboardState");
    OPENKNEEBOARD_BREAK;
  }

  audited_weak_ptr weakDxr {std::move(dxr)};
  if (const auto it = weakDxr.lock()) {
    dprint("DXResources leaks:");
    it.dump_refs("DXResources");
    OPENKNEEBOARD_BREAK;
  }

  TraceLoggingWrite(gTraceProvider, "ApplicationExit");

  co_return exitCode;
}

}// namespace

int WinMain(const HINSTANCE instance, GUIMain guiMain) {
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

  // Initialize COM and WinRT
  const auto com = wil::RoInitialize(RO_INIT_SINGLETHREADED);
  wil::unique_mta_usage_cookie com_mta;
  FAIL_FAST_IF_FAILED(CoIncrementMTAUsage(std::out_ptr(com_mta)));

  int exitCode {EXIT_FAILURE};
  auto awaitable = []<class... Args>(int* ret, Args&&... args) -> task<void> {
    *ret = co_await AppMain(std::forward<Args>(args)...);
  }(&exitCode, instance, cefSandbox, std::move(guiMain));
  JoinTask(std::move(awaitable));
  return exitCode;
}

void JoinTask(task<void> to_join) {
  const auto completionEvent =
    Win32::or_throw::CreateEventW(nullptr, FALSE, FALSE, nullptr);
  struct ExceptionRecord {
    std::exception_ptr mEx {};
    StackTrace mStack {};
    explicit operator bool() const noexcept { return static_cast<bool>(mEx); }
  };
  ExceptionRecord ex {};

  [](ExceptionRecord* exp, HANDLE complete, task<void> to_join)
    -> fire_and_forget {
    const scope_exit setEvent {std::bind_front(&SetEvent, complete)};
    try {
      co_await std::move(to_join);
    } catch (...) {
      *exp = {
        std::current_exception(),
        StackTrace::GetForMostRecentException(),
      };
    }
    co_return;
  }(&ex, completionEvent.get(), std::move(to_join));
  auto ev = completionEvent.get();
  DWORD eventIndex {};
  CoWaitForMultipleHandles(
    COWAIT_DISPATCH_CALLS | COWAIT_DISPATCH_WINDOW_MESSAGES,
    INFINITE,
    1,
    &ev,
    &eventIndex);
  if (!ex) {
    return;
  }
  StackTrace::SetForNextException(ex.mStack);
  std::rethrow_exception(ex.mEx);
}

}// namespace OpenKneeboard

extern "C" {
/* Disable RTSS
 *
 * We have off-screen rendering which we don't want RTSS to intefere with.
 * This was an RTSS-built-in-default when using WinUI3
 */
__declspec(dllexport) DWORD RTSSHooksCompatibility = 0;

/* Prefer discrete GPU.
 *
 * We need to be on the same GPU as the game/headset
 */
// http://developer.download.nvidia.com/devzone/devcenter/gamegraphics/files/OptimusRenderingPolicies.pdf
__declspec(dllexport) DWORD NvOptimusEnablement = 0x00000001;

// http://developer.amd.com/community/blog/2015/10/02/amd-enduro-system-for-developers/
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
