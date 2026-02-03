//===----------------------------------------------------------------------===//
//
//                         BusTub
//
// page_guard.cpp
//
// Identification: src/storage/page/page_guard.cpp
//
// Copyright (c) 2015-2025, Carnegie Mellon University Database Group
//
//===----------------------------------------------------------------------===//

#include "storage/page/page_guard.h"
#include <future>
#include <memory>
#include "buffer/lru_k_replacer.h" 
#include "buffer/buffer_pool_manager.h"
#include "common/macros.h"

namespace bustub {

// =========================================================================================
// ReadPageGuard 实现
// =========================================================================================

ReadPageGuard::ReadPageGuard(page_id_t page_id, std::shared_ptr<FrameHeader> frame,
                             std::shared_ptr<LRUKReplacer> replacer, std::shared_ptr<std::mutex> bpm_latch,
                             std::shared_ptr<DiskScheduler> disk_scheduler)
    : page_id_(page_id),
      frame_(std::move(frame)),
      replacer_(std::move(replacer)),
      bpm_latch_(std::move(bpm_latch)),
      disk_scheduler_(std::move(disk_scheduler)),
      is_valid_(true) {
}

ReadPageGuard::ReadPageGuard(ReadPageGuard &&that) noexcept {
  this->page_id_ = that.page_id_;
  this->frame_ = std::move(that.frame_);
  this->replacer_ = std::move(that.replacer_);
  this->bpm_latch_ = std::move(that.bpm_latch_);
  this->disk_scheduler_ = std::move(that.disk_scheduler_);
  this->is_valid_ = that.is_valid_;
  that.is_valid_ = false;
}

auto ReadPageGuard::operator=(ReadPageGuard &&that) noexcept -> ReadPageGuard & {
  if (this == &that) return *this;
  this->Drop();
  
  this->page_id_ = that.page_id_;
  this->frame_ = std::move(that.frame_);
  this->replacer_ = std::move(that.replacer_);
  this->bpm_latch_ = std::move(that.bpm_latch_);
  this->disk_scheduler_ = std::move(that.disk_scheduler_);
  this->is_valid_ = that.is_valid_;
  that.is_valid_ = false;
  return *this;
}

auto ReadPageGuard::GetPageId() const -> page_id_t {
  BUSTUB_ENSURE(is_valid_, "tried to use an invalid read guard");
  return page_id_;
}

auto ReadPageGuard::GetData() const -> const char * {
  BUSTUB_ENSURE(is_valid_, "tried to use an invalid read guard");
  return frame_->GetData();
}

auto ReadPageGuard::IsDirty() const -> bool {
  BUSTUB_ENSURE(is_valid_, "tried to use an invalid read guard");
  return frame_->is_dirty_;
}

void ReadPageGuard::Flush() {
  BUSTUB_ENSURE(is_valid_, "tried to use an invalid read guard");
  auto promise = disk_scheduler_->CreatePromise();
  auto future = promise.get_future();
  disk_scheduler_->Schedule({true, frame_->GetDataMut(), page_id_, std::move(promise)});
  future.get();
  frame_->is_dirty_ = false;
}

void ReadPageGuard::Drop() {
  if (!is_valid_) {
    return;
  }

  if (frame_) {
    // 1. 释放读锁 (这个不需要 BPM 锁，因为它保护的是数据访问)
    frame_->rwlatch_.unlock_shared();
  
    // 2. 获取 BPM 锁，确保 Pin/Evict 操作的原子性
    {
      std::scoped_lock latch(*bpm_latch_);
      
      // 3. 减少 Pin Count
      if (frame_->pin_count_.fetch_sub(1) == 1) {
        // 4. Pin=0, 允许驱逐
        replacer_->SetEvictable(frame_->frame_id_, true);
      }
    }
  }

  is_valid_ = false;
  frame_ = nullptr;
  replacer_ = nullptr;
  bpm_latch_ = nullptr;
  disk_scheduler_ = nullptr;
}

ReadPageGuard::~ReadPageGuard() { Drop(); }

// =========================================================================================
// WritePageGuard 实现
// =========================================================================================

WritePageGuard::WritePageGuard(page_id_t page_id, std::shared_ptr<FrameHeader> frame,
                               std::shared_ptr<LRUKReplacer> replacer, std::shared_ptr<std::mutex> bpm_latch,
                               std::shared_ptr<DiskScheduler> disk_scheduler)
    : page_id_(page_id),
      frame_(std::move(frame)),
      replacer_(std::move(replacer)),
      bpm_latch_(std::move(bpm_latch)),
      disk_scheduler_(std::move(disk_scheduler)),
      is_valid_(true) {
}

WritePageGuard::WritePageGuard(WritePageGuard &&that) noexcept {
  this->page_id_ = that.page_id_;
  this->frame_ = std::move(that.frame_);
  this->replacer_ = std::move(that.replacer_);
  this->bpm_latch_ = std::move(that.bpm_latch_);
  this->disk_scheduler_ = std::move(that.disk_scheduler_);
  this->is_valid_ = that.is_valid_;
  that.is_valid_ = false;
}

auto WritePageGuard::operator=(WritePageGuard &&that) noexcept -> WritePageGuard & {
  if (this == &that) return *this;
  this->Drop();
  
  this->page_id_ = that.page_id_;
  this->frame_ = std::move(that.frame_);
  this->replacer_ = std::move(that.replacer_);
  this->bpm_latch_ = std::move(that.bpm_latch_);
  this->disk_scheduler_ = std::move(that.disk_scheduler_);
  this->is_valid_ = that.is_valid_;
  that.is_valid_ = false;
  return *this;
}

auto WritePageGuard::GetPageId() const -> page_id_t {
  BUSTUB_ENSURE(is_valid_, "tried to use an invalid write guard");
  return page_id_;
}

auto WritePageGuard::GetData() const -> const char * {
  BUSTUB_ENSURE(is_valid_, "tried to use an invalid write guard");
  return frame_->GetData();
}

auto WritePageGuard::GetDataMut() -> char * {
  BUSTUB_ENSURE(is_valid_, "tried to use an invalid write guard");
  return frame_->GetDataMut();
}

auto WritePageGuard::IsDirty() const -> bool {
  BUSTUB_ENSURE(is_valid_, "tried to use an invalid write guard");
  return frame_->is_dirty_;
}

void WritePageGuard::Flush() {
  BUSTUB_ENSURE(is_valid_, "tried to use an invalid write guard");
  if (frame_->is_dirty_) {
    auto promise = disk_scheduler_->CreatePromise();
    auto future = promise.get_future();
    disk_scheduler_->Schedule({true, frame_->GetDataMut(), page_id_, std::move(promise)});
    future.get();
    frame_->is_dirty_ = false;
  }
}

void WritePageGuard::Drop() {
  if (!is_valid_) {
    return;
  }

  if (frame_) {
    // 0. 标记脏页
    frame_->is_dirty_ = true;

    // 1. 释放写锁
    frame_->rwlatch_.unlock();

    // 2. 获取 BPM 锁
    {
      std::scoped_lock latch(*bpm_latch_);
      
      // 3. 减少 Pin Count
      if (frame_->pin_count_.fetch_sub(1) == 1) {
        // 4. Pin=0, 允许驱逐
        replacer_->SetEvictable(frame_->frame_id_, true);
      }
    }
  }

  is_valid_ = false;
  frame_ = nullptr;
  replacer_ = nullptr;
  bpm_latch_ = nullptr;
  disk_scheduler_ = nullptr;
}

WritePageGuard::~WritePageGuard() { Drop(); }

}  // namespace bustub