// OpenKneeboard
//
// Copyright (c) 2025 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once

#include <OpenKneeboard/StateMachine.hpp>

#include <OpenKneeboard/task.hpp>

#include <shims/winrt/base.h>

#include <winrt/Windows.Foundation.h>

namespace OpenKneeboard {
class IHasDisposeAsync {
 public:
  // This is an alternative to `final_release()`, where consumers (or
  // subclasses) may need to be able to wait for async cleanup
  [[nodiscard]]
  virtual task<void> DisposeAsync() noexcept = 0;
};

/** Helper for tracking disposal states.
 *
 * Usage:
 *
 * ```
 * DisposalState mDisposal;
 *
 * ...
 * task<void> DisposeAsync() noexcept {
 *   const auto disposing = mDisposal.Start();
 *   if (!disposing) {
 *     co_return;
 *   }
 *   ...
 * }
 *
 * ...
 *
 * void DoThing() noexcept {
 *   if (mDisposal.HaveStarted()) {
 *     throw new Exception("Can't DoThing() after disposal()");
 *   }
 *   // ...
 * }
 * ```
 */
class DisposalState final {
 private:
  enum class State {
    Live,
    Disposing,
    Disposed,
  };
  using StateMachine = AtomicStateMachine<
    State,
    State::Live,
    std::array {
      Transition {State::Live, State::Disposing},
      Transition {State::Disposing, State::Disposed},
    },
    State::Disposed>;
  friend class UniqueDisposal;
  friend class UniqueKeepAlive;

 public:
  class
#ifdef __JETBRAINS_IDE__
    [[jetbrains::guard]]
#endif
    UniqueDisposal {
   public:
    UniqueDisposal() = default;
    UniqueDisposal(const UniqueDisposal&) = delete;
    UniqueDisposal& operator=(const UniqueDisposal&) = delete;

    UniqueDisposal& operator=(UniqueDisposal&& other) noexcept {
      if (std::addressof(other) != this) {
        reset();
        mStateMachine = std::exchange(other.mStateMachine, nullptr);
      }
      return *this;
    }

    UniqueDisposal(UniqueDisposal&& other) noexcept {
      *this = std::move(other);
    }

    explicit constexpr UniqueDisposal(StateMachine* impl)
      : mStateMachine(impl) {}

    ~UniqueDisposal() { reset(); }

    explicit constexpr operator bool() const noexcept { return mStateMachine; }

   private:
    StateMachine* mStateMachine {nullptr};

    void reset() {
      if (!mStateMachine) {
        return;
      }
      mStateMachine->Transition<State::Disposing, State::Disposed>();
      mStateMachine = nullptr;
    }
  };

  class
#ifdef __JETBRAINS_IDE__
    [[jetbrains::guard]]
#endif
    UniqueKeepAlive {
   public:
    constexpr UniqueKeepAlive() = default;
    explicit UniqueKeepAlive(std::atomic<std::size_t>* blockerCount)
      : mKeepAliveCount(blockerCount) {}
    constexpr UniqueKeepAlive(UniqueKeepAlive&& other) noexcept
      : mKeepAliveCount(std::exchange(other.mKeepAliveCount, nullptr)) {}
    UniqueKeepAlive& operator=(UniqueKeepAlive&& other) noexcept {
      if (std::addressof(other) != this) {
        reset();
        mKeepAliveCount = std::exchange(other.mKeepAliveCount, nullptr);
      }
      return *this;
    }

    ~UniqueKeepAlive() { reset(); }

    explicit constexpr operator bool() const noexcept {
      return mKeepAliveCount;
    }

    UniqueKeepAlive(const UniqueKeepAlive&) = delete;
    UniqueKeepAlive& operator=(const UniqueKeepAlive&) = delete;

   private:
    std::atomic<std::size_t>* mKeepAliveCount {nullptr};

    void reset() {
      if (!mKeepAliveCount) {
        return;
      }

      if (
        const auto old =
          mKeepAliveCount->fetch_sub(1, std::memory_order_acq_rel);
        old == 1) {
        mKeepAliveCount->notify_all();
      }

      mKeepAliveCount = nullptr;
    }
  };

  constexpr DisposalState(
    const std::source_location& caller = std::source_location::current())
    : mStateMachine(caller) {}

  /** Start, wait or pending, or return immediately.
   *
   * Named for consistency with `std::call_once()`
   */
  [[nodiscard]]
  inline task<UniqueDisposal> StartOnce() noexcept {
    auto ret = this->Start();
    if (!ret) {
      co_await winrt::resume_background();
      mStateMachine.Wait(State::Disposing);
    }

    if (
      size_t blockerCount = mKeepAliveCount.load(std::memory_order_acquire);
      blockerCount > 0) {
      co_await winrt::resume_background();
      while (blockerCount > 0) {
        mKeepAliveCount.wait(blockerCount, std::memory_order_acquire);
        blockerCount = mKeepAliveCount.load(std::memory_order_acquire);
      }
    }

    co_return std::move(ret);
  }

  [[nodiscard]]
  std::optional<UniqueKeepAlive> KeepAlive() noexcept {
    mKeepAliveCount.fetch_add(1, std::memory_order_acq_rel);
    if (mStateMachine.Get() != State::Live) {
      if (
        const auto old =
          mKeepAliveCount.fetch_sub(1, std::memory_order_acq_rel);
        old == 1) {
        mKeepAliveCount.notify_all();
      }
      return std::nullopt;
    }
    return UniqueKeepAlive(&mKeepAliveCount);
  }

  constexpr bool HasStarted() const noexcept {
    return mStateMachine.Get() != State::Live;
  }

 private:
  StateMachine mStateMachine;
  std::atomic<std::size_t> mKeepAliveCount {0};

  [[nodiscard]]
  inline UniqueDisposal Start() noexcept {
    if (mStateMachine.TryTransition<State::Live, State::Disposing>()) {
      return UniqueDisposal {&mStateMachine};
    } else {
      return {};
    }
  }
};

}// namespace OpenKneeboard
