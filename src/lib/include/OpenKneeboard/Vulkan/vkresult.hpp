// OpenKneeboard
//
// Copyright (c) 2025 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the OpenKneeboard repository.
#pragma once

#include <shims/vulkan/vulkan.h>

#include <OpenKneeboard/dprint.hpp>

#include <source_location>
#include <stdexcept>
#include <string>
#include <utility>

namespace OpenKneeboard::Vulkan {

constexpr bool VK_SUCCEEDED(VkResult code) {
  return code >= 0;
}

constexpr bool VK_FAILED(VkResult code) {
  return !VK_SUCCEEDED(code);
}

class vkresult_error : public std::runtime_error {
 public:
  explicit vkresult_error(const VkResult code)
    : std::runtime_error(
        "Vulkan call failed: " + std::to_string(std::to_underlying(code))),
      mCode(code) {}

  [[nodiscard]]
  VkResult code() const noexcept {
    return mCode;
  }

 private:
  VkResult mCode {};
};

inline VkResult check_vkresult(
  const VkResult code,
  const std::source_location& loc = std::source_location::current()) {
  if (VK_FAILED(code)) [[unlikely]] {
    dprint.Warning(
      "Vulkan call failed: VkResult {} at {}:{} in {}",
      std::to_underlying(code),
      loc.line(),
      loc.file_name(),
      loc.function_name());
    throw vkresult_error {code};
  }
  return code;
}
}// namespace OpenKneeboard::Vulkan
