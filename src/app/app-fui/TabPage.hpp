// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once

#include "OpenKneeboard/CreateTabActions.hpp"
#include "OpenKneeboard/CursorRenderer.hpp"
#include "OpenKneeboard/D2DErrorRenderer.hpp"
#include "OpenKneeboard/TabView.hpp"
#include "OpenKneeboard/ToolbarFlyout.hpp"
#include "OpenKneeboard/ToolbarToggleAction.hpp"

#include <OpenKneeboard/KneeboardState.hpp>

#include <FredEmmott/GUI/Immediate/ID.hpp>
#include <FredEmmott/GUI/SwapChain.hpp>
#include <FredEmmott/GUI/Window.hpp>

namespace OpenKneeboard::FUIApp {

struct TabPage final : public EventReceiver {
  explicit TabPage(KneeboardState&);
  ~TabPage() override;

  void BeforeMainLoop(FredEmmott::GUI::Window&);
  void AfterMainLoop();

  void Tick(ITab*);

  task<void> RenderContent();

  TabPage() = delete;

 private:
  using GuiID = FredEmmott::GUI::Immediate::ID;

  struct SwapChain {
    FredEmmott::GUI::SwapChain mSwapChain;
    FredEmmott::GUI::BasicSize<uint16_t> mRenderAreaSize;
  };
  struct PageMetrics {
    PixelSize mNativeSize;
    PixelRect mRenderRect;
  };

  static constexpr auto SwapChainLength =
    FredEmmott::GUI::SwapChain::SwapChainLength;

  KneeboardState& mKneeboard;
  CursorRenderer mCursorRenderer;
  D2DErrorRenderer mErrorRenderer;

  KneeboardViewID mKneeboardViewID {nullptr};
  EventHandlerToken mKneeboardViewListener;
  bool mShouldDrawCursor {false};

  std::move_only_function<void()> mRequestUIFrame;

  wil::com_ptr<ID3D11Fence> mFence;
  wil::unique_handle mFenceHandle;
  uint64_t mFenceValue {};
  felly::guarded_data<SwapChain> mRenderTarget;

  std::array<wil::com_ptr<ID3D11Texture2D>, SwapChainLength> mTextures;
  std::unordered_map<TabView::RuntimeID, std::shared_ptr<RenderTarget>>
    mRenderTargets;
  PageMetrics mPageMetrics {};
  PixelSize mCanvasSize {};

  InAppActions mToolbarActions;

  ITab::RuntimeID mCurrentToolbarTab {nullptr};
  IToolbarItem::RuntimeID mCurrentToolbarFlyout {nullptr};

  [[nodiscard]]
  static PageMetrics GetPageMetrics(
    const TabView&,
    const PixelSize& canvasSize);

  void RenderError(
    RenderTarget&,
    FredEmmott::GUI::BasicSize<uint16_t>,
    std::string_view text);
  void UpdateToolbar();

  void Tick_Toolbar();
  void Tick_ToolbarAction(IToolbarItem&, GuiID);
  void Tick_ToolbarFlyout(ToolbarFlyout&, GuiID);
  static void Tick_ToolbarFlyoutItem(IToolbarItem&, GuiID);
};

}// namespace OpenKneeboard::FUIApp
