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

#include <OpenKneeboard/WinMain.hpp>

#include <MddBootstrap.h>

#include <WindowsAppSDK-VersionInfo.h>

using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Navigation;
using namespace OpenKneeboardApp::implementation;
using namespace OpenKneeboardApp;
using namespace OpenKneeboard;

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

[[nodiscard]]
static int WinUI3Main(std::unique_ptr<DXResources> dxResources) {
  gDXResources.reset(dxResources.release());

  dprint("Starting Xaml application");
  dprint("----------");

  ::winrt::Microsoft::UI::Xaml::Application::Start([](auto&&) {
    ::winrt::make<::winrt::OpenKneeboardApp::implementation::App>();
  });

  if (gDXResources.use_count() != 1) {
    dprint("----- POTENTIAL LEAK -----");
    gDXResources.dump_refs("gDXResources");
    OPENKNEEBOARD_BREAK;
  }
  gDXResources = nullptr;
  return 0;
}

int __stdcall wWinMain(
  const HINSTANCE instance,
  HINSTANCE,
  PWSTR,
  [[maybe_unused]] int showCommand) {
  return OpenKneeboard::WinMain(instance, &WinUI3Main);
}
