// OpenKneeboard
//
// Copyright (c) 2025 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once

#include <OpenKneeboard/Pixels.hpp>

#include <wil/com.h>

#include <d2d1.h>

namespace OpenKneeboard {

struct DXResources;

class CursorRenderer final {
 public:
  explicit CursorRenderer(const DXResources&);
  ~CursorRenderer();

  void Render(
    ID2D1RenderTarget* ctx,
    const PixelPoint& point,
    const PixelSize& scaleTo);

  CursorRenderer() = delete;

 private:
  wil::com_ptr<ID2D1SolidColorBrush> mInnerBrush;
  wil::com_ptr<ID2D1SolidColorBrush> mOuterBrush;
};

}// namespace OpenKneeboard
