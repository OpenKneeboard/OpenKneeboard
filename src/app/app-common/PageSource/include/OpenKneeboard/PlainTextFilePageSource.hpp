// OpenKneeboard
//
// Copyright (c) 2025 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once

#include <OpenKneeboard/FilesystemWatcher.hpp>
#include <OpenKneeboard/PageSourceWithDelegates.hpp>

#include <OpenKneeboard/audited_ptr.hpp>

#include <shims/winrt/base.h>

#include <winrt/Windows.Storage.Search.h>

#include <filesystem>
#include <memory>

namespace OpenKneeboard {

class PlainTextPageSource;

class PlainTextFilePageSource final : public PageSourceWithDelegates {
 private:
  PlainTextFilePageSource(const audited_ptr<DXResources>&, KneeboardState*);

 public:
  PlainTextFilePageSource() = delete;
  virtual ~PlainTextFilePageSource();
  static task<std::shared_ptr<PlainTextFilePageSource>> Create(
    audited_ptr<DXResources>,
    KneeboardState*,
    std::filesystem::path path = {});
  task<void> DisposeAsync() noexcept override;

  std::filesystem::path GetPath() const;
  task<void> SetPath(const std::filesystem::path& path);

  PageIndex GetPageCount() const override;

  virtual std::optional<std::string> GetPersistentIDForPage(
    PageID) const override;
  virtual std::optional<PageID> GetPageIDFromPersistentID(
    std::string_view) const override;

  task<void> Reload();

 private:
  winrt::apartment_context mUIThread;
  std::filesystem::path mPath;
  std::shared_ptr<PlainTextPageSource> mPageSource;

  std::string GetFileContent() const;

  std::shared_ptr<FilesystemWatcher> mWatcher;

  task<void> SubscribeToChanges() noexcept;
  void OnFileModified(const std::filesystem::path&) noexcept;
};

}// namespace OpenKneeboard
