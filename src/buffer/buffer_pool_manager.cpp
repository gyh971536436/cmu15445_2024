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
#include "buffer/arc_replacer.h"
#include "common/config.h"
#include "common/macros.h"

namespace bustub {

/**
 * @brief The constructor for a `FrameHeader` that initializes all fields to default values.
 *
 * See the documentation for `FrameHeader` in "buffer/buffer_pool_manager.h" for more information.
 *
 * @param frame_id The frame ID / index of the frame we are creating a header for.
 */
/**
 * @brief 初始化所有字段为默认值的 `FrameHeader` 构造函数。
 *
 * 更多信息请参见 "buffer/buffer_pool_manager.h" 中 `FrameHeader` 的文档。
 *
 * @param frame_id 我们要为其创建头部的帧的帧ID/索引。
 */
FrameHeader::FrameHeader(frame_id_t frame_id) : frame_id_(frame_id), data_(BUSTUB_PAGE_SIZE, 0) { Reset(); }

/**
 * @brief Get a raw const pointer to the frame's data.
 *
 * @return const char* A pointer to immutable data that the frame stores.
 */
/**
 * @brief 获取指向帧数据的原始常量指针。
 *
 * @return const char* 指向帧存储的不可变数据的指针。
 */
auto FrameHeader::GetData() const -> const char * { return data_.data(); }

/**
 * @brief Get a raw mutable pointer to the frame's data.
 *
 * @return char* A pointer to mutable data that the frame stores.
 */
/**
 * @brief 获取指向帧数据的原始可变指针。
 *
 * @return char* 指向帧存储的可变数据的指针。
 */
 auto FrameHeader::GetDataMut() -> char * { return data_.data(); }

/**
 * @brief Resets a `FrameHeader`'s member fields.
 */
/**
 * @brief 重置 `FrameHeader` 的成员字段。
 */
 void FrameHeader::Reset() {
  std::fill(data_.begin(), data_.end(), 0);
  pin_count_.store(0);
  is_dirty_ = false;
  //表示现在没有绑定任何页面
  page_id_=std::nullopt;
}

/**
 * @brief Creates a new `BufferPoolManager` instance and initializes all fields.
 *
 * See the documentation for `BufferPoolManager` in "buffer/buffer_pool_manager.h" for more information.
 *
 * ### Implementation
 *
 * We have implemented the constructor for you in a way that makes sense with our reference solution. You are free to
 * change anything you would like here if it doesn't fit with you implementation.
 *
 * Be warned, though! If you stray too far away from our guidance, it will be much harder for us to help you. Our
 * recommendation would be to first implement the buffer pool manager using the stepping stones we have provided.
 *
 * Once you have a fully working solution (all Gradescope test cases pass), then you can try more interesting things!
 *
 * @param num_frames The size of the buffer pool.
 * @param disk_manager The disk manager.
 * @param log_manager The log manager. Please ignore this for P1.
 */
/**
 * @brief 创建一个新的 `BufferPoolManager` 实例并初始化所有字段。
 *
 * 更多信息请参见 "buffer/buffer_pool_manager.h" 中 `BufferPoolManager` 的文档。
 *
 * ### 实现说明
 *
 * 我们以一种与我们的参考解决方案相符的方式为你实现了构造函数。如果不适合你的实现，你可以自由更改这里的任何内容。
 *
 * 但是要警告你！如果你偏离我们的指导太远，我们将更难帮助你。我们的建议是先使用我们提供的步骤来实现缓冲池管理器。
 *
 * 一旦你有了一个完全可用的解决方案（所有Gradescope测试用例都通过），那么你可以尝试更有趣的事情！
 *
 * @param num_frames 缓冲池的大小。
 * @param disk_manager 磁盘管理器。
 * @param log_manager 日志管理器。对于P1请忽略此参数。
 */
BufferPoolManager::BufferPoolManager(size_t num_frames, DiskManager *disk_manager, LogManager *log_manager)
    : num_frames_(num_frames),
      next_page_id_(0),
      bpm_latch_(std::make_shared<std::mutex>()),
      replacer_(std::make_shared<ArcReplacer>(num_frames)),
      disk_scheduler_(std::make_shared<DiskScheduler>(disk_manager)),
      log_manager_(log_manager) {
  // Not strictly necessary...
  // 非严格必要...
  std::scoped_lock latch(*bpm_latch_);

  // Initialize the monotonically increasing counter at 0.
  // 从0开始初始化单调递增计数器。
  next_page_id_.store(0);

  // Allocate all of the in-memory frames up front.
  // 预先分配所有内存中的帧。
  frames_.reserve(num_frames_);

  // The page table should have exactly `num_frames_` slots, corresponding to exactly `num_frames_` frames.
   // 页表应恰好有 `num_frames_` 个槽位，对应恰好 `num_frames_` 个帧。
  page_table_.reserve(num_frames_);

  // Initialize all of the frame headers, and fill the free frame list with all possible frame IDs (since all frames are
  // initially free).
  // 初始化所有帧头部，并将所有可能的帧ID填入空闲帧列表（因为所有帧最初都是空闲的）
  for (size_t i = 0; i < num_frames_; i++) {
    frames_.push_back(std::make_shared<FrameHeader>(i));
    free_frames_.push_back(static_cast<int>(i));
  }
}

/**
 * @brief Destroys the `BufferPoolManager`, freeing up all memory that the buffer pool was using.
 */
/**
 * @brief 销毁 `BufferPoolManager`，释放缓冲池使用的所有内存。
 */
BufferPoolManager::~BufferPoolManager() = default;

/**
 * @brief Returns the number of frames that this buffer pool manages.
 */
/**
 * @brief 返回此缓冲池管理的帧数量。
 */
auto BufferPoolManager::Size() const -> size_t { return num_frames_; }

/** 
 *获取空闲帧
 * 策略：
 * 1. 如果 Free List 非空，直接拿一个。
 * 2. 如果 Free List 空，调用 Replacer 驱逐一个旧页面。
 * 3. 如果被驱逐的页面是 Dirty 的，必须先写回磁盘。
**/
auto BufferPoolManager::GetFreeFrame(frame_id_t *out_frame_id) -> bool
{
  if(!free_frames_.empty())
  {
    *out_frame_id=free_frames_.front();
    free_frames_.pop_front();
    return true;
  }
  auto op_frame_id=replacer_->Evict();
  if(op_frame_id.has_value())
  {
    *out_frame_id=op_frame_id.value();
    auto frame=frames_[*out_frame_id];
    if(frame->page_id_.has_value())
    {
      if(frame->is_dirty_)
      {
        auto promise=disk_scheduler_->CreatePromise();
        auto future=promise.get_future();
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
  retrn false;
}
/**
 * @brief Allocates a new page on disk.
 *
 * ### Implementation
 *
 * You will maintain a thread-safe, monotonically increasing counter in the form of a `std::atomic<page_id_t>`.
 * See the documentation on [atomics](https://en.cppreference.com/w/cpp/atomic/atomic) for more information.
 *
 * TODO(P1): Add implementation.
 *
 * @return The page ID of the newly allocated page.
 */
/**
 * @brief 在磁盘上分配一个新页面。
 *
 * ### 实现说明
 *
 * 你将维护一个线程安全的、单调递增的计数器，形式为 `std::atomic<page_id_t>`。
 * 更多信息请参见关于[原子操作](https://en.cppreference.com/w/cpp/atomic/atomic)的文档。
 *
 * TODO(P1): 添加实现。
 *
 * @return 新分配页面的页面ID。
 */
auto BufferPoolManager::NewPage() -> page_id_t 
{
  std::scoped_lock latch(*bpm_latch_);
  frame_id_t frame_id;
  if(!GetFreeFrame(&frame_id))
  {
    return INVALID_PAGE_ID;
  }
  auto frame=frames_[frame_id];
  page_id_t new_page_id=next_page_id_.fetch_add(1);
  page_table_[new_page_id]=frame_id;
  frame->page_id_=new_page_id;
  // frame->pin_count_.store(0); 
  frame->is_dirty_=false;
  replacer_->RecordAccess(frame_id);
  replacer_->SetEvictable(frame_id,false);
  return new_page_id;
  // UNIMPLEMENTED("TODO(P1): Add implementation."); 
}

/**
 * @brief Removes a page from the database, both on disk and in memory.
 *
 * If the page is pinned in the buffer pool, this function does nothing and returns `false`. Otherwise, this function
 * removes the page from both disk and memory (if it is still in the buffer pool), returning `true`.
 *
 * ### Implementation
 *
 * Think about all of the places that a page or a page's metadata could be, and use that to guide you on implementing
 * this function. You will probably want to implement this function _after_ you have implemented `CheckedReadPage` and
 * `CheckedWritePage`.
 *
 * You should call `DeallocatePage` in the disk scheduler to make the space available for new pages.
 *
 * TODO(P1): Add implementation.
 *
 * @param page_id The page ID of the page we want to delete.
 * @return `false` if the page exists but could not be deleted, `true` if the page didn't exist or deletion succeeded.
 */
/**
 * @brief 从数据库中删除一个页面，包括磁盘和内存中的。
 *
 * 如果页面在缓冲池中被固定，此函数不执行任何操作并返回 `false`。否则，此函数从磁盘和内存中删除页面（如果它仍在缓冲池中），返回 `true`。
 *
 * ### 实现说明
 *
 * 思考页面或页面元数据可能存在的所有位置，并以此指导你实现此函数。你可能希望在实现了 `CheckedReadPage` 和 `CheckedWritePage` 之后再实现此函数。
 *
 * 你应调用磁盘调度器中的 `DeallocatePage` 使空间可用于新页面。
 *
 * TODO(P1): 添加实现。
 *
 * @param page_id 我们要删除的页面的页面ID。
 * @return 如果页面存在但无法删除则返回 `false`，如果页面不存在或删除成功则返回 `true`。
 */
auto BufferPoolManager::DeletePage(page_id_t page_id) -> bool
{
  // UNIMPLEMENTED("TODO(P1): Add implementation."); 
}

/**
 * @brief Acquires an optional write-locked guard over a page of data. The user can specify an `AccessType` if needed.
 *
 * If it is not possible to bring the page of data into memory, this function will return a `std::nullopt`.
 *
 * Page data can _only_ be accessed via page guards. Users of this `BufferPoolManager` are expected to acquire either a
 * `ReadPageGuard` or a `WritePageGuard` depending on the mode in which they would like to access the data, which
 * ensures that any access of data is thread-safe.
 *
 * There can only be 1 `WritePageGuard` reading/writing a page at a time. This allows data access to be both immutable
 * and mutable, meaning the thread that owns the `WritePageGuard` is allowed to manipulate the page's data however they
 * want. If a user wants to have multiple threads reading the page at the same time, they must acquire a `ReadPageGuard`
 * with `CheckedReadPage` instead.
 *
 * ### Implementation
 *
 * There are three main cases that you will have to implement. The first two are relatively simple: one is when there is
 * plenty of available memory, and the other is when we don't actually need to perform any additional I/O. Think about
 * what exactly these two cases entail.
 *
 * The third case is the trickiest, and it is when we do not have any _easily_ available memory at our disposal. The
 * buffer pool is tasked with finding memory that it can use to bring in a page of memory, using the replacement
 * algorithm you implemented previously to find candidate frames for eviction.
 *
 * Once the buffer pool has identified a frame for eviction, several I/O operations may be necessary to bring in the
 * page of data we want into the frame.
 *
 * There is likely going to be a lot of shared code with `CheckedReadPage`, so you may find creating helper functions
 * useful.
 *
 * These two functions are the crux of this project, so we won't give you more hints than this. Good luck!
 *
 * TODO(P1): Add implementation.
 *
 * @param page_id The ID of the page we want to write to.
 * @param access_type The type of page access.
 * @return std::optional<WritePageGuard> An optional latch guard where if there are no more free frames (out of memory)
 * returns `std::nullopt`; otherwise, returns a `WritePageGuard` ensuring exclusive and mutable access to a page's data.
 */
/**
 * @brief 获取对数据页面的可选写锁定保护器。用户可以在需要时指定 `AccessType`。
 *
 * 如果无法将数据页面带入内存，此函数将返回 `std::nullopt`。
 *
 * 页面数据**只能**通过页面保护器访问。此 `BufferPoolManager` 的用户应根据他们想要访问数据的模式获取 `ReadPageGuard` 或 `WritePageGuard`，这确保了任何数据访问都是线程安全的。
 *
 * 一次只能有1个 `WritePageGuard` 读取/写入一个页面。这允许数据访问既是不可变的也是可变的，意味着拥有 `WritePageGuard` 的线程可以以他们想要的任何方式操作页面数据。如果用户希望多个线程同时读取同一页面，他们必须改用 `CheckedReadPage` 获取 `ReadPageGuard`。
 *
 * ### 实现说明
 *
 * 你将需要实现三种主要情况。前两种相对简单：一种是有大量可用内存时，另一种是我们实际上不需要执行任何额外I/O时。思考这两种情况具体包含什么。
 *
 * 第三种情况是最棘手的，即当我们没有任何**容易**可用的内存时。缓冲池负责找到它可以用来引入内存页面的内存，使用你之前实现的替换算法来找到要驱逐的候选帧。
 *
 * 一旦缓冲池确定了要驱逐的帧，可能需要几次I/O操作才能将我们想要的数据页面带入该帧。
 *
 * 这里可能与 `CheckedReadPage` 有很多共享代码，因此你可能会发现创建辅助函数很有用。
 *
 * 这两个函数是本项目的关键，因此我们不会给你比这更多的提示。祝你好运！
 *
 * TODO(P1): 添加实现。
 *
 * @param page_id 我们要写入的页面的ID。
 * @param access_type 页面访问的类型。
 * @return std::optional<WritePageGuard> 一个可选的锁保护器，如果没有更多空闲帧（内存不足）则返回 `std::nullopt`；否则返回一个 `WritePageGuard`，确保对页面数据的独占和可变访问。
 */
 auto BufferPoolManager::CheckedWritePage(page_id_t page_id, AccessType access_type) -> std::optional<WritePageGuard> 
{
  if(page_id==INVALID_PAGE_ID)
  {
    return std::nullopt;
  }
  std::scoped_lock latch(bpm0_latch_);
  //UNIMPLEMENTED("TODO(P1): Add implementation.");

}

/**
 * @brief Acquires an optional read-locked guard over a page of data. The user can specify an `AccessType` if needed.
 *
 * If it is not possible to bring the page of data into memory, this function will return a `std::nullopt`.
 *
 * Page data can _only_ be accessed via page guards. Users of this `BufferPoolManager` are expected to acquire either a
 * `ReadPageGuard` or a `WritePageGuard` depending on the mode in which they would like to access the data, which
 * ensures that any access of data is thread-safe.
 *
 * There can be any number of `ReadPageGuard`s reading the same page of data at a time across different threads.
 * However, all data access must be immutable. If a user wants to mutate the page's data, they must acquire a
 * `WritePageGuard` with `CheckedWritePage` instead.
 *
 * ### Implementation
 *
 * See the implementation details of `CheckedWritePage`.
 *
 * TODO(P1): Add implementation.
 *
 * @param page_id The ID of the page we want to read.
 * @param access_type The type of page access.
 * @return std::optional<ReadPageGuard> An optional latch guard where if there are no more free frames (out of memory)
 * returns `std::nullopt`; otherwise, returns a `ReadPageGuard` ensuring shared and read-only access to a page's data.
 */
/**
 * @brief 获取对数据页面的可选读锁定保护器。用户可以在需要时指定 `AccessType`。
 *
 * 如果无法将数据页面带入内存，此函数将返回 `std::nullopt`。
 *
 * 页面数据**只能**通过页面保护器访问。此 `BufferPoolManager` 的用户应根据他们想要访问数据的模式获取 `ReadPageGuard` 或 `WritePageGuard`，这确保了任何数据访问都是线程安全的。
 *
 * 不同线程可以同时有任意数量的 `ReadPageGuard` 读取同一数据页面。但是，所有数据访问必须是不可变的。如果用户想要修改页面数据，他们必须改用 `CheckedWritePage` 获取 `WritePageGuard`。
 *
 * ### 实现说明
 *
 * 参见 `CheckedWritePage` 的实现细节。
 *
 * TODO(P1): 添加实现。
 *
 * @param page_id 我们要读取的页面的ID。
 * @param access_type 页面访问的类型。
 * @return std::optional<ReadPageGuard> 一个可选的锁保护器，如果没有更多空闲帧（内存不足）则返回 `std::nullopt`；否则返回一个 `ReadPageGuard`，确保对页面数据的共享和只读访问。
 */
auto BufferPoolManager::CheckedReadPage(page_id_t page_id, AccessType access_type) -> std::optional<ReadPageGuard> {
  UNIMPLEMENTED("TODO(P1): Add implementation.");
}

/**
 * @brief A wrapper around `CheckedWritePage` that unwraps the inner value if it exists.
 *
 * If `CheckedWritePage` returns a `std::nullopt`, **this function aborts the entire process.**
 *
 * This function should **only** be used for testing and ergonomic's sake. If it is at all possible that the buffer pool
 * manager might run out of memory, then use `CheckedPageWrite` to allow you to handle that case.
 *
 * See the documentation for `CheckedPageWrite` for more information about implementation.
 *
 * @param page_id The ID of the page we want to read.
 * @param access_type The type of page access.
 * @return WritePageGuard A page guard ensuring exclusive and mutable access to a page's data.
 */
/**
 * @brief `CheckedWritePage` 的包装器，如果存在内部值则解包。
 *
 * 如果 `CheckedWritePage` 返回 `std::nullopt`，**此函数将中止整个进程。**
 *
 * 此函数应**仅**用于测试和易用性的考虑。如果缓冲池管理器可能耗尽内存，那么应使用 `CheckedPageWrite` 来允许你处理这种情况。
 *
 * 有关实现的更多信息，请参见 `CheckedPageWrite` 的文档。
 *
 * @param page_id 我们要读取的页面的ID。
 * @param access_type 页面访问的类型。
 * @return WritePageGuard 确保对页面数据的独占和可变访问的页面保护器。
 */
auto BufferPoolManager::WritePage(page_id_t page_id, AccessType access_type) -> WritePageGuard {
  auto guard_opt = CheckedWritePage(page_id, access_type);

  if (!guard_opt.has_value()) {
    fmt::println(stderr, "\n`CheckedWritePage` failed to bring in page {}\n", page_id);
    std::abort();
  }

  return std::move(guard_opt).value();
}

/**
 * @brief A wrapper around `CheckedReadPage` that unwraps the inner value if it exists.
 *
 * If `CheckedReadPage` returns a `std::nullopt`, **this function aborts the entire process.**
 *
 * This function should **only** be used for testing and ergonomic's sake. If it is at all possible that the buffer pool
 * manager might run out of memory, then use `CheckedPageWrite` to allow you to handle that case.
 *
 * See the documentation for `CheckedPageRead` for more information about implementation.
 *
 * @param page_id The ID of the page we want to read.
 * @param access_type The type of page access.
 * @return ReadPageGuard A page guard ensuring shared and read-only access to a page's data.
 */
/**
 * @brief `CheckedReadPage` 的包装器，如果存在内部值则解包。
 *
 * 如果 `CheckedReadPage` 返回 `std::nullopt`，**此函数将中止整个进程。**
 *
 * 此函数应**仅**用于测试和易用性的考虑。如果缓冲池管理器可能耗尽内存，那么应使用 `CheckedPageWrite` 来允许你处理这种情况。
 *
 * 有关实现的更多信息，请参见 `CheckedPageRead` 的文档。
 *
 * @param page_id 我们要读取的页面的ID。
 * @param access_type 页面访问的类型。
 * @return ReadPageGuard 确保对页面数据的共享和只读访问的页面保护器。
 */
auto BufferPoolManager::ReadPage(page_id_t page_id, AccessType access_type) -> ReadPageGuard {
  auto guard_opt = CheckedReadPage(page_id, access_type);

  if (!guard_opt.has_value()) {
    fmt::println(stderr, "\n`CheckedReadPage` failed to bring in page {}\n", page_id);
    std::abort();
  }

  return std::move(guard_opt).value();
}

/**
 * @brief Flushes a page's data out to disk unsafely.
 *
 * This function will write out a page's data to disk if it has been modified. If the given page is not in memory, this
 * function will return `false`.
 *
 * You should not take a lock on the page in this function.
 * This means that you should carefully consider when to toggle the `is_dirty_` bit.
 *
 * ### Implementation
 *
 * You should probably leave implementing this function until after you have completed `CheckedReadPage` and
 * `CheckedWritePage`, as it will likely be much easier to understand what to do.
 *
 * TODO(P1): Add implementation
 *
 * @param page_id The page ID of the page to be flushed.
 * @return `false` if the page could not be found in the page table; otherwise, `true`.
 */
/**
 * @brief 不安全地将页面数据刷新到磁盘。
 *
 * 如果页面已被修改，此函数会将页面数据写出到磁盘。如果给定页面不在内存中，此函数将返回 `false`。
 *
 * 你不应在此函数中获取页面上的锁。
 * 这意味着你应仔细考虑何时切换 `is_dirty_` 位。
 *
 * ### 实现说明
 *
 * 你可能应该等到完成 `CheckedReadPage` 和 `CheckedWritePage` 之后再实现此函数，因为那样可能更容易理解要做什么。
 *
 * TODO(P1): 添加实现
 *
 * @param page_id 要刷新的页面的页面ID。
 * @return 如果在页表中找不到页面则返回 `false`；否则返回 `true`。
 */
auto BufferPoolManager::FlushPageUnsafe(page_id_t page_id) -> bool { 
  //UNIMPLEMENTED("TODO(P1): Add implementation."); 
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

/**
 * @brief Flushes a page's data out to disk safely.
 *
 * This function will write out a page's data to disk if it has been modified. If the given page is not in memory, this
 * function will return `false`.
 *
 * You should take a lock on the page in this function to ensure that a consistent state is flushed to disk.
 *
 * ### Implementation
 *
 * You should probably leave implementing this function until after you have completed `CheckedReadPage`,
 * `CheckedWritePage`, and `Flush` in the page guards, as it will likely be much easier to understand what to do.
 *
 * TODO(P1): Add implementation
 *
 * @param page_id The page ID of the page to be flushed.
 * @return `false` if the page could not be found in the page table; otherwise, `true`.
 */
/**
 * @brief 安全地将页面数据刷新到磁盘。
 *
 * 如果页面已被修改，此函数会将页面数据写出到磁盘。如果给定页面不在内存中，此函数将返回 `false`。
 *
 * 你应在此函数中获取页面上的锁，以确保将一致的状态刷新到磁盘。
 *
 * ### 实现说明
 *
 * 你可能应该等到完成 `CheckedReadPage`、`CheckedWritePage` 和页面保护器中的 `Flush` 之后再实现此函数，因为那样可能更容易理解要做什么。
 *
 * TODO(P1): 添加实现
 *
 * @param page_id 要刷新的页面的页面ID。
 * @return 如果在页表中找不到页面则返回 `false`；否则返回 `true`。
 */
auto BufferPoolManager::FlushPage(page_id_t page_id) -> bool { 
  //UNIMPLEMENTED("TODO(P1): Add implementation.");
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

/**
 * @brief Flushes all page data that is in memory to disk unsafely.
 *
 * You should not take locks on the pages in this function.
 * This means that you should carefully consider when to toggle the `is_dirty_` bit.
 *
 * ### Implementation
 *
 * You should probably leave implementing this function until after you have completed `CheckedReadPage`,
 * `CheckedWritePage`, and `FlushPage`, as it will likely be much easier to understand what to do.
 *
 * TODO(P1): Add implementation
 */
/**
 * @brief 不安全地将内存中所有页面数据刷新到磁盘。
 *
 * 你不应在此函数中获取页面上的锁。
 * 这意味着你应仔细考虑何时切换 `is_dirty_` 位。
 *
 * ### 实现说明
 *
 * 你可能应该等到完成 `CheckedReadPage`、`CheckedWritePage` 和 `FlushPage` 之后再实现此函数，因为那样可能更容易理解要做什么。
 *
 * TODO(P1): 添加实现
 */
void BufferPoolManager::FlushAllPagesUnsafe() {
  // UNIMPLEMENTED("TODO(P1): Add implementation.");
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

/**
 * @brief Flushes all page data that is in memory to disk safely.
 *
 * You should take locks on the pages in this function to ensure that a consistent state is flushed to disk.
 *
 * ### Implementation
 *
 * You should probably leave implementing this function until after you have completed `CheckedReadPage`,
 * `CheckedWritePage`, and `FlushPage`, as it will likely be much easier to understand what to do.
 *
 * TODO(P1): Add implementation
 */
/**
 * @brief 安全地将内存中所有页面数据刷新到磁盘。
 *
 * 你应在此函数中获取页面上的锁，以确保将一致的状态刷新到磁盘。
 *
 * ### 实现说明
 *
 * 你可能应该等到完成 `CheckedReadPage`、`CheckedWritePage` 和 `FlushPage` 之后再实现此函数，因为那样可能更容易理解要做什么。
 *
 * TODO(P1): 添加实现
 */
void BufferPoolManager::FlushAllPages() 
{
   //UNIMPLEMENTED("TODO(P1): Add implementation."); 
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

/**
 * @brief Retrieves the pin count of a page. If the page does not exist in memory, return `std::nullopt`.
 *
 * This function is thread safe. Callers may invoke this function in a multi-threaded environment where multiple threads
 * access the same page.
 *
 * This function is intended for testing purposes. If this function is implemented incorrectly, it will definitely cause
 * problems with the test suite and autograder.
 *
 * # Implementation
 *
 * We will use this function to test if your buffer pool manager is managing pin counts correctly. Since the
 * `pin_count_` field in `FrameHeader` is an atomic type, you do not need to take the latch on the frame that holds the
 * page we want to look at. Instead, you can simply use an atomic `load` to safely load the value stored. You will still
 * need to take the buffer pool latch, however.
 *
 * Again, if you are unfamiliar with atomic types, see the official C++ docs
 * [here](https://en.cppreference.com/w/cpp/atomic/atomic).
 *
 * TODO(P1): Add implementation
 *
 * @param page_id The page ID of the page we want to get the pin count of.
 * @return std::optional<size_t> The pin count if the page exists; otherwise, `std::nullopt`.
 */
/**
 * @brief 获取页面的固定计数。如果页面不存在于内存中，则返回 `std::nullopt`。
 *
 * 此函数是线程安全的。调用者可以在多线程环境中调用此函数，其中多个线程访问同一页面。
 *
 * 此函数用于测试目的。如果此函数实现不正确，它肯定会引起测试套件和自动评分器的问题。
 *
 * # 实现说明
 *
 * 我们将使用此函数来测试你的缓冲池管理器是否正确管理固定计数。由于 `FrameHeader` 中的 `pin_count_` 字段是原子类型，你不需要获取持有我们想要查看的页面的帧上的锁。相反，你可以简单地使用原子 `load` 来安全地加载存储的值。但是，你仍然需要获取缓冲池锁。
 *
 * 再次说明，如果你不熟悉原子类型，请参见官方C++文档[此处](https://en.cppreference.com/w/cpp/atomic/atomic)。
 *
 * TODO(P1): 添加实现
 *
 * @param page_id 我们想要获取固定计数的页面的页面ID。
 * @return std::optional<size_t> 如果页面存在则返回固定计数；否则返回 `std::nullopt`。
 */
auto BufferPoolManager::GetPinCount(page_id_t page_id) -> std::optional<size_t> {
 // UNIMPLEMENTED("TODO(P1): Add implementation.");
 std::scoped_lock latch(*bpm_latch_);
 auto it=page_table_.find(page_id);
 if(it!=page_table_.end())
 {
  return frames_[it->second]->pin_count_.load();
 }
 return std::nullopt;
}

}  // namespace bustub
