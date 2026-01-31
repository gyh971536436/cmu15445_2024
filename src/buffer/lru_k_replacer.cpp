//===----------------------------------------------------------------------===//
//
//                         BusTub
//
// lru_k_replacer.cpp
//
// Identification: src/buffer/lru_k_replacer.cpp
//
// Copyright (c) 2015-2025, Carnegie Mellon University Database Group
//
//===----------------------------------------------------------------------===//

#include "buffer/lru_k_replacer.h"
#include "common/exception.h"

namespace bustub {

/**
 *
 * TODO(P1): Add implementation
 *
 * @brief a new LRUKReplacer.
 * @param num_frames the maximum number of frames the LRUReplacer will be required to store
 */
LRUKReplacer::LRUKReplacer(size_t num_frames, size_t k) : replacer_size_(num_frames), k_(k) {}

/**
 * TODO(P1): Add implementation
 *
 * @brief Find the frame with largest backward k-distance and evict that frame. Only frames
 * that are marked as 'evictable' are candidates for eviction.
 *
 * A frame with less than k historical references is given +inf as its backward k-distance.
 * If multiple frames have inf backward k-distance, then evict frame whose oldest timestamp
 * is furthest in the past.
 *
 * Successful eviction of a frame should decrement the size of replacer and remove the frame's
 * access history.
 *
 * @return the frame ID if a frame is successfully evicted, or `std::nullopt` if no frames can be evicted.
 */
auto LRUKReplacer::Evict() -> std::optional<frame_id_t> 
{ 
   std::lock_guard<std::mutex> lock(latch_);
   std::optional<frame_id_t> victim_id_=std::nullopt;
    if(curr_size_==0)
    {
        return std::nullopt;
    }
    if(!curr_less_k_dist_.empty())
    {
        auto it=curr_less_k_dist_.begin();
        victim_id_=it->second;
        curr_less_k_dist_.erase(it);
    }
    else if(!curr_more_k_dist_.empty())
    {
        auto it=curr_more_k_dist_.begin();
        victim_id_=it->second;
        curr_more_k_dist_.erase(it);
    }
    if(victim_id_.has_value())
    {
        curr_size_--;
        node_store_.erase(victim_id_.value());
    }
    return victim_id_;
}

/**
 * TODO(P1): Add implementation
 *
 * @brief Record the event that the given frame id is accessed at current timestamp.
 * Create a new entry for access history if frame id has not been seen before.
 *
 * If frame id is invalid (ie. larger than replacer_size_), throw an exception. You can
 * also use BUSTUB_ASSERT to abort the process if frame id is invalid.
 *
 * @param frame_id id of frame that received a new access.
 * @param access_type type of access that was received. This parameter is only needed for
 * leaderboard tests.
 */
void LRUKReplacer::RecordAccess(frame_id_t frame_id, [[maybe_unused]] AccessType access_type) 
{
    std::lock_guard<std::mutex> lock(latch_);
    if(frame_id>static_cast<frame_id_t>(replacer_size_))
    {
        throw Exception("Frame ID invalid");
    }
    current_timestamp_++;
    if(node_store_.find(frame_id)==node_store_.end())
    {
        node_store_.emplace(frame_id,LRUKNode(frame_id,k_));
    }
    LRUKNode &node_=node_store_[frame_id];
    if(node_.is_evictable_)
    {
        size_t ole_time_=node_.GetKthTimestamp();
        if(node_.GetHistorySize()<k_)
        {
            curr_less_k_dist_.erase({ole_time_,frame_id});
        }
        else{
            curr_more_k_dist_.erase({ole_time_,frame_id});
        }
    }
    node_.history_.push_back(current_timestamp_);
    if(node_.history_.size()>k_)
    {
        node_.history_.pop_front();
    }
    if(node_.is_evictable_)
    {
        size_t new_time=node_.GetKthTimestamp();
        if(node_.GetHistorySize()<k_)
        {
            curr_less_k_dist_.insert({new_time,frame_id});
        }
        else
        {
            curr_more_k_dist_.insert({new_time,frame_id});
        }
    }

}

/**
 * TODO(P1): Add implementation
 *
 * @brief Toggle whether a frame is evictable or non-evictable. This function also
 * controls replacer's size. Note that size is equal to number of evictable entries.
 *
 * If a frame was previously evictable and is to be set to non-evictable, then size should
 * decrement. If a frame was previously non-evictable and is to be set to evictable,
 * then size should increment.
 *
 * If frame id is invalid, throw an exception or abort the process.
 *
 * For other scenarios, this function should terminate without modifying anything.
 *
 * @param frame_id id of frame whose 'evictable' status will be modified
 * @param set_evictable whether the given frame is evictable or not
 */
void LRUKReplacer::SetEvictable(frame_id_t frame_id, bool set_evictable) 
{
    std::lock_guard<std::mutex> lock(latch_);
    if(node_store_.find(frame_id)==node_store_.end())
    {
        if(frame_id>static_cast<frame_id_t>(replacer_size_))
        {
            throw Exception("Frame ID is invalid");
        }
        return;
    }
    LRUKNode &node_=node_store_[frame_id];
    if(node_.is_evictable_==set_evictable)
    {
        return;
    }
    size_t times_=node_.history_.front();
    
    if(set_evictable)
    {
        curr_size_++;
        node_.is_evictable_=true;
        if(node_.GetHistorySize()<k_)
        {
            curr_less_k_dist_.insert({times_,frame_id});
        }
        else
        {
            curr_more_k_dist_.insert({times_,frame_id});
        }
    }
    else
    {
        curr_size_--;
        node_.is_evictable_=false;
        if(node_.GetHistorySize()<k_)
        {
            curr_less_k_dist_.erase({times_,frame_id});
        }
        else{
            curr_more_k_dist_.erase({times_,frame_id});
        }
    }
}

/**
 * TODO(P1): Add implementation
 *
 * @brief Remove an evictable frame from replacer, along with its access history.
 * This function should also decrement replacer's size if removal is successful.
 *
 * Note that this is different from evicting a frame, which always remove the frame
 * with largest backward k-distance. This function removes specified frame id,
 * no matter what its backward k-distance is.
 *
 * If Remove is called on a non-evictable frame, throw an exception or abort the
 * process.
 *
 * If specified frame is not found, directly return from this function.
 *
 * @param frame_id id of frame to be removed
 */
void LRUKReplacer::Remove(frame_id_t frame_id) 
{
    std::lock_guard<std::mutex> lock(latch_);
    if(node_store_.find(frame_id)==node_store_.end())
    {
        return;
    }
    LRUKNode node_=node_store_[frame_id];
    if(!node_.is_evictable_)
    {
        throw Exception("Can't remove a non-evictable frame");
    }
    size_t time_=node_.GetKthTimestamp();
    node_store_.erase(frame_id);
    if(node_.GetHistorySize()<k_)
    {
        curr_less_k_dist_.erase({time_,frame_id});
    }
    else
    {
        curr_more_k_dist_.erase({time_,frame_id});
    }
   
    curr_size_--;
}

/**
 * TODO(P1): Add implementation
 *
 * @brief Return replacer's size, which tracks the number of evictable frames.
 *
 * @return size_t
 */
auto LRUKReplacer::Size() -> size_t 
{ 
    std::lock_guard<std::mutex> lock(latch_);
    return curr_size_;
}

}  // namespace bustub
