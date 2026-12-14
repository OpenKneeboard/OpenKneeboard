// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.

#include "OpenKneeboard/single_threaded_lockable.hpp"
#include "OpenKneeboard/task/resume_on_signal.hpp"

#include <OpenKneeboard/DXResources.hpp>
#include <OpenKneeboard/FrameLoop.hpp>
#include <OpenKneeboard/InterprocessRenderer.hpp>
#include <OpenKneeboard/KneeboardState.hpp>

#include <OpenKneeboard/version.hpp>

#include <mutex>
#include <shared_mutex>

namespace OpenKneeboard {

static task<void> FrameTick(
  KneeboardState& kneeboard,
  const std::chrono::steady_clock::time_point nextFrameAt) {
  TraceLoggingActivity<gTraceProvider> activity;
  // Including the build number just to make sure it's in every trace
  TraceLoggingWriteStart(
    activity, "FrameTick", TraceLoggingValue(Version::Build, "BuildNumber"));
  // Some Microsoft components have a habit of re-entering the Windows message
  // loop from unreasonable places, e.g.:
  // - Webp Image Extensions re-enters the loop from
  //   IWICImagingFactory::CreateDecoder() and friends
  // - Windows.Data.Pdf.PdfDocument re-enters the loop from its' destructor
  static single_threaded_lockable frameInProgress {};
  const std::unique_lock recursiveFrameLock(frameInProgress, std::try_to_lock);
  if (!recursiveFrameLock) {
    co_return;
  }

  std::shared_lock kbLock(kneeboard, std::try_to_lock);
  if (!kbLock.owns_lock()) {
    TraceLoggingWriteStop(
      activity,
      "FrameTick",
      TraceLoggingValue("could not acquire kneeboard lock", "Result"));
    co_return;
  }
  TraceLoggingWriteTagged(activity, "Acquired shared kneeboard lock");

  OPENKNEEBOARD_TraceLoggingScope("evFrameTimerPreEvent.emit()");
  kneeboard.evFrameTimerPreEvent.Emit();
  TraceLoggingWriteTagged(activity, "Prepared to render");
  bool repainted = false;
  if (kneeboard.IsRepaintNeeded()) {
    const std::unique_lock dxLock(*kneeboard.GetDXResources());
    TraceLoggingWriteTagged(activity, "DX locked");
    OPENKNEEBOARD_TraceLoggingCoro("Paint");
    if (const auto ipc = kneeboard.GetInterprocessRenderer()) {
      co_await ipc->RenderNow();
    }
    if (const auto window = kneeboard.GetMainWindow(); window) {
      co_await window->RenderContent();
    }
    kneeboard.Repainted();
    repainted = true;
  }

  TraceLoggingWriteStop(
    activity, "FrameTick", TraceLoggingValue(repainted, "Repainted"));
  {
    OPENKNEEBOARD_TraceLoggingScope("evFrameTimerPostEvent.emit()");
    kneeboard.evFrameTimerPostEvent.Emit(
      repainted ? FramePostEventKind::WithRepaint
                : FramePostEventKind::WithoutRepaint);
  }
  kbLock.unlock();
}

task<void> FrameLoop(KneeboardState& kneeboard, const std::stop_token stop) {
  // If something goes wrong, crash immediately, instead of when closing the
  // app
  co_await this_task::fatal_on_uncaught_exception();

  constexpr auto NanosPerFrame =
    std::chrono::nanoseconds(static_cast<int64_t>(1e9) / FramesPerSecond);
  using HighResolutionTimerTick =
    std::chrono::duration<int64_t, std::ratio<1, 10'000'000>>;

  const wil::unique_event timer {CreateWaitableTimerExW(
    nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS)};

  while (!stop.stop_requested()) {
    const auto start = std::chrono::steady_clock::now();
    const auto nextGoal = start + NanosPerFrame;

    co_await FrameTick(kneeboard, nextGoal);

    const auto wait = nextGoal - std::chrono::steady_clock::now();
    if (wait <= decltype(wait)::zero()) {
      TraceLoggingWrite(gTraceProvider, "FrameLoop()/FrameDurationExceeded");
      continue;
    }
    const LARGE_INTEGER waitTime {
      .QuadPart =
        -std::chrono::duration_cast<HighResolutionTimerTick>(wait).count()};
    if (!SetWaitableTimer(timer.get(), &waitTime, 0, nullptr, nullptr, 0)) {
      dprint.Error(
        "Failed to set frame timer: {}",
        winrt::hresult(HRESULT_FROM_WIN32(GetLastError())));
      co_return;
    }
    TraceLoggingWrite(
      gTraceProvider,
      "FrameLoop()/WaitStart",
      TraceLoggingValue(waitTime.QuadPart, "interval"));
    if (!co_await OpenKneeboard::resume_on_signal(timer.get(), stop)) {
      co_return;
    }
    TraceLoggingWrite(gTraceProvider, "FrameLoop()/WaitComplete");
  }
  co_return;
}

}// namespace OpenKneeboard
