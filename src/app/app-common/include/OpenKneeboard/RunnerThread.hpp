
// OpenKneeboard
//
// Copyright (c) 2025 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once
#include <OpenKneeboard/ThreadGuard.hpp>

#include <OpenKneeboard/task.hpp>

#include <shims/winrt/base.h>

#include <winrt/Microsoft.UI.Dispatching.h>

#include <functional>
#include <stop_token>
#include <string_view>

namespace OpenKneeboard {

class RunnerThread final {
 public:
  RunnerThread();
  RunnerThread(
    std::string_view name,
    std::move_only_function<task<void>(std::stop_token)> impl,
    const std::source_location& loc = std::source_location::current());
  ~RunnerThread();

  RunnerThread(const RunnerThread&) = delete;
  RunnerThread& operator=(const RunnerThread&) = delete;

  RunnerThread(RunnerThread&& other) noexcept { MoveFrom(other); }
  RunnerThread& operator=(RunnerThread&& other) noexcept {
    MoveFrom(other);
    return *this;
  }

 private:
  ThreadGuard mThreadGuard;
  wil::unique_event mCompletionEvent;
  std::jthread mThread;

  void Stop();
  void MoveFrom(RunnerThread&) noexcept;

  static void Run(
    std::string_view name,
    std::move_only_function<task<void>(std::stop_token)> impl,
    std::source_location loc,
    HANDLE completionEvent,
    std::stop_token);
};

}// namespace OpenKneeboard
