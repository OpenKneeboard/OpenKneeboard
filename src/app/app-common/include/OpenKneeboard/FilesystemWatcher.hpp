// OpenKneeboard
//
// Copyright (c) 2025 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#pragma once

#include "IHasDisposeAsync.hpp"

#include <OpenKneeboard/Events.hpp>

#include <OpenKneeboard/final_release_deleter.hpp>

#include <shims/winrt/base.h>

#include <winrt/Windows.Storage.Search.h>

#include <wil/resource.h>

#include <filesystem>
#include <memory>

#include <fileapi.h>

namespace OpenKneeboard {

class FilesystemWatcher final : public IHasDisposeAsync {
 public:
  static std::shared_ptr<FilesystemWatcher> Create(
    const std::filesystem::path&);

  static OpenKneeboard::fire_and_forget final_release(
    std::unique_ptr<FilesystemWatcher>);

  task<void> DisposeAsync() noexcept override;

  Event<std::filesystem::path> evFilesystemModifiedEvent;

  FilesystemWatcher() = delete;
  ~FilesystemWatcher();

 private:
  FilesystemWatcher(const std::filesystem::path&);
  void Initialize();
  task<void> Run();
  OpenKneeboard::fire_and_forget OnContentsChanged();

  DisposalState mDisposal;

  std::optional<task<void>> mImpl;

  winrt::apartment_context mOwnerThread;
  std::filesystem::path mPath;

  std::filesystem::file_time_type mLastWriteTime;
  bool mSettling = false;

  wil::unique_hfind_change mHandle {};
  std::stop_source mStop;
};

}// namespace OpenKneeboard
