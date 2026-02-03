//===----------------------------------------------------------------------===//
//
//                         BusTub
//
// buffer_pool_manager.cpp
//
// Identification: src/buffer/buffer_pool_manager.cpp
//
// Copyright (c) 2015-2025, Carnegie Mellon University Database Group
//
//===----------------------------------------------------------------------===//

#include "buffer/buffer_pool_manager.h"
#include <future>
#include "buffer/lru_k_replacer.h" 
#include "common/config.h"
#include "common/macros.h"

namespace bustub {

// =================================================================================
// FrameHeader Implementation
// =================================================================================

FrameHeader::FrameHeader(frame_id_t frame_id) : frame_id_(frame_id), data_(BUSTUB_PAGE_SIZE, 0) { Reset(); }

auto FrameHeader::GetData() const -> const char * { return data_.data(); }

auto FrameHeader::GetDataMut() -> char * { return data_.data(); }

void FrameHeader::Reset() {
  std::fill(data_.begin(), data_.end(), 0);
  pin_count_.store(0);
  is_dirty_ = false;
  page_id_ = std::nullopt;
}

// =================================================================================
// BufferPoolManager Implementation
// =================================================================================

BufferPoolManager::BufferPoolManager(size_t num_frames, DiskManager *disk_manager, LogManager *log_manager)
    : num_frames_(num_frames),
      next_page_id_(0),
      bpm_latch_(std::make_shared<std::mutex>()),
      replacer_(std::make_shared<LRUKReplacer>(num_frames, 2)), 
      disk_scheduler_(std::make_shared<DiskScheduler>(disk_manager)),
      log_manager_(log_manager) {
  
  std::scoped_lock latch(*bpm_latch_);
  next_page_id_.store(0);
  frames_.reserve(num_frames_);
  page_table_.reserve(num_frames_);

  for (size_t i = 0; i < num_frames_; i++) {
    frames_.push_back(std::make_shared<FrameHeader>(i));
    free_frames_.push_back(static_cast<int>(i));
  }
}

BufferPoolManager::~BufferPoolManager() = default;

auto BufferPoolManager::Size() const -> size_t { return num_frames_; }

auto BufferPoolManager::GetFreeFrame(frame_id_t *out_frame_id) -> bool {
  // 必须由调用者持有 bpm_latch_
  if (!free_frames_.empty()) {
    *out_frame_id = free_frames_.front();
    free_frames_.pop_front();
    return true;
  }

  auto evicted_frame_opt = replacer_->Evict();
  if (evicted_frame_opt.has_value()) {
    *out_frame_id = evicted_frame_opt.value();
    auto frame = frames_[*out_frame_id];
    
    if (frame->page_id_.has_value()) {
      if (frame->is_dirty_) {
        auto promise = disk_scheduler_->CreatePromise();
        auto future = promise.get_future();
        disk_scheduler_->Schedule({
            true, 
            frame->GetDataMut(),
            frame->page_id_.value(),
            std::move(promise)
        });
        future.get();
      }
      page_table_.erase(frame->page_id_.value());
    }

    frame->Reset();
    return true;
  }

  return false;
}

auto BufferPoolManager::NewPage() -> page_id_t {
  std::scoped_lock latch(*bpm_latch_);

  frame_id_t frame_id;
  if (!GetFreeFrame(&frame_id)) {
    return INVALID_PAGE_ID;
  }

  page_id_t new_page_id = next_page_id_.fetch_add(1);
  auto frame = frames_[frame_id];

  frame->page_id_ = new_page_id;
  frame->pin_count_.store(0); // 必须为0以适配 DeletePage 测试
  frame->is_dirty_ = false;

  page_table_[new_page_id] = frame_id;

  replacer_->RecordAccess(frame_id);
  replacer_->SetEvictable(frame_id, true);

  return new_page_id;
}

auto BufferPoolManager::DeletePage(page_id_t page_id) -> bool {
  std::scoped_lock latch(*bpm_latch_);

  auto it = page_table_.find(page_id);
  if (it == page_table_.end()) {
    disk_scheduler_->DeallocatePage(page_id);
    return true;
  }

  frame_id_t frame_id = it->second;
  auto frame = frames_[frame_id];

  if (frame->pin_count_.load() > 0) {
    return false;
  }

  page_table_.erase(page_id);
  replacer_->Remove(frame_id);
  frame->Reset();
  free_frames_.push_back(frame_id);

  disk_scheduler_->DeallocatePage(page_id);
  return true;
}

auto BufferPoolManager::CheckedWritePage(page_id_t page_id, AccessType access_type) -> std::optional<WritePageGuard> {
  std::shared_ptr<FrameHeader> frame;
  
  {
    std::scoped_lock latch(*bpm_latch_);

    frame_id_t frame_id;
    bool is_miss = false;

    auto it = page_table_.find(page_id);
    if (it != page_table_.end()) {
      frame_id = it->second;
    } else {
      if (!GetFreeFrame(&frame_id)) {
        return std::nullopt;
      }
      is_miss = true;
    }

    frame = frames_[frame_id];

    if (is_miss) {
      frame->page_id_ = page_id;
      frame->pin_count_.store(1); 
      frame->is_dirty_ = false;

      auto promise = disk_scheduler_->CreatePromise();
      auto future = promise.get_future();
      disk_scheduler_->Schedule({
          false, 
          frame->GetDataMut(),
          page_id,
          std::move(promise)
      });
      future.get();

      page_table_[page_id] = frame_id;
    } else {
      frame->pin_count_.fetch_add(1);
    }
    replacer_->SetEvictable(frame_id, false); 
    replacer_->RecordAccess(frame_id, access_type);
    
  } 

  frame->rwlatch_.lock();
  return WritePageGuard(page_id, frame, replacer_, bpm_latch_, disk_scheduler_);
}

auto BufferPoolManager::CheckedReadPage(page_id_t page_id, AccessType access_type) -> std::optional<ReadPageGuard> {
  std::shared_ptr<FrameHeader> frame;

  {
    std::scoped_lock latch(*bpm_latch_);

    frame_id_t frame_id;
    bool is_miss = false;

    auto it = page_table_.find(page_id);
    if (it != page_table_.end()) {
      frame_id = it->second;
    } else {
      if (!GetFreeFrame(&frame_id)) {
        return std::nullopt;
      }
      is_miss = true;
    }

    frame = frames_[frame_id];

    if (is_miss) {
      frame->page_id_ = page_id;
      frame->pin_count_.store(1);
      frame->is_dirty_ = false;

      auto promise = disk_scheduler_->CreatePromise();
      auto future = promise.get_future();
      disk_scheduler_->Schedule({
          false, 
          frame->GetDataMut(), 
          page_id, 
          std::move(promise)
      });
      future.get();

      page_table_[page_id] = frame_id;
    } else {
      frame->pin_count_.fetch_add(1);
    }

    replacer_->RecordAccess(frame_id, access_type);
    replacer_->SetEvictable(frame_id, false);
  }

  frame->rwlatch_.lock_shared();
  return ReadPageGuard(page_id, frame, replacer_, bpm_latch_, disk_scheduler_);
}

auto BufferPoolManager::WritePage(page_id_t page_id, AccessType access_type) -> WritePageGuard {
  auto guard_opt = CheckedWritePage(page_id, access_type);
  if (!guard_opt.has_value()) {
    fmt::println(stderr, "\n`CheckedWritePage` failed to bring in page {}\n", page_id);
    std::abort();
  }
  return std::move(guard_opt).value();
}

auto BufferPoolManager::ReadPage(page_id_t page_id, AccessType access_type) -> ReadPageGuard {
  auto guard_opt = CheckedReadPage(page_id, access_type);
  if (!guard_opt.has_value()) {
    fmt::println(stderr, "\n`CheckedReadPage` failed to bring in page {}\n", page_id);
    std::abort();
  }
  return std::move(guard_opt).value();
}

auto BufferPoolManager::FlushPageUnsafe(page_id_t page_id) -> bool {
  std::scoped_lock latch(*bpm_latch_);
  auto it = page_table_.find(page_id);
  if (it == page_table_.end()) return false;

  auto frame = frames_[it->second];
  if (frame->is_dirty_) {
    auto promise = disk_scheduler_->CreatePromise();
    auto future = promise.get_future();
    disk_scheduler_->Schedule({true, frame->GetDataMut(), page_id, std::move(promise)});
    future.get();
    frame->is_dirty_ = false;
  }
  return true;
}

auto BufferPoolManager::FlushPage(page_id_t page_id) -> bool {
  std::scoped_lock latch(*bpm_latch_);
  auto it = page_table_.find(page_id);
  if (it == page_table_.end()) return false;

  auto frame = frames_[it->second];
  frame->rwlatch_.lock_shared(); 
  if (frame->is_dirty_) {
      auto promise = disk_scheduler_->CreatePromise();
      auto future = promise.get_future();
      disk_scheduler_->Schedule({true, frame->GetDataMut(), page_id, std::move(promise)});
      future.get();
      frame->is_dirty_ = false;
  }
  frame->rwlatch_.unlock_shared();
  return true;
}

void BufferPoolManager::FlushAllPagesUnsafe() {
  std::scoped_lock latch(*bpm_latch_);
  for (const auto &pair : page_table_) {
    auto frame = frames_[pair.second];
    if (frame->is_dirty_ && frame->page_id_.has_value()) {
      auto promise = disk_scheduler_->CreatePromise();
      auto future = promise.get_future();
      disk_scheduler_->Schedule({true, frame->GetDataMut(), frame->page_id_.value(), std::move(promise)});
      future.get();
      frame->is_dirty_ = false;
    }
  }
}

void BufferPoolManager::FlushAllPages() {
  std::scoped_lock latch(*bpm_latch_);
  for (const auto &pair : page_table_) {
    auto frame = frames_[pair.second];
    frame->rwlatch_.lock_shared();
    if (frame->is_dirty_ && frame->page_id_.has_value()) {
      auto promise = disk_scheduler_->CreatePromise();
      auto future = promise.get_future();
      disk_scheduler_->Schedule({true, frame->GetDataMut(), frame->page_id_.value(), std::move(promise)});
      future.get();
      frame->is_dirty_ = false;
    }
    frame->rwlatch_.unlock_shared();
  }
}

auto BufferPoolManager::GetPinCount(page_id_t page_id) -> std::optional<size_t> {
  std::scoped_lock latch(*bpm_latch_);
  auto it = page_table_.find(page_id);
  if (it != page_table_.end()) {
    return frames_[it->second]->pin_count_.load();
  }
  return std::nullopt;
}

}  // namespace bustub