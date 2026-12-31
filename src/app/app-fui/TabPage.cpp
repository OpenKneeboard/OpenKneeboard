// OpenKneeboard
//
// Copyright (c) 2026 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.

#include "TabPage.hpp"

#include "OpenKneeboard/IToolbarItemWithConfirmation.hpp"
#include "OpenKneeboard/IToolbarItemWithVisibility.hpp"
#include "OpenKneeboard/TabView.hpp"
#include "OpenKneeboard/ToolbarFlyout.hpp"
#include "OpenKneeboard/ToolbarSeparator.hpp"
#include "OpenKneeboard/ToolbarToggleAction.hpp"
#include "OpenKneeboard/hresult.hpp"

#include <FredEmmott/GUI.hpp>

namespace fui = FredEmmott::GUI;
namespace fuii = FredEmmott::GUI::Immediate;

namespace immediate_detail = FredEmmott::GUI_detail::immediate_detail;

namespace OpenKneeboard::FUIApp {
namespace {
using std::dynamic_pointer_cast;

template <class F>
void visit(F&& f, const std::shared_ptr<IToolbarItem>& item) {
  if (
    const auto p = dynamic_pointer_cast<IToolbarItemWithVisibility>(item);
    p && !p->IsVisible()) {
    return;
  }

  if (const auto p = dynamic_pointer_cast<ToolbarSeparator>(item)) {
    std::invoke(std::forward<F>(f), p);
    return;
  }

  if (const auto p = dynamic_pointer_cast<ToolbarToggleAction>(item)) {
    std::invoke(std::forward<F>(f), p);
    return;
  }

  if (const auto p = dynamic_pointer_cast<ToolbarFlyout>(item)) {
    std::invoke(std::forward<F>(f), p);
    return;
  }

  const auto action = dynamic_pointer_cast<IExecutableToolbarItem>(item);
  OPENKNEEBOARD_ASSERT(action, "Unsupported IToolbarItem subtype");
  std::invoke(std::forward<F>(f), action);
}

struct TabInputContainer final : public fui::Widgets::Widget {
  explicit TabInputContainer(fui::Window* w, KneeboardState& kneeboard)
    : fui::Widgets::Widget(
        w,
        fui::LiteralStyleClass {"OKB/TabInputContainer"},
        {}),
      mKneeboard(kneeboard) {}

  ~TabInputContainer() override = default;

  void SetContentLocation(const PixelRect& r) { mContentLocation = r; }
  void SetCanvasSize(const PixelSize& rs) { mCanvasSize = rs; }

 protected:
  EventHandlerResult OnClick(const fui::MouseEvent&) override {
    // Handled by Press/Release
    return EventHandlerResult::StopPropagation;
  }

  EventHandlerResult OnMouseButtonPress(
    const FredEmmott::GUI::MouseEvent& e) override {
    ConvertMouseEvent(e);
    return EventHandlerResult::StopPropagation;
  }

  EventHandlerResult OnMouseButtonRelease(
    const FredEmmott::GUI::MouseEvent& e) override {
    ConvertMouseEvent(e);
    return EventHandlerResult::StopPropagation;
  }

  EventHandlerResult OnMouseMove(
    const FredEmmott::GUI::MouseEvent& e) override {
    ConvertMouseEvent(e);
    return EventHandlerResult::StopPropagation;
  }

  EventHandlerResult OnMouseVerticalWheel(
    const FredEmmott::GUI::MouseEvent& e) override {
    ConvertMouseEvent(e);
    return EventHandlerResult::StopPropagation;
  }

 private:
  KneeboardState& mKneeboard;
  PixelRect mContentLocation;
  PixelSize mCanvasSize;

  void ConvertMouseEvent(const fui::MouseEvent& guiEvent) {
    auto& view = *mKneeboard.GetAppWindowView();
    if (!guiEvent.IsValid()) {
      view.PostCursorEvent({CursorSource::WindowPointer});
      return;
    }

    auto [x, y] = guiEvent.GetPosition();
    const auto [guiWidth, guiHeight] = this->GetSize();
    const auto guiScaleX = mCanvasSize.Width() / guiWidth;
    const auto guiScaleY = mCanvasSize.Height() / guiHeight;
    x *= guiScaleX;
    y *= guiScaleY;
    x -= mContentLocation.Left();
    y -= mContentLocation.Top();
    x /= mContentLocation.Width();
    y /= mContentLocation.Height();

    if (x < 0 || x > 1 || y < 0 || y > 1) {
      view.PostCursorEvent({CursorSource::WindowPointer});
      return;
    }

    const auto [canvasX, canvasY] = view.GetCursorCanvasPoint({x, y});

    CursorEvent okbEvent {
      .mSource = CursorSource::WindowPointer,
      .mTouchState = (guiEvent.mButtons == fui::MouseButtons::None)
        ? CursorTouchState::NearSurface
        : CursorTouchState::TouchingSurface,
      .mX = canvasX,
      .mY = canvasY,
    };

    const auto buttons = std::to_underlying(guiEvent.mButtons);
    if ((buttons & std::to_underlying(fui::MouseButtons::Left))) {
      okbEvent.mButtons |=
        std::to_underlying(CursorEvent::MouseButtonsMask::Left);
    }
    if ((buttons & std::to_underlying(fui::MouseButtons::Middle))) {
      okbEvent.mButtons |=
        std::to_underlying(CursorEvent::MouseButtonsMask::Middle);
    }
    if ((buttons & std::to_underlying(fui::MouseButtons::Right))) {
      okbEvent.mButtons |=
        std::to_underlying(CursorEvent::MouseButtonsMask::Right);
    }
    if ((buttons & std::to_underlying(fui::MouseButtons::X1))) {
      okbEvent.mButtons |=
        std::to_underlying(CursorEvent::MouseButtonsMask::XButton1);
    }
    if ((buttons & std::to_underlying(fui::MouseButtons::X2))) {
      okbEvent.mButtons |=
        std::to_underlying(CursorEvent::MouseButtonsMask::XButton2);
    }

    if (
      const auto it =
        get_if<fui::MouseEvent::VerticalWheelEvent>(&guiEvent.mDetail)) {
      okbEvent.mWheelDeltaY = static_cast<int16_t>(
        std::lround(it->mDelta * CursorEvent::MouseWheelDelta));
    }

    view.PostCursorEvent(okbEvent);
  }
};

void EndTabInputContainer() {
  immediate_detail::EndWidget<TabInputContainer>();
}

struct TabInputContainerMetricsResultMixin {
  template <class Self>
  decltype(auto) WithContentLocation(this Self&& self, const PixelRect& r) {
    immediate_detail::GetCurrentParentNode<TabInputContainer>()
      ->SetContentLocation(r);
    return std::forward<Self>(self);
  }

  template <class Self>
  decltype(auto) WithCanvasSize(this Self&& self, const PixelSize& s) {
    immediate_detail::GetCurrentParentNode<TabInputContainer>()->SetCanvasSize(
      s);
    return std::forward<Self>(self);
  }
};

using TabInputContainerResult = fuii::
  Result<&EndTabInputContainer, void, TabInputContainerMetricsResultMixin>;

[[nodiscard]]
TabInputContainerResult BeginTabInputContainer(
  KneeboardState& kneeboard,
  const fuii::ID id = fuii::ID {std::source_location::current()}) {
  return immediate_detail::BeginWidget<TabInputContainer>(id, kneeboard);
}

}// namespace

TabPage::TabPage(KneeboardState& kneeboard)
  : mKneeboard(kneeboard),
    mCursorRenderer(*kneeboard.GetDXResources()),
    mErrorRenderer(*kneeboard.GetDXResources()) {
  const auto dxr = mKneeboard.GetDXResources();
  check_hresult(dxr->mD3D11Device->CreateFence(
    0, D3D11_FENCE_FLAG_SHARED, IID_PPV_ARGS(&mFence)));
  check_hresult(mFence->CreateSharedHandle(
    nullptr, GENERIC_ALL, nullptr, mFenceHandle.put()));
}

TabPage::~TabPage() { this->RemoveAllEventListeners(); }

void TabPage::BeforeMainLoop(FredEmmott::GUI::Window& w) {
  mRequestUIFrame =
    std::bind_front(&FredEmmott::GUI::Window::RequestImmediateFrame, &w);
}
void TabPage::AfterMainLoop() {
  mRequestUIFrame = {};
  *mRenderTarget.lock() = {};
}

void TabPage::Tick(ITab* const tab) {
  const auto layout = fuii::BeginVStackPanel()
                        .Styled(fui::Style().FlexGrow(1.f).Gap(0.f))
                        .Scoped();
  Tick_Toolbar();

  if (const auto action = mPendingAction.lock()) {
    if (const auto dialog = fuii::BeginContentDialog().Scoped()) {
      fuii::ContentDialogTitle(action->GetConfirmationTitle());

      fuii::TextBlock(action->GetConfirmationDescription());

      const auto buttons = fuii::BeginContentDialogButtons().Scoped();

      if (fuii::ContentDialogPrimaryButton(action->GetConfirmButtonLabel())) {
        mPendingAction.reset();
        action->Execute().forget();
      }
      if (fuii::ContentDialogCloseButton(action->GetCancelButtonLabel())) {
        mPendingAction.reset();
      }
    } else {
      mPendingAction.reset();
    }
  }

  const auto kbv = mKneeboard.GetAppWindowView();
  kbv->SetCurrentTabByRuntimeID(tab->GetRuntimeID());
  if (kbv->GetRuntimeID() != mKneeboardViewID) {
    mKneeboardViewID = kbv->GetRuntimeID();
    if (mKneeboardViewListener) {
      this->RemoveEventListener(std::exchange(mKneeboardViewListener, {}));
    }
    mKneeboardViewListener =
      AddEventListener(kbv->evCursorEvent, [this](const CursorEvent& ev) {
        mShouldDrawCursor = (ev.mSource != CursorSource::WindowPointer)
          && (ev.mTouchState != CursorTouchState::NotNearSurface);
      });
  }

  const auto input = BeginTabInputContainer(mKneeboard)
                       .WithContentLocation(mPageMetrics.mRenderRect)
                       .WithCanvasSize(mCanvasSize)
                       .Styled(fui::Style().FlexGrow(1.0f))
                       .Scoped();

  fuii::SwapChainPanel()
    .OnFrame([this](fui::SwapChain sc, const fui::BasicSize<uint16_t> size) {
      mCanvasSize = {size.mWidth, size.mHeight};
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

  auto&& [swapChain, size] = *lock;
  const auto beginInfo = swapChain.BeginFrame(size);
  if (!beginInfo) {
    requestFrame.release();
    co_return;
  }

  const auto dxr = mKneeboard.GetDXResources().get();

  auto& dest = mTextures.at(beginInfo->mSequenceNumber % SwapChainLength);
  if (beginInfo->mIsNewTexture || !dest) {
    dest.reset();
    check_hresult(dxr->mD3D11Device->OpenSharedResource1(
      beginInfo->mTexture, IID_PPV_ARGS(dest.put())));
  }

  const auto tv = kbv->GetCurrentTabView();

  static const TabView::RuntimeID FakeViewForErrors;
  const auto tvId = tv ? tv->GetRuntimeID() : FakeViewForErrors;
  auto rtIt = mRenderTargets.find(tvId);
  if (rtIt == mRenderTargets.end()) {
    const auto [new_it, _] =
      mRenderTargets.emplace(tvId, RenderTarget::Create(*dxr, dest.get()));
    rtIt = new_it;
  } else {
    rtIt->second->SetD3DTexture(dest.get());
  }
  const auto rt = rtIt->second.get();

  const auto endFrame = scope_exit([this, &beginInfo, rt, dxr, &swapChain] {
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
  });

  rt->d2d()->Clear({/* transparent */});

  if (!tv) {
    this->RenderError(*rt, size, _("No Active Tab"));
    co_return;
  }

  const auto tab = tv->GetTab().lock();
  OPENKNEEBOARD_ASSERT(tab);
  if (!tab->GetPageCount()) {
    this->RenderError(*rt, size, _("No Pages"));
    co_return;
  }

  mPageMetrics = GetPageMetrics(*tv, PixelSize {size.mWidth, size.mHeight});
  if (!mPageMetrics.mRenderRect) {
    this->RenderError(*rt, size, _("Render width or height is 0"));
    co_return;
  }

  co_await tab->RenderPage(
    RenderContext {rt, kbv.get()}, tv->GetPageID(), mPageMetrics.mRenderRect);

  if (!mShouldDrawCursor) {
    co_return;
  }

  const auto maybePoint = kbv->GetCursorContentPoint();
  if (!maybePoint) {
    co_return;
  }
  Geometry2D::Point<float> point {maybePoint->x, maybePoint->y};
  point.mX *= mPageMetrics.mRenderRect.Width();
  point.mY *= mPageMetrics.mRenderRect.Height();
  point.mX += mPageMetrics.mRenderRect.Left();
  point.mY += mPageMetrics.mRenderRect.Top();
  {
    const auto d2d = rt->d2d();
    mCursorRenderer.Render(
      d2d, point.Rounded<uint32_t>(), mPageMetrics.mRenderRect.mSize);
  }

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

  return {contentNativeSize, contentRenderRect};
}
void TabPage::RenderError(
  RenderTarget& rt,
  const FredEmmott::GUI::BasicSize<uint16_t> canvasSize,
  const std::string_view text) {
  const auto bgSize =
    Config::ErrorPixelSize.ScaledToFit(canvasSize.as<PixelSize>())
      .StaticCast<float>();
  const auto x = (canvasSize.mWidth - bgSize.mWidth) / 2.f;
  const auto y = (canvasSize.mHeight - bgSize.mHeight) / 2.f;

  const auto ctx = rt.d2d();
  ctx->FillRectangle(
    D2D1_RECT_F {x, y, x + bgSize.mWidth, y + bgSize.mHeight},
    mKneeboard.GetDXResources()->mWhiteBrush.get());

  mErrorRenderer.Render(
    ctx,
    text,
    {
      0,
      0,
      static_cast<FLOAT>(canvasSize.mWidth),
      static_cast<FLOAT>(canvasSize.mHeight),
    });
}

void TabPage::UpdateToolbar() {
  const auto kbv = mKneeboard.GetAppWindowView();
  const auto tv = kbv->GetCurrentTabView();
  if (!tv) {
    mToolbarItems = {};
    return;
  }
  const auto tab = tv->GetTab().lock();
  if (!tab) {
    mToolbarItems = {};
    return;
  }

  const auto id = tab ? tab->GetRuntimeID() : ITab::RuntimeID {nullptr};
  if (std::exchange(mCurrentToolbarTab, id) == id) {
    return;
  }

  mToolbarItems = InAppActions::Create(&mKneeboard, kbv, tv);
}

void TabPage::Tick_Toolbar() {
  this->UpdateToolbar();

  const auto toolbar =
    fuii::BeginCommandBar()
      .Styled(fui::Style().JustifyContent(fui::Justify::FlexEnd))
      .Scoped();

  for (auto&& [i, it]: mToolbarItems.mPrimary | std::views::enumerate) {
    this->Tick_ToolbarItem(it, GuiID {i});
  }

  const auto secondary = fuii::BeginCommandBarSecondaryItems().Scoped();
  if (!secondary) {
    return;
  }

  for (auto&& [i, it]: mToolbarItems.mSecondary | std::views::enumerate) {
    this->Tick_ToolbarFlyoutItem(it, GuiID {i});
  }
}

void TabPage::Tick_ToolbarFlyoutItem(
  const std::shared_ptr<IToolbarItem>& item,
  GuiID id) {
  visit(
    felly::overload {
      [id](const std::shared_ptr<ToolbarSeparator>&) {
        fuii::MenuFlyoutSeparator(id);
      },
      [id](const std::shared_ptr<ToolbarToggleAction>& a) {
        bool isOn = a->IsActive();
        if (
          fuii::ToggleMenuFlyoutItem(&isOn, a->GetLabel(), id)
            .Enabled(a->IsEnabled())) {
          a->Execute().forget();
        }
      },
      [this, id](const std::shared_ptr<IExecutableToolbarItem>& a) {
        if (
          fuii::MenuFlyoutItem(a->GetGlyph(), a->GetLabel(), id)
            .Enabled(a->IsEnabled())) {
          OnActivate(a);
        }
      },
      [this, id](const std::shared_ptr<ToolbarFlyout>& f) {
        const auto flyout =
          fuii::BeginMenuFlyoutSubItem(f->GetGlyph(), f->GetLabel(), id.Mixin())
            .Enabled(f->IsEnabled())
            .Scoped();
        if (!flyout) {
          return;
        }
        for (auto&& [i, child]: f->GetSubItems() | std::views::enumerate) {
          Tick_ToolbarFlyoutItem(child, id.Mixin(GuiID {i}));
        }
      }},
    item);
}

void TabPage::OnActivate(const std::shared_ptr<IExecutableToolbarItem>& a) {
  if (
    const auto confirm =
      dynamic_pointer_cast<IToolbarItemWithConfirmation>(a)) {
    mPendingAction = confirm;
    return;
  }
  a->Execute().forget();
}

void TabPage::Tick_ToolbarFlyout(
  const std::shared_ptr<ToolbarFlyout>& item,
  const GuiID id) {
  const auto flyout = fuii::BeginAppBarFlyoutButton(
                        item->GetGlyph(), item->GetLabel(), id.Mixin())
                        .Scoped();
  if (!flyout) {
    return;
  }

  for (auto&& [i, child]: item->GetSubItems() | std::views::enumerate) {
    Tick_ToolbarFlyoutItem(child, id.Mixin(GuiID {i}));
  }
}

void TabPage::Tick_ToolbarItem(
  const std::shared_ptr<IToolbarItem>& item,
  const GuiID id) {
  if (
    const auto p = std::dynamic_pointer_cast<IToolbarItemWithVisibility>(item);
    p && !p->IsVisible()) {
    return;
  }

  if (std::dynamic_pointer_cast<ToolbarSeparator>(item)) {
    fuii::AppBarSeparator(id);
    return;
  }

  visit(
    felly::overload {
      [id](const std::shared_ptr<ToolbarSeparator>&) {
        fuii::AppBarSeparator(id);
      },
      [id, this](const std::shared_ptr<ToolbarFlyout>& f) {
        Tick_ToolbarFlyout(f, id);
      },
      [id](const std::shared_ptr<ToolbarToggleAction>& a) {
        bool isOn = a->IsActive();
        if (
          fuii::AppBarToggleButton(&isOn, a->GetGlyph(), a->GetLabel(), id)
            .Enabled(a->IsEnabled())) {
          a->Execute().forget();
        }
      },
      [id, this](const std::shared_ptr<IExecutableToolbarItem>& a) {
        if (
          fuii::AppBarButton(a->GetGlyph(), a->GetLabel(), id)
            .Enabled(a->IsEnabled())) {
          OnActivate(a);
        }
      },
    },
    item);
}

}// namespace OpenKneeboard::FUIApp
