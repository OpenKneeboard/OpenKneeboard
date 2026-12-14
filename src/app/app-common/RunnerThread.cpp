// OpenKneeboard
//
// Copyright (c) 2025 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.

#include <OpenKneeboard/ProcessShutdownBlock.hpp>
#include <OpenKneeboard/RunnerThread.hpp>
#include <OpenKneeboard/ThreadGuard.hpp>

#include <OpenKneeboard/dprint.hpp>
#include <OpenKneeboard/scope_exit.hpp>

#include <source_location>

namespace OpenKneeboard {
RunnerThread::RunnerThread() = default;

RunnerThread::RunnerThread(
  std::string_view name,
  std::move_only_function<task<void>(std::stop_token)> impl,
  // Not a coroutine.
  // NOLINTNEXTLINE(cppcoreguidelines-avoid-reference-coroutine-parameters)
  const std::source_location& loc)
  : mCompletionEvent {CreateEventW(
      nullptr,
      /* manual reset = */ TRUE,
      /* initial = */ FALSE,
      nullptr)},
    mThread([name = std::string {name},
             impl = std::move(impl),
             loc,
             e = mCompletionEvent.get()](const std::stop_token stop) mutable {
      RunnerThread::Run(name, std::move(impl), loc, e, stop);
    }) {}

void RunnerThread::Run(
  const std::string_view name,
  std::move_only_function<task<void>(std::stop_token)> impl,
  const std::source_location loc,
  HANDLE completionEvent,
  const std::stop_token stop) {
  const ProcessShutdownBlock block(loc);

  const scope_exit atExit(
    [] { std::ignore = SetThreadDescription(GetCurrentThread(), L""); });
  const auto com = wil::CoInitializeEx(COINIT_APARTMENTTHREADED);

  std::ignore =
    SetThreadDescription(GetCurrentThread(), winrt::to_hstring(name).c_str());
  ThreadGuard threadGuard;

  [](
    std::move_only_function<task<void>(std::stop_token)> impl,
    const std::stop_token stop,
    HANDLE complete) -> fire_and_forget {
    const scope_exit setEvent([complete]() { SetEvent(complete); });

    co_await impl(stop);
  }(std::move(impl), stop, completionEvent);

  DWORD eventIndex {};
  std::ignore = CoWaitForMultipleHandles(
    COWAIT_DISPATCH_CALLS, INFINITE, 1, &completionEvent, &eventIndex);
}

RunnerThread::~RunnerThread() {
  OPENKNEEBOARD_TraceLoggingScope("RunnerThread::~RunnerThread()");
  this->Stop();
}

void RunnerThread::Stop() {
  mThreadGuard.CheckThread();
  mThread = {};
}

void RunnerThread::MoveFrom(RunnerThread& other) noexcept {
  if (this == std::addressof(other)) {
    return;
  }

  mThreadGuard.CheckThread();
  other.mThreadGuard.CheckThread();

  if (mCompletionEvent) {
    Stop();
    mThread = {};
    mCompletionEvent = {};
  }

  mThread = std::move(other.mThread);
  mCompletionEvent = std::move(other.mCompletionEvent);
}

}// namespace OpenKneeboard
