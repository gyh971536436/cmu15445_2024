//===----------------------------------------------------------------------===//
//
//                         BusTub
//
// b_plus_tree_internal_page.cpp
//
// Identification: src/storage/page/b_plus_tree_internal_page.cpp
//
// Copyright (c) 2015-2025, Carnegie Mellon University Database Group
//
//===----------------------------------------------------------------------===//

#include <iostream>
#include <sstream>

#include "common/exception.h"
#include "storage/page/b_plus_tree_internal_page.h"

namespace bustub {
/*****************************************************************************
 * HELPER METHODS AND UTILITIES
 *****************************************************************************/

/**
 * @brief Init method after creating a new internal page.
 *
 * Writes the necessary header information to a newly created page,
 * including set page type, set current size, set page id, set parent id and set max page size,
 * must be called after the creation of a new page to make a valid BPlusTreeInternalPage.
 *
 * @param max_size Maximal size of the page
 */
/**
 * @brief 创建新的内部页面后的初始化方法。
 *
 * 将必要的头部信息写入新创建的页面，
 * 包括设置页面类型、当前大小、页面ID、父页面ID和最大页面大小，
 * 必须在创建新页面后调用以生成有效的 BPlusTreeInternalPage。
 *
 * @param max_size 页面的最大容量
 */
INDEX_TEMPLATE_ARGUMENTS
void B_PLUS_TREE_INTERNAL_PAGE_TYPE::Init(int max_size) 
{
  // UNIMPLEMENTED("TODO(P2): Add implementation."); 
  SetPageType(IndexPageType::INTERNAL_PAGE);
  SetSize(0);
  SetMaxSize(max_size);
}

/**
 * @brief Helper method to get/set the key associated with input "index"(a.k.a
 * array offset).
 *
 * @param index The index of the key to get. Index must be non-zero.
 * @return Key at index
 */
/**
 * @brief 辅助方法：获取/设置与输入"index"（即数组偏移量）关联的键。
 *
 * @param index 要获取的键的索引。索引必须非零。
 * @return 指定索引处的键
 */
INDEX_TEMPLATE_ARGUMENTS
auto B_PLUS_TREE_INTERNAL_PAGE_TYPE::KeyAt(int index) const -> KeyType {
 // UNIMPLEMENTED("TODO(P2): Add implementation.");
 if(index==0)
 {
  throw std::runtime_error("index can not be zero!");
 }
 return key_array_[index];
}

/**
 * @brief Set key at the specified index.
 *
 * @param index The index of the key to set. Index must be non-zero.
 * @param key The new value for key
 */
/**
 * @brief 在指定索引处设置键。
 *
 * @param index 要设置的键的索引。索引必须非零。
 * @param key 键的新值
 */
INDEX_TEMPLATE_ARGUMENTS
void B_PLUS_TREE_INTERNAL_PAGE_TYPE::SetKeyAt(int index, const KeyType &key) {
  //UNIMPLEMENTED("TODO(P2): Add implementation.");
  if(index==0)
  {
     throw std::runtime_error("index can not be zero!");
  }
  key_array_[index]=key;
}

INDEX_TEMPLATE_ARGUMENTS
auto B_PLUS_TREE_INTERNAL_PAGE_TYPE::ValueIndex(const ValueType &value) const -> int {
  for (int i = 0; i < INTERNAL_PAGE_SLOT_CNT; i++) {
    if (page_id_array_[i] == value) {
      return i;
    }
  }
  return INTERNAL_PAGE_SLOT_CNT;
}
/**
 * @brief Helper method to get the value associated with input "index"(a.k.a array
 * offset)
 *
 * @param index The index of the value to get.
 * @return Value at index
 */
/**
 * @brief 辅助方法：获取与输入"index"（即数组偏移量）关联的值。
 *
 * @param index 要获取的值的索引。
 * @return 指定索引处的值
 */
INDEX_TEMPLATE_ARGUMENTS
auto B_PLUS_TREE_INTERNAL_PAGE_TYPE::ValueAt(int index) const -> ValueType {
  //UNIMPLEMENTED("TODO(P2): Add implementation.");
 return page_id_array_[index];
}
INDEX_TEMPLATE_ARGUMENTS
void B_PLUS_TREE_INTERNAL_PAGE_TYPE::SetValueAt(int index, const ValueType &value) { page_id_array_[index] = value; }


// valuetype for internalNode should be page id_t
template class BPlusTreeInternalPage<GenericKey<4>, page_id_t, GenericComparator<4>>;
template class BPlusTreeInternalPage<GenericKey<8>, page_id_t, GenericComparator<8>>;
template class BPlusTreeInternalPage<GenericKey<16>, page_id_t, GenericComparator<16>>;
template class BPlusTreeInternalPage<GenericKey<32>, page_id_t, GenericComparator<32>>;
template class BPlusTreeInternalPage<GenericKey<64>, page_id_t, GenericComparator<64>>;
}  // namespace bustub
