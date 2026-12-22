// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.

#include "MainWindow.hpp"

#include "OpenKneeboard/TabView.hpp"
#include "OpenKneeboard/TabsList.hpp"
#include "OpenKneeboard/hresult.hpp"

#include <FredEmmott/GUI.hpp>

namespace {
template <class T, class V>
struct is_variant_alternative : std::false_type {};
template <class T, class... Vs>
struct is_variant_alternative<T, std::variant<Vs...>>
  : std::disjunction<std::is_same<T, Vs>...> {};
template <class T, class V>
concept variant_alternative = is_variant_alternative<T, V>::value;
}// namespace

namespace FredEmmott::GUI::Immediate {
template <variant_alternative<OpenKneeboard::FUIApp::ViewKeys::Any> T>
  requires selectable_key_storage<T>
struct selectable_key_traits<T> {
  static auto to_key(auto x) noexcept {
    return OpenKneeboard::FUIApp::ViewKeys::Any {x};
  }
};

template <>
struct id_traits<OpenKneeboard::ITab::RuntimeID> {
  static ID to_id(const OpenKneeboard::ITab::RuntimeID x) noexcept {
    return ID {x.GetTemporaryValue()};
  }
};

}// namespace FredEmmott::GUI::Immediate

namespace OpenKneeboard::FUIApp {

MainWindow::MainWindow(KneeboardState* kneeboard) : mKneeboard(kneeboard) {
  const auto dxr = mKneeboard->GetDXResources();
  check_hresult(dxr->mD3D11Device->CreateFence(
    0, D3D11_FENCE_FLAG_SHARED, IID_PPV_ARGS(&mFence)));
  check_hresult(mFence->CreateSharedHandle(
    nullptr, GENERIC_ALL, nullptr, mFenceHandle.put()));
}

MainWindow::~MainWindow() {
  dprint("~MainWindow()");
  OPENKNEEBOARD_ASSERT(
    !mWindowHandle,
    "Window handle should have been cleaned up by AfterMainLoop()");
}

task<void> MainWindow::BeforeMainLoop(FredEmmott::GUI::Window& window) {
  mRequestUIFrame = [&window] { window.RequestImmediateFrame(); };
  mWindowHandle = window.GetNativeHandle().mValue;
  co_await mKneeboard->SetMainWindow(this);
}

task<void> MainWindow::AfterMainLoop() {
  // Keep the render target locked until we've unset the main window
  auto lock = mRenderTarget.lock();
  lock->reset();

  co_await mKneeboard->SetMainWindow(nullptr);
  mWindowHandle = nullptr;
}

task<void> MainWindow::RenderContent() {
  namespace fui = FredEmmott::GUI;

  scope_exit requestFrame {[this] {
    if (mRequestUIFrame) {
      mRequestUIFrame();
    }
  }};

  auto lock = mRenderTarget.lock();
  auto& target = *lock;
  if (!target) {
    requestFrame.release();
    co_return;
  }
  const auto kbv = mKneeboard->GetAppWindowView();
  kbv->SetCurrentTabByRuntimeID(mCurrentTabID);
  const auto tv = kbv->GetCurrentTabView();
  OPENKNEEBOARD_ASSERT(tv);

  auto&& [swapChain, size] = *target;
  const auto beginInfo = swapChain.BeginFrame(size);
  if (!beginInfo) {
    requestFrame.release();
    co_return;
  }
  // TODO: cache resources
  // https://github.com/fredemmott/FUI/issues/163
  // TODO: RenderTarget::Create takes a winrt::com_ptr, it should take WIL or
  // raw pointer, or both
  winrt::com_ptr<ID3D11Texture2D> dest;
  const auto dxr = mKneeboard->GetDXResources();
  check_hresult(dxr->mD3D11Device->OpenSharedResource1(
    beginInfo->mTexture, IID_PPV_ARGS(dest.put())));
  // TODO: re-use RT, use SetD3DTexture
  const auto rt = OpenKneeboard::RenderTarget::Create(dxr, dest);
  {
    const auto ctx = rt->d3d();
    dxr->mD3D11ImmediateContext->ClearRenderTargetView(
      ctx.rtv(), DirectX::Colors::Transparent);
  }
  const auto tab = tv->GetTab().lock();
  // TODO: error pages if invalid
  OPENKNEEBOARD_ASSERT(tab);
  // TODO: split to separate function
  struct PageMetrics {
    PixelSize mNativeSize;
    PixelRect mRenderRect;
    PixelSize mRenderSize;
  };
  const auto metrics =
    [&tv, size = PixelSize {size.mWidth, size.mHeight}] -> PageMetrics {
    const auto preferredSize =
      tv->GetPreferredSize().value_or(PreferredSize {size});
    const auto& contentNativeSize = preferredSize.mPixelSize;

    const auto contentRenderSize = contentNativeSize.StaticCast<float>()
                                     .ScaledToFit(size.StaticCast<float>())
                                     .Rounded<uint32_t>();

    // Use floor() to pixel-align raster sources
    const auto padX = static_cast<uint32_t>(
      std::floor((size.mWidth - contentRenderSize.mWidth) / 2.0));
    const auto padY = static_cast<uint32_t>(
      std::floor((size.mHeight - contentRenderSize.mHeight) / 2.0));

    const PixelRect contentRenderRect {{padX, padY}, contentRenderSize};

    return {contentNativeSize, contentRenderRect, contentRenderSize};
  }();
  co_await tab->RenderPage(
    RenderContext {rt.get(), kbv.get()}, tv->GetPageID(), metrics.mRenderRect);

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

void MainWindow::Tick() {
  namespace fuii = FredEmmott::GUI::Immediate;

  // TODO: port window title logic from WinUI3 window
  fuii::WindowTitle("OKB FUI Rewrite");

  const auto tabs = mKneeboard->GetTabsList()->GetTabs();
  if (std::holds_alternative<std::monostate>(mCurrentView) && !tabs.empty()) {
    mCurrentView = ViewKeys::Tab(tabs.front()->GetRuntimeID());
  }

  const auto nav =
    fuii::BeginNavigationView(&mCurrentView).IntegrateWithTitleBar().Scoped();

  for (auto&& tab: tabs) {
    const auto tabID = tab->GetRuntimeID();
    if (
      const auto page = fuii::BeginNavigationViewItem(
                          ViewKeys::Tab {tabID},
                          tab->GetGlyph(),
                          tab->GetTitle(),
                          /* header text = */ {},
                          fuii::ID {tabID})
                          .Scoped()) {
      mCurrentTabID = tabID;
      namespace fui = FredEmmott::GUI;
      fuii::SwapChainPanel()
        .OnFrame(
          [this](fui::SwapChain sc, const fui::BasicSize<uint16_t> size) {
            *mRenderTarget.lock() = RenderTarget {std::move(sc), size};
          })
        .Styled(fui::Style().MinWidth(256.0f).MinHeight(256.0f).FlexGrow(1.0f));
    }
  }

  const auto navFooter = fuii::BeginNavigationViewFooterItems().Scoped();
  if (
    const auto page =
      fuii::BeginNavigationViewItem(ViewKeys::Help {}, "\ue897", "Help")
        .Scoped()) {
    fuii::Label("Help").Title();
  }

  if (
    const auto page =
      fuii::BeginNavigationViewSettingsItem(ViewKeys::Settings {}).Scoped()) {
    fuii::Label("Settings").Title();
  }
}

}// namespace OpenKneeboard::FUIApp
