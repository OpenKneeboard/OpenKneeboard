// SPDX-License-Identifier: MIT
// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once
#include <OpenKneeboard/IMainWindow.hpp>
#include <OpenKneeboard/KneeboardState.hpp>

#include <FredEmmott/GUI/SwapChain.hpp>
#include <FredEmmott/GUI/Window.hpp>

namespace OpenKneeboard::FUIApp {
struct ViewKeys {
  using Tab = ITab::RuntimeID;
  struct Help : std::monostate {};
  struct Settings : std::monostate {};

  using Any = std::variant<std::monostate, Tab, Help, Settings>;
};

struct MainWindow final : IMainWindow {
  explicit MainWindow(KneeboardState*);
  ~MainWindow() override;

  task<void> BeforeMainLoop(FredEmmott::GUI::Window&);
  task<void> AfterMainLoop();

  void Tick();

  HWND GetWindowHandle() const noexcept override { return mWindowHandle; }
  task<void> RenderContent() override;

  MainWindow() = delete;
  MainWindow(MainWindow&&) noexcept = delete;
  MainWindow(const MainWindow&) = delete;
  MainWindow& operator=(MainWindow&&) noexcept = delete;
  MainWindow& operator=(const MainWindow&) = delete;

 private:
  struct RenderTarget {
    FredEmmott::GUI::SwapChain mSwapChain;
    FredEmmott::GUI::BasicSize<uint16_t> mRenderAreaSize;
  };

  HWND mWindowHandle {nullptr};
  KneeboardState* mKneeboard {nullptr};

  ViewKeys::Any mCurrentView {};

  std::move_only_function<void()> mRequestUIFrame;

  wil::com_ptr<ID3D11Fence> mFence;
  wil::unique_handle mFenceHandle;
  uint64_t mFenceValue {};
  felly::guarded_data<std::optional<RenderTarget>> mRenderTarget;
  ITab::RuntimeID mCurrentTabID {};
};

}// namespace OpenKneeboard::FUIApp
