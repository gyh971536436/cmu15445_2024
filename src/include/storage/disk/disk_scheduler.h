//===----------------------------------------------------------------------===//
//
//                         BusTub
//
// disk_scheduler.h
//
// Identification: src/include/storage/disk/disk_scheduler.h
//
// Copyright (c) 2015-2025, Carnegie Mellon University Database Group
//
//===----------------------------------------------------------------------===//

#pragma once

#include <future>  // NOLINT
#include <optional>
#include <thread>  // NOLINT
#include <vector>

#include "common/channel.h"
#include "storage/disk/disk_manager.h"

namespace bustub {

/**
 * @brief Represents a Write or Read request for the DiskManager to execute.
 */
struct DiskRequest {
  /** Flag indicating whether the request is a write or a read. */
  bool is_write_;

  /**
   *  Pointer to the start of the memory location where a page is either:
   *   1. being read into from disk (on a read).
   *   2. being written out to disk (on a write).
   */
  /**
   * 指向内存位置起始处的指针，该位置用于：
   *   1. 从磁盘读取页面时（读取操作）。
   *   2. 将页面写入磁盘时（写入操作）。
   */
  char *data_;

   /** 正在从磁盘读取/写入磁盘的页面ID。 */
  /** ID of the page being read from / written to disk. */
  page_id_t page_id_;

  /** 请求完成后用于通知请求发出方的回调函数。 */
  /** Callback used to signal to the request issuer when the request has been completed. */
  std::promise<bool> callback_;
};

/**
 * @brief The DiskScheduler schedules disk read and write operations.
 *
 * A request is scheduled by calling DiskScheduler::Schedule() with an appropriate DiskRequest object. The scheduler
 * maintains a background worker thread that processes the scheduled requests using the disk manager. The background
 * thread is created in the DiskScheduler constructor and joined in its destructor.
 */


/**
 * @brief 磁盘调度器负责调度磁盘读写操作。
 *
 * 通过使用适当的DiskRequest对象调用DiskScheduler::Schedule()来调度请求。
 * 调度器维护一个后台工作线程，该线程使用磁盘管理器处理已调度的请求。
 * 后台线程在DiskScheduler构造函数中创建，并在其析构函数中合并。
 */

class DiskScheduler {
 public:
  explicit DiskScheduler(DiskManager *disk_manager);
  ~DiskScheduler();

  void Schedule(DiskRequest r);

  void StartWorkerThread();

  using DiskSchedulerPromise = std::promise<bool>;

  /**
   * @brief Create a Promise object. If you want to implement your own version of promise, you can change this function
   * so that our test cases can use your promise implementation.
   *
   * @return std::promise<bool>
   */

   /**
   * @brief 创建一个Promise对象。如果你想实现自己的promise版本，
   *        可以修改此函数，以便我们的测试用例可以使用你的promise实现。
   *
   * @return std::promise<bool>
   */
  auto CreatePromise() -> DiskSchedulerPromise { return {}; };

  /**
   * @brief Deallocates a page on disk.
   *
   * Note: You should look at the documentation for `DeletePage` in `BufferPoolManager` before using this method.
   *
   * @param page_id The page ID of the page to deallocate from disk.
   */
  /**
   * @brief 在磁盘上释放一个页面。
   *
   * 注意：在使用此方法之前，你应该查看`BufferPoolManager`中`DeletePage`的文档。
   *
   * @param page_id 要从磁盘释放的页面的页面ID。
   */
 void DeallocatePage(page_id_t page_id) { disk_manager_->DeletePage(page_id); }

 private:
  /** Pointer to the disk manager. */
   /** 指向磁盘管理器的指针。 */
  DiskManager *disk_manager_ __attribute__((__unused__));
  /** A shared queue to concurrently schedule and process requests. When the DiskScheduler's destructor is called,
   * `std::nullopt` is put into the queue to signal to the background thread to stop execution. */
  /** 用于并发调度和处理请求的共享队列。当DiskScheduler的析构函数被调用时，
   *   将`std::nullopt`放入队列以通知后台线程停止执行。 */
  Channel<std::optional<DiskRequest>> request_queue_;
  /** 负责将已调度的请求发送给磁盘管理器的后台线程。 */
  /** The background thread responsible for issuing scheduled requests to the disk manager. */
  std::optional<std::thread> background_thread_;
};
}  // namespace bustub
