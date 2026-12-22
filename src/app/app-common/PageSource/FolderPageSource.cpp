// OpenKneeboard
//
// Copyright (c) 2025 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the
// OpenKneeboard repository.
#include <OpenKneeboard/FilePageSource.hpp>
#include <OpenKneeboard/FolderPageSource.hpp>

#include <OpenKneeboard/dprint.hpp>

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.h>

namespace OpenKneeboard {

FolderPageSource::FolderPageSource(
  const audited_ptr<DXResources>& dxr,
  KneeboardState* kbs)
  : PageSourceWithDelegates(dxr, kbs),
    mDXR(dxr),
    mKneeboard(kbs) {}

task<std::shared_ptr<FolderPageSource>> FolderPageSource::Create(
  audited_ptr<DXResources> dxr,
  KneeboardState* kbs,
  std::filesystem::path path) {
  std::shared_ptr<FolderPageSource> ret {new FolderPageSource(dxr, kbs)};
  if (!path.empty()) {
    co_await ret->SetPath(path);
  }
  co_return ret;
}

FolderPageSource::~FolderPageSource() { this->RemoveAllEventListeners(); }

task<void> FolderPageSource::DisposeAsync() noexcept {
  task<void> waitFor[] = {
    PageSourceWithDelegates::DisposeAsync(),
    [w = mWatcher.get()] -> task<void> {
      if (w) {
        co_await w->DisposeAsync();
      }
    }(),
  };
  for (auto&& it: waitFor) {
    co_await std::move(it);
  }
}

task<void> FolderPageSource::Reload() noexcept {
  const auto weakThis = this->weak_from_this();
  co_await mUIThread;
  const auto stayingAlive = this->shared_from_this();
  if (!stayingAlive) {
    co_return;
  }

  if (mPath.empty() || !std::filesystem::is_directory(mPath)) {
    if (mWatcher) {
      co_await std::exchange(mWatcher, {})->DisposeAsync();
    }
    EventDelay eventDelay;
    co_await this->SetDelegates({});
    evContentChangedEvent.Emit();
    co_return;
  }

  co_await this->SubscribeToChanges();
  this->OnFileModified(mPath);
}

task<void> FolderPageSource::SubscribeToChanges() {
  auto oldWatcher = std::exchange(mWatcher, {});
  if (oldWatcher) {
    co_await oldWatcher->DisposeAsync();
  }
  mWatcher = FilesystemWatcher::Create(mPath);
  AddEventListener(
    mWatcher->evFilesystemModifiedEvent, [weak = weak_from_this()](auto path) {
      if (auto self = weak.lock()) {
        self->OnFileModified(path);
      }
    });
}

OpenKneeboard::fire_and_forget FolderPageSource::OnFileModified(
  const std::filesystem::path directory) {
  if (mDisposal.HasStarted()) {
    co_return;
  }

  const auto keepAlive = shared_from_this();
  if (directory != mPath) {
    co_return;
  }
  if (!std::filesystem::is_directory(directory)) {
    co_return;
  }
  decltype(mContents) newContents;
  bool modifiedOrNew = false;
  for (const auto& entry:
       std::filesystem::recursive_directory_iterator(directory)) {
    if (!entry.is_regular_file()) {
      continue;
    }

    const auto path = entry.path();
    const auto mtime = entry.last_write_time();

    auto it = mContents.find(path);
    if (it != mContents.end()) {
      // All file-sourced tabs watch their own content
      newContents[path] = it->second;
      newContents[path].mModified = mtime;
      continue;
    }
    auto delegate = co_await FilePageSource::Create(mDXR, mKneeboard, path);
    if (delegate) {
      modifiedOrNew = true;
      newContents[path] = {mtime, delegate};
    }
  }

  if (newContents.size() == mContents.size() && !modifiedOrNew) {
    dprint(L"No actual change to {}", mPath.wstring());
    co_return;
  }
  dprint(L"Real change to {}", mPath.wstring());

  std::vector<std::shared_ptr<IPageSource>> delegates;
  for (const auto& [path, info]: newContents) {
    delegates.push_back(info.mDelegate);
  }

  EventDelay eventDelay;
  // `move` to transfer our refcount on the shared_ptr contents
  mContents = std::move(newContents);
  co_await this->SetDelegates(std::move(delegates));

  if (mDisposal.HasStarted()) {
    mContents.clear();
    co_await this->SetDelegates({});
  }
}

std::filesystem::path FolderPageSource::GetPath() const { return mPath; }

task<void> FolderPageSource::SetPath(std::filesystem::path path) {
  if (path == mPath) {
    co_return;
  }
  auto watcher = std::exchange(mWatcher, {});
  if (watcher) {
    co_await watcher->DisposeAsync();
  }
  mPath = path;
  co_await this->Reload();
}

}// namespace OpenKneeboard
