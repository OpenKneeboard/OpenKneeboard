// Copyright 2026 Fred Emmott <fred@fredemmott.com>
// SPDX-License-Identifier: MIT
#pragma once

#include <OpenKneeboard/task.hpp>
#include <OpenKneeboard/task/resume_on_thread_pool.hpp>

namespace OpenKneeboard::inline task_ns {

/** Resume on a previously saved context.
 *
 * Usage:
 *
 * auto context  = this_thread::get_task_context();
 * ... other things, including thread switching ...
 * co_await resume_in_context(context);
 */
inline auto resume_in_context(const task_context& context) {
  return detail::TaskContextAwaiter(context);
}

/** Switch to the specified context, but guaranteed to be 'enqueued for later';
 * never a no-op, even if already on the correct thread. */
inline task<void> enqueue_for_context(const task_context context) {
  if (context.is_same_com_context()) {
    co_await resume_on_thread_pool();
  }

  co_await resume_in_context(context);
}

}// namespace OpenKneeboard::inline task_ns
