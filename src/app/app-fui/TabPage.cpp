// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.

#include "TabPage.hpp"

#include "OpenKneeboard/TabView.hpp"
#include "OpenKneeboard/hresult.hpp"

#include <FredEmmott/GUI.hpp>

namespace fui = FredEmmott::GUI;
namespace fuii = FredEmmott::GUI::Immediate;

namespace OpenKneeboard::FUIApp {

TabPage::TabPage(KneeboardState& kneeboard) : mKneeboard(kneeboard) {
  const auto dxr = mKneeboard.GetDXResources();
  check_hresult(dxr->mD3D11Device->CreateFence(
    0, D3D11_FENCE_FLAG_SHARED, IID_PPV_ARGS(&mFence)));
  check_hresult(mFence->CreateSharedHandle(
    nullptr, GENERIC_ALL, nullptr, mFenceHandle.put()));
}

TabPage::~TabPage() = default;

void TabPage::BeforeMainLoop(FredEmmott::GUI::Window& w) {
  mRequestUIFrame =
    std::bind_front(&FredEmmott::GUI::Window::RequestImmediateFrame, &w);
}
void TabPage::AfterMainLoop() {
  mRequestUIFrame = {};
  *mRenderTarget.lock() = {};
}

void TabPage::Tick(ITab* tab) {
  const auto kbv = mKneeboard.GetAppWindowView();
  kbv->SetCurrentTabByRuntimeID(tab->GetRuntimeID());

  fuii::SwapChainPanel()
    .OnFrame([this](fui::SwapChain sc, const fui::BasicSize<uint16_t> size) {
      *mRenderTarget.lock() = SwapChain {std::move(sc), size};
    })
    .Styled(fui::Style().MinWidth(256.0f).MinHeight(256.0f).FlexGrow(1.0f));
}

task<void> TabPage::RenderContent() {
  scope_exit requestFrame {[this] {
    if (mRequestUIFrame) {
      mRequestUIFrame();
    }
  }};

  auto lock = mRenderTarget.lock();
  const auto kbv = mKneeboard.GetAppWindowView();
  const auto tv = kbv->GetCurrentTabView();
  OPENKNEEBOARD_ASSERT(tv);

  auto&& [swapChain, size] = *lock;
  const auto beginInfo = swapChain.BeginFrame(size);
  if (!beginInfo) {
    requestFrame.release();
    co_return;
  }

  const auto dxr = mKneeboard.GetDXResources();
  auto& dest = mTextures.at(beginInfo->mSequenceNumber % SwapChainLength);
  if (beginInfo->mIsNewTexture || !dest) {
    dest.reset();
    check_hresult(dxr->mD3D11Device->OpenSharedResource1(
      beginInfo->mTexture, IID_PPV_ARGS(dest.put())));
  }

  auto rtIt = mRenderTargets.find(tv->GetRuntimeID());
  if (rtIt == mRenderTargets.end()) {
    const auto [new_it, _] = mRenderTargets.emplace(
      tv->GetRuntimeID(), RenderTarget::Create(dxr, dest.get()));
    rtIt = new_it;
  } else {
    rtIt->second->SetD3DTexture(dest.get());
  }
  const auto rt = rtIt->second.get();

  {
    const auto ctx = rt->d3d();
    dxr->mD3D11ImmediateContext->ClearRenderTargetView(
      ctx.rtv(), DirectX::Colors::Transparent);
  }
  const auto tab = tv->GetTab().lock();
  // TODO: error pages if invalid
  OPENKNEEBOARD_ASSERT(tab);
  const auto metrics =
    GetPageMetrics(*tv, PixelSize {size.mWidth, size.mHeight});
  co_await tab->RenderPage(
    RenderContext {rt, kbv.get()}, tv->GetPageID(), metrics.mRenderRect);

  // TODO: draw cursor

  const auto fenceValue = ++mFenceValue;
  {
    std::ignore = rt->d3d();// flush D2D
    check_hresult(
      dxr->mD3D11ImmediateContext->Signal(mFence.get(), fenceValue));
  }

  const fui::SwapChain::EndFrameInfo endFrameInfo {
    mFenceHandle.get(),
    fenceValue,
  };

  swapChain.EndFrame(*beginInfo, endFrameInfo);
  co_return;
}

TabPage::PageMetrics TabPage::GetPageMetrics(
  const TabView& tv,
  const PixelSize& canvasSize) {
  const auto preferredSize =
    tv.GetPreferredSize().value_or(PreferredSize {canvasSize});
  const auto& contentNativeSize = preferredSize.mPixelSize;

  const auto contentRenderSize = contentNativeSize.StaticCast<float>()
                                   .ScaledToFit(canvasSize.StaticCast<float>())
                                   .Rounded<uint32_t>();

  // Use floor() to pixel-align raster sources
  const auto padX = static_cast<uint32_t>(
    std::floor((canvasSize.mWidth - contentRenderSize.mWidth) / 2.0));
  const auto padY = static_cast<uint32_t>(
    std::floor((canvasSize.mHeight - contentRenderSize.mHeight) / 2.0));

  const PixelRect contentRenderRect {{padX, padY}, contentRenderSize};

  return {contentNativeSize, contentRenderRect, contentRenderSize};
}

}// namespace OpenKneeboard::FUIApp
