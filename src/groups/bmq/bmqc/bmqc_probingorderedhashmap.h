// Copyright 2026 Bloomberg Finance L.P.
// SPDX-License-Identifier: Apache-2.0
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#ifndef INCLUDED_BMQC_PROBINGORDEREDHASHMAP
#define INCLUDED_BMQC_PROBINGORDEREDHASHMAP

//@PURPOSE: Provide an open addressing hash table with insertion order.
//
//@CLASSES:
//  bmqc::ProbingOrderedHashMap : Hash table with insertion order iteration.
//
//@SEE_ALSO: bmqc_orderedhashmap
//
//@DESCRIPTION: `bmqc::ProbingOrderedHashMap` has the same interface and
// guarantees as `bmqc::OrderedHashMap`, except for bucket related methods.
//
// Elements are kept in pool allocated nodes linked in insertion order.  The
// lookup index is a single array of slots using linear probing with Robin
// Hood ordering.  Each slot stores a node address and the hash of its key, so
// most probes do not touch the node, and growing the index never calls the
// hash function.
//
// The slot of a key is taken from the low bits of its hash, so `HASH` must
// spread keys over the low bits.  Sequential keys with an identity hash are
// a good fit: they use neighboring slots.
//
/// Behavior of insert() routine
///----------------------------
// `end()` taken before `insert()` refers to the newly inserted element.
// `rinsert()` inserts at the front and does not change `end()`.
//
/// Iterator, pointer and reference invalidation
///--------------------------------------------
// Iterators, pointers and references are invalidated only when their element
// is erased.  Growing the index does not invalidate them.
//
/// Exception Safety
///----------------
// `insert` and `rinsert` provide the strong guarantee.
//
/// Thread Safety
///-------------
// Not thread safe.

// BDE
#include <bdlma_pool.h>
#include <bsl_algorithm.h>
#include <bsl_climits.h>
#include <bsl_cstddef.h>
#include <bsl_cstring.h>
#include <bsl_functional.h>
#include <bsl_limits.h>
#include <bsl_stdexcept.h>
#include <bsl_type_traits.h>
#include <bsl_utility.h>
#include <bslalg_hasstliterators.h>
#include <bslma_allocator.h>
#include <bslma_constructionutil.h>
#include <bslma_deallocatorproctor.h>
#include <bslma_default.h>
#include <bslma_destructionutil.h>
#include <bslma_usesbslmaallocator.h>
#include <bslmf_nestedtraitdeclaration.h>
#include <bsls_assert.h>
#include <bsls_objectbuffer.h>
#include <bsls_types.h>

namespace BloombergLP {
namespace bmqc {

// FORWARD DECLARATION
template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
class ProbingOrderedHashMap;

// =================================
// struct ProbingOrderedHashMap_Link
// =================================

/// @brief PRIVATE. Links of the circular insertion order list.
struct ProbingOrderedHashMap_Link {
    // PUBLIC DATA
    ProbingOrderedHashMap_Link* d_next_p;

    ProbingOrderedHashMap_Link* d_prev_p;
};

// =================================
// struct ProbingOrderedHashMap_Node
// =================================

/// @brief PRIVATE. List node holding a possibly unconstructed `VALUE`.
template <class VALUE>
struct ProbingOrderedHashMap_Node : ProbingOrderedHashMap_Link {
    // PUBLIC DATA
    bsls::ObjectBuffer<VALUE> d_value;
};

// =================================
// struct ProbingOrderedHashMap_Slot
// =================================

/// @brief PRIVATE. Index slot; empty when `d_node_p` is null.
struct ProbingOrderedHashMap_Slot {
    // PUBLIC DATA
    ProbingOrderedHashMap_Link* d_node_p;

    bsls::Types::Uint64 d_hash;
};

// ===================================
// class ProbingOrderedHashMap_Iterator
// ===================================

/// @brief PRIVATE. Bidirectional iterator over the insertion order list.
template <class VALUE>
class ProbingOrderedHashMap_Iterator {
  private:
    // PRIVATE TYPES
    typedef typename bsl::remove_cv<VALUE>::type NcType;

    typedef ProbingOrderedHashMap_Iterator<NcType> NcIter;

    typedef ProbingOrderedHashMap_Link Link;

    typedef ProbingOrderedHashMap_Node<NcType> Node;

    // FRIENDS
    template <class M_KEY, class M_VALUE, class M_HASH, class M_VALUE_TYPE>
    friend class ProbingOrderedHashMap;

    friend class ProbingOrderedHashMap_Iterator<const VALUE>;

    template <class VALUE1, class VALUE2>
    friend bool operator==(const ProbingOrderedHashMap_Iterator<VALUE1>&,
                           const ProbingOrderedHashMap_Iterator<VALUE2>&);

    // DATA
    Link* d_link_p;

    // PRIVATE CREATORS

    /// @brief Create an iterator referring to the specified `link`.
    explicit ProbingOrderedHashMap_Iterator(Link* link);

  public:
    // CREATORS

    /// @brief Create a singular iterator.
    ProbingOrderedHashMap_Iterator();

    /// @brief Create an iterator equal to the specified `other`.
    ///
    /// Allows conversion from a mutable to a `const` iterator.
    ProbingOrderedHashMap_Iterator(const NcIter& other);

    // MANIPULATORS

    /// @brief Assign the specified `rhs` to this iterator.
    ///
    /// @return A reference to this iterator.
    ProbingOrderedHashMap_Iterator& operator=(const NcIter& rhs);

    /// @brief Move to the next element.
    ///
    /// @return A reference to this iterator.
    ProbingOrderedHashMap_Iterator& operator++();

    /// @brief Move to the previous element.
    ///
    /// @return A reference to this iterator.
    ProbingOrderedHashMap_Iterator& operator--();

    /// @brief Move to the next element.
    ///
    /// @return The value of this iterator before the move.
    ProbingOrderedHashMap_Iterator operator++(int);

    /// @brief Move to the previous element.
    ///
    /// @return The value of this iterator before the move.
    ProbingOrderedHashMap_Iterator operator--(int);

    // ACCESSORS

    /// @brief Access the referred element.
    ///
    /// @return A reference to the element.
    VALUE& operator*() const;

    /// @brief Access the referred element.
    ///
    /// @return The address of the element.
    VALUE* operator->() const;
};

// FREE OPERATORS

/// @brief Compare iterators for equality.
///
/// @return `true` if the specified `lhs` and `rhs` refer to the same
///         position, and `false` otherwise.
template <class VALUE1, class VALUE2>
bool operator==(const ProbingOrderedHashMap_Iterator<VALUE1>& lhs,
                const ProbingOrderedHashMap_Iterator<VALUE2>& rhs);

/// @brief Compare iterators for inequality.
///
/// @return `true` if the specified `lhs` and `rhs` refer to different
///         positions, and `false` otherwise.
template <class VALUE1, class VALUE2>
bool operator!=(const ProbingOrderedHashMap_Iterator<VALUE1>& lhs,
                const ProbingOrderedHashMap_Iterator<VALUE2>& rhs);

// ===========================
// class ProbingOrderedHashMap
// ===========================

/// @brief Open addressing hash table iterated in insertion order.
template <class KEY,
          class VALUE,
          class HASH       = bsl::hash<KEY>,
          class VALUE_TYPE = bsl::pair<const KEY, VALUE> >
class ProbingOrderedHashMap {
  private:
    // PRIVATE TYPES
    typedef ProbingOrderedHashMap_Link             Link;
    typedef ProbingOrderedHashMap_Node<VALUE_TYPE> Node;
    typedef ProbingOrderedHashMap_Slot             Slot;
    typedef bsls::Types::Uint64                    HashType;

    enum {
        /// Smallest non-zero number of slots.  Must be a power of 2.
        k_MIN_CAPACITY = 16,

        /// Maximum load factor is `k_LOAD_NUMERATOR / k_LOAD_DENOMINATOR`.
        k_LOAD_NUMERATOR   = 3,
        k_LOAD_DENOMINATOR = 4
    };

  public:
    // TYPES
    typedef KEY key_type;

    typedef VALUE_TYPE value_type;

    typedef bslma::Allocator* allocator_type;

    typedef HASH hasher;

    typedef ProbingOrderedHashMap_Iterator<value_type> iterator;

    typedef ProbingOrderedHashMap_Iterator<const value_type> const_iterator;

  private:
    // DATA
    bslma::Allocator* d_allocator_p;

    /// Owns all nodes, including the sentinel.
    bdlma::Pool d_nodePool;

    /// Array of `d_capacity` slots, or null if `0 == d_capacity`.
    Slot* d_slots_p;

    /// Node referred by `end()`.
    Link* d_sentinel_p;

    size_t d_size;

    /// Number of slots: zero or a power of 2.
    size_t d_capacity;

    // PRIVATE CLASS METHODS

    /// @brief Get the key of the specified `value`.
    ///
    /// @return A reference to the key.
    static const KEY& getKey(const bsl::pair<const KEY, VALUE>& value);

    /// @brief Get the key of the specified `value`.
    ///
    /// @return The `value` itself.
    static const KEY& getKey(const KEY& value);

    /// @brief Get the element held by the specified `link`.
    ///
    /// @return A reference to the element.
    static value_type& valueOf(Link* link);

    /// @brief Hash the specified `key`.
    ///
    /// @return The hash of `key`.
    static HashType hashKey(const KEY& key);

    // PRIVATE ACCESSORS

    /// @brief Find the preferred slot for the specified `hash`.
    ///
    /// @return The slot index.
    size_t homeIndex(HashType hash) const;

    /// @brief Get how far the specified `index` is from the preferred slot
    ///        of the specified `hash`.
    ///
    /// @return The probe distance.
    size_t distance(size_t index, HashType hash) const;

    /// @brief Probe for the specified `key` having the specified `hash`.
    ///
    /// The behavior is undefined unless `0 < d_capacity`.
    ///
    /// @param[out] index The slot holding `key`, or the slot where `key`
    ///                   would be placed if absent.
    /// @param[out] dist  The probe distance of `index`.
    ///
    /// @return `true` if `key` is present, and `false` otherwise.
    bool
    probe(const KEY& key, HashType hash, size_t* index, size_t* dist) const;

    /// @brief Probe for the specified `key` having the specified `hash`.
    ///
    /// The behavior is undefined unless `0 < d_capacity`.
    ///
    /// @return The index of the slot holding `key`, or `d_capacity` if
    ///         `key` is absent.
    size_t findSlot(const KEY& key, HashType hash) const;

    /// @brief Probe for the specified `link` having the specified `hash`.
    ///
    /// The behavior is undefined unless `link` is in this container.
    ///
    /// @return The index of the slot holding `link`.
    size_t findSlotOfNode(const Link* link, HashType hash) const;

    /// @brief Get how many elements fit in the specified `capacity` slots
    ///        without exceeding the maximum load.
    ///
    /// @return The maximum number of elements.
    static size_t maxElements(size_t capacity);

    /// @brief Check if one more element would exceed the maximum load.
    ///
    /// @return `true` if the index must grow before an insertion.
    bool isFullForInsert() const;

    // PRIVATE MANIPULATORS

    /// @brief Allocate an uninitialized node from the pool.
    ///
    /// @return The new node.
    Link* allocateNode();

    /// @brief Rebuild the index with the specified `newCapacity` slots.
    ///
    /// The behavior is undefined unless `newCapacity` is a power of 2 large
    /// enough to hold all elements.
    void rehash(size_t newCapacity);

    /// @brief Put the specified `entry` into the index.
    ///
    /// Within a probe chain, entries are kept ordered by their probe
    /// distance (Robin Hood hashing).  The behavior is undefined unless the
    /// index has an empty slot, and `index` is where a probe for `entry`
    /// stops.
    ///
    /// @param entry The entry to place.
    /// @param index The slot to start from.
    /// @param dist  The probe distance of `index` for `entry`.
    void placeSlot(Slot entry, size_t index, size_t dist);

    /// @brief Empty the slot at the specified `index` keeping probe chains
    ///        valid.
    void eraseSlot(size_t index);

    /// @brief Destroy all elements, leaving the index unchanged.
    void destroyElements();

    /// @brief Destroy all elements and free the index.
    void release();

    /// @brief Unlink, destroy and free the element node `link`.
    ///
    /// @param link A node of this container that is not the sentinel.
    void destroyNode(Link* link);

    /// @brief Insert the specified `value` if its key is absent.
    ///
    /// @param value  The value to insert.
    /// @param atBack Insert at the back if `true`, at the front otherwise.
    ///
    /// @return The element having the key of `value`, and `true` if it was
    ///         inserted.
    bsl::pair<iterator, bool> insertImp(const value_type& value, bool atBack);

  public:
    // TRAITS
    BSLMF_NESTED_TRAIT_DECLARATION(ProbingOrderedHashMap,
                                   bslma::UsesBslmaAllocator)

    // CREATORS

    /// @brief Create an empty container.
    ///
    /// @param basicAllocator Allocator to supply memory; default if null.
    explicit ProbingOrderedHashMap(bslma::Allocator* basicAllocator = 0);

    /// @brief Create an empty container able to hold `numElements` without
    ///        growing the index.
    ///
    /// @param numElements    Number of elements to reserve room for.
    /// @param basicAllocator Allocator to supply memory; default if null.
    explicit ProbingOrderedHashMap(size_t            numElements,
                                   bslma::Allocator* basicAllocator = 0);

    /// @brief Create a container with the same elements, in the same order,
    ///        as the specified `other`.
    ///
    /// @param other          The container to copy.
    /// @param basicAllocator Allocator to supply memory; default if null.
    ProbingOrderedHashMap(const ProbingOrderedHashMap& other,
                          bslma::Allocator*            basicAllocator = 0);

    /// @brief Destroy this object and all its elements.
    ~ProbingOrderedHashMap();

    // MANIPULATORS

    /// @brief Replace the elements with those of the specified `other`.
    ///
    /// @return A reference to this object.
    ProbingOrderedHashMap& operator=(const ProbingOrderedHashMap& other);

    /// @brief Get the first element.
    ///
    /// @return An iterator to the first element, or `end()` if empty.
    iterator begin();

    /// @brief Get the past-the-end position.
    ///
    /// @return The past-the-end iterator.
    iterator end();

    /// @brief Remove all elements, keeping the allocated index.
    void clear();

    /// @brief Remove the element at the specified `position`.
    ///
    /// The behavior is undefined unless `position` refers to an element of
    /// this container.
    ///
    /// @return An iterator to the element following the removed one.
    iterator erase(const_iterator position);

    /// @brief Remove the element having the specified `key`, if any.
    ///
    /// @return 1 if an element was removed, and 0 otherwise.
    size_t erase(const key_type& key);

    /// @brief Remove the elements in the range [`first`, `last`).
    ///
    /// @return `last`.
    const_iterator erase(const_iterator first, const_iterator last);

    /// @brief Find the element having the specified `key`.
    ///
    /// @return An iterator to the element, or `end()` if absent.
    iterator find(const key_type& key);

    /// @brief Insert the specified `value` at the back if its key is absent.
    ///
    /// @return The element having the key of `value`, and `true` if it was
    ///         inserted.
    bsl::pair<iterator, bool> insert(const value_type& value);

    /// @brief Insert the specified `value` at the front if its key is absent.
    ///
    /// @return The element having the key of `value`, and `true` if it was
    ///         inserted.
    bsl::pair<iterator, bool> rinsert(const value_type& value);

    /// @brief Make room for the specified `numElements` without growing the
    ///        index or allocating nodes.
    ///
    /// @throw bsl::length_error If the index cannot be that large.
    void reserve(size_t numElements);

    // ACCESSORS

    /// @brief Get the first element.
    ///
    /// @return An iterator to the first element, or `end()` if empty.
    const_iterator begin() const;
    const_iterator cbegin() const;

    /// @brief Get the past-the-end position.
    ///
    /// @return The past-the-end iterator.
    const_iterator end() const;
    const_iterator cend() const;

    /// @brief Count elements having the specified `key`.
    ///
    /// @return 1 if `key` is present, and 0 otherwise.
    size_t count(const key_type& key) const;

    /// @brief Check if the container is empty.
    ///
    /// @return `true` if there are no elements, and `false` otherwise.
    bool empty() const;

    /// @brief Find the element having the specified `key`.
    ///
    /// @return An iterator to the element, or `end()` if absent.
    const_iterator find(const key_type& key) const;

    /// @brief Get the number of elements.
    ///
    /// @return The number of elements.
    size_t size() const;

    /// @brief Get the allocator.
    ///
    /// @return The allocator used by this object.
    allocator_type get_allocator() const;
};

// ============================================================================
//                             INLINE DEFINITIONS
// ============================================================================

// ------------------------------------
// class ProbingOrderedHashMap_Iterator
// ------------------------------------

// PRIVATE CREATORS
template <class VALUE>
inline ProbingOrderedHashMap_Iterator<VALUE>::ProbingOrderedHashMap_Iterator(
    Link* link)
: d_link_p(link)
{
}

// CREATORS
template <class VALUE>
inline ProbingOrderedHashMap_Iterator<VALUE>::ProbingOrderedHashMap_Iterator()
: d_link_p(0)
{
}

template <class VALUE>
inline ProbingOrderedHashMap_Iterator<VALUE>::ProbingOrderedHashMap_Iterator(
    const NcIter& other)
: d_link_p(other.d_link_p)
{
}

// MANIPULATORS
template <class VALUE>
inline ProbingOrderedHashMap_Iterator<VALUE>&
ProbingOrderedHashMap_Iterator<VALUE>::operator=(const NcIter& rhs)
{
    d_link_p = rhs.d_link_p;
    return *this;
}

template <class VALUE>
inline ProbingOrderedHashMap_Iterator<VALUE>&
ProbingOrderedHashMap_Iterator<VALUE>::operator++()
{
    BSLS_ASSERT_SAFE(d_link_p);
    d_link_p = d_link_p->d_next_p;
    return *this;
}

template <class VALUE>
inline ProbingOrderedHashMap_Iterator<VALUE>&
ProbingOrderedHashMap_Iterator<VALUE>::operator--()
{
    BSLS_ASSERT_SAFE(d_link_p);
    d_link_p = d_link_p->d_prev_p;
    return *this;
}

template <class VALUE>
inline ProbingOrderedHashMap_Iterator<VALUE>
ProbingOrderedHashMap_Iterator<VALUE>::operator++(int)
{
    ProbingOrderedHashMap_Iterator rc(*this);
    ++*this;
    return rc;
}

template <class VALUE>
inline ProbingOrderedHashMap_Iterator<VALUE>
ProbingOrderedHashMap_Iterator<VALUE>::operator--(int)
{
    ProbingOrderedHashMap_Iterator rc(*this);
    --*this;
    return rc;
}

// ACCESSORS
template <class VALUE>
inline VALUE& ProbingOrderedHashMap_Iterator<VALUE>::operator*() const
{
    BSLS_ASSERT_SAFE(d_link_p);
    return static_cast<Node*>(d_link_p)->d_value.object();
}

template <class VALUE>
inline VALUE* ProbingOrderedHashMap_Iterator<VALUE>::operator->() const
{
    BSLS_ASSERT_SAFE(d_link_p);
    return &static_cast<Node*>(d_link_p)->d_value.object();
}

// FREE OPERATORS
template <class VALUE1, class VALUE2>
inline bool operator==(const ProbingOrderedHashMap_Iterator<VALUE1>& lhs,
                       const ProbingOrderedHashMap_Iterator<VALUE2>& rhs)
{
    return lhs.d_link_p == rhs.d_link_p;
}

template <class VALUE1, class VALUE2>
inline bool operator!=(const ProbingOrderedHashMap_Iterator<VALUE1>& lhs,
                       const ProbingOrderedHashMap_Iterator<VALUE2>& rhs)
{
    return !(lhs == rhs);
}

// ---------------------------
// class ProbingOrderedHashMap
// ---------------------------

// PRIVATE CLASS METHODS
template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline const KEY& ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::getKey(
    const bsl::pair<const KEY, VALUE>& value)
{
    return value.first;
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline const KEY&
ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::getKey(const KEY& value)
{
    return value;
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline
    typename ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::value_type&
    ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::valueOf(Link* link)
{
    return static_cast<Node*>(link)->d_value.object();
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline typename ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::HashType
ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::hashKey(const KEY& key)
{
    return static_cast<HashType>(HASH()(key));
}

// PRIVATE ACCESSORS
template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline size_t ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::homeIndex(
    HashType hash) const
{
    return static_cast<size_t>(hash) & (d_capacity - 1);
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline size_t ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::distance(
    size_t   index,
    HashType hash) const
{
    return (index - homeIndex(hash)) & (d_capacity - 1);
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline bool
ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::probe(const KEY& key,
                                                           HashType   hash,
                                                           size_t*    index,
                                                           size_t* dist) const
{
    BSLS_ASSERT_SAFE(0 < d_capacity);
    BSLS_ASSERT_SAFE(index);
    BSLS_ASSERT_SAFE(dist);

    const size_t mask = d_capacity - 1;
    size_t       i    = homeIndex(hash);
    for (size_t d = 0;; ++d) {
        const Slot& slot = d_slots_p[i];
        if (!slot.d_node_p || distance(i, slot.d_hash) < d) {
            *index = i;
            *dist  = d;
            return false;  // RETURN
        }
        if (slot.d_hash == hash && getKey(valueOf(slot.d_node_p)) == key) {
            *index = i;
            *dist  = d;
            return true;  // RETURN
        }
        i = (i + 1) & mask;
    }
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline size_t ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::findSlot(
    const KEY& key,
    HashType   hash) const
{
    BSLS_ASSERT_SAFE(0 < d_capacity);

    size_t index;
    size_t dist;
    return probe(key, hash, &index, &dist) ? index : d_capacity;
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline size_t
ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::findSlotOfNode(
    const Link* link,
    HashType    hash) const
{
    const size_t mask  = d_capacity - 1;
    size_t       index = homeIndex(hash);
    while (d_slots_p[index].d_node_p != link) {
        BSLS_ASSERT_SAFE(d_slots_p[index].d_node_p);
        index = (index + 1) & mask;
    }
    return index;
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline size_t ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::maxElements(
    size_t capacity)
{
    return capacity / k_LOAD_DENOMINATOR * k_LOAD_NUMERATOR;
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline bool
ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::isFullForInsert() const
{
    return maxElements(d_capacity) < d_size + 1;
}

// PRIVATE MANIPULATORS
template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline ProbingOrderedHashMap_Link*
ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::allocateNode()
{
    return static_cast<Link*>(d_nodePool.allocate());
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
void ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::rehash(
    size_t newCapacity)
{
    BSLS_ASSERT_SAFE(0 == (newCapacity & (newCapacity - 1)));
    BSLS_ASSERT_SAFE(d_size <= maxElements(newCapacity));

    Slot* const  oldSlots    = d_slots_p;
    const size_t oldCapacity = d_capacity;

    d_slots_p = static_cast<Slot*>(
        d_allocator_p->allocate(newCapacity * sizeof(Slot)));
    bsl::memset(d_slots_p, 0, newCapacity * sizeof(Slot));
    d_capacity = newCapacity;

    for (size_t i = 0; i < oldCapacity; ++i) {
        if (oldSlots[i].d_node_p) {
            placeSlot(oldSlots[i], homeIndex(oldSlots[i].d_hash), 0);
        }
    }

    if (oldSlots) {
        d_allocator_p->deallocate(oldSlots);
    }
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline void
ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::placeSlot(Slot   entry,
                                                               size_t index,
                                                               size_t dist)
{
    const size_t mask = d_capacity - 1;
    for (; d_slots_p[index].d_node_p; ++dist) {
        const size_t slotDist = distance(index, d_slots_p[index].d_hash);
        if (slotDist < dist) {
            const Slot evicted = d_slots_p[index];
            d_slots_p[index]   = entry;
            entry              = evicted;
            dist               = slotDist;
        }
        index = (index + 1) & mask;
    }
    d_slots_p[index] = entry;
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline void
ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::eraseSlot(size_t index)
{
    // Backward shift deletion: shift the rest of the probe chain back by one,
    // stopping at an empty slot or at an entry already in its home slot.
    const size_t mask = d_capacity - 1;
    size_t       hole = index;
    size_t       next = (hole + 1) & mask;
    while (d_slots_p[next].d_node_p &&
           0 != distance(next, d_slots_p[next].d_hash)) {
        d_slots_p[hole] = d_slots_p[next];
        hole            = next;
        next            = (next + 1) & mask;
    }
    d_slots_p[hole].d_node_p = 0;
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
void ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::destroyElements()
{
    Link* link = d_sentinel_p->d_next_p;
    while (link != d_sentinel_p) {
        Link* next = link->d_next_p;
        bslma::DestructionUtil::destroy(&valueOf(link));
        d_nodePool.deallocate(link);
        link = next;
    }
    d_sentinel_p->d_next_p = d_sentinel_p;
    d_sentinel_p->d_prev_p = d_sentinel_p;
    d_size                 = 0;
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
void ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::release()
{
    destroyElements();
    if (d_slots_p) {
        d_allocator_p->deallocate(d_slots_p);
        d_slots_p  = 0;
        d_capacity = 0;
    }
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline void
ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::destroyNode(Link* link)
{
    BSLS_ASSERT_SAFE(link);
    BSLS_ASSERT_SAFE(link != d_sentinel_p);

    link->d_prev_p->d_next_p = link->d_next_p;
    link->d_next_p->d_prev_p = link->d_prev_p;
    bslma::DestructionUtil::destroy(&valueOf(link));
    d_nodePool.deallocate(link);
    --d_size;
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
bsl::pair<
    typename ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::iterator,
    bool>
ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::insertImp(
    const value_type& value,
    bool              atBack)
{
    const KEY&     key  = getKey(value);
    const HashType hash = hashKey(key);

    size_t index = 0;
    size_t dist  = 0;
    if (0 != d_size && probe(key, hash, &index, &dist)) {
        return bsl::make_pair(iterator(d_slots_p[index].d_node_p),
                              false);  // RETURN
    }

    if (isFullForInsert()) {
        // Reserve nodes for the whole new index, so they are allocated in
        // bulk.
        reserve(maxElements(
            bsl::max(2 * d_capacity, static_cast<size_t>(k_MIN_CAPACITY))));
        index = homeIndex(hash);
        dist  = 0;
    }
    else if (0 == d_size) {
        index = homeIndex(hash);
    }

    // `end()` must refer to the new element after a back insertion, so the
    // value goes into the current sentinel and a fresh node becomes the
    // sentinel.
    Link*                                  newNode = allocateNode();
    bslma::DeallocatorProctor<bdlma::Pool> proctor(newNode, &d_nodePool);

    Link* elementNode = atBack ? d_sentinel_p : newNode;
    bslma::ConstructionUtil::construct(&valueOf(elementNode),
                                       d_allocator_p,
                                       value);
    proctor.release();

    Link* prev;
    if (atBack) {
        d_sentinel_p = newNode;
        prev         = elementNode;
    }
    else {
        prev = d_sentinel_p;
    }
    // Insert `newNode` right after `prev`.
    newNode->d_prev_p        = prev;
    newNode->d_next_p        = prev->d_next_p;
    prev->d_next_p->d_prev_p = newNode;
    prev->d_next_p           = newNode;

    const Slot entry = {elementNode, hash};
    placeSlot(entry, index, dist);
    ++d_size;

    return bsl::make_pair(iterator(elementNode), true);
}

// CREATORS
template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::
    ProbingOrderedHashMap(bslma::Allocator* basicAllocator)
: d_allocator_p(bslma::Default::allocator(basicAllocator))
, d_nodePool(sizeof(Node), d_allocator_p)
, d_slots_p(0)
, d_sentinel_p(0)
, d_size(0)
, d_capacity(0)
{
    d_sentinel_p           = allocateNode();
    d_sentinel_p->d_next_p = d_sentinel_p;
    d_sentinel_p->d_prev_p = d_sentinel_p;
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::
    ProbingOrderedHashMap(size_t numElements, bslma::Allocator* basicAllocator)
: d_allocator_p(bslma::Default::allocator(basicAllocator))
, d_nodePool(sizeof(Node), d_allocator_p)
, d_slots_p(0)
, d_sentinel_p(0)
, d_size(0)
, d_capacity(0)
{
    d_sentinel_p           = allocateNode();
    d_sentinel_p->d_next_p = d_sentinel_p;
    d_sentinel_p->d_prev_p = d_sentinel_p;
    reserve(numElements);
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::
    ProbingOrderedHashMap(const ProbingOrderedHashMap& other,
                          bslma::Allocator*            basicAllocator)
: d_allocator_p(bslma::Default::allocator(basicAllocator))
, d_nodePool(sizeof(Node), d_allocator_p)
, d_slots_p(0)
, d_sentinel_p(0)
, d_size(0)
, d_capacity(0)
{
    d_sentinel_p           = allocateNode();
    d_sentinel_p->d_next_p = d_sentinel_p;
    d_sentinel_p->d_prev_p = d_sentinel_p;

    // The destructor does not run if the constructor throws.
    try {
        *this = other;
    }
    catch (...) {
        release();
        throw;
    }
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::
    ~ProbingOrderedHashMap()
{
    release();
}

// MANIPULATORS
template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>&
ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::operator=(
    const ProbingOrderedHashMap& other)
{
    if (this != &other) {
        clear();
        reserve(other.size());
        for (const_iterator cit = other.begin(); cit != other.end(); ++cit) {
            insert(*cit);
        }
    }
    return *this;
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline typename ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::iterator
ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::begin()
{
    return iterator(d_sentinel_p->d_next_p);
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline typename ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::iterator
ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::end()
{
    return iterator(d_sentinel_p);
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
void ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::clear()
{
    destroyElements();
    if (d_slots_p) {
        bsl::memset(d_slots_p, 0, d_capacity * sizeof(Slot));
    }
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline typename ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::iterator
ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::erase(
    const_iterator position)
{
    Link* link = position.d_link_p;
    BSLS_ASSERT_SAFE(link != d_sentinel_p);

    Link* next = link->d_next_p;
    eraseSlot(findSlotOfNode(link, hashKey(getKey(valueOf(link)))));
    destroyNode(link);
    return iterator(next);
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline size_t
ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::erase(const key_type& key)
{
    if (0 == d_size) {
        return 0;  // RETURN
    }

    const size_t index = findSlot(key, hashKey(key));
    if (index == d_capacity) {
        return 0;  // RETURN
    }

    Link* link = d_slots_p[index].d_node_p;
    eraseSlot(index);
    destroyNode(link);
    return 1;
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
typename ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::const_iterator
ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::erase(
    const_iterator first,
    const_iterator last)
{
    while (first != last) {
        first = erase(first);
    }
    return first;
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline typename ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::iterator
ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::find(const key_type& key)
{
    if (0 == d_size) {
        return end();  // RETURN
    }

    const size_t index = findSlot(key, hashKey(key));
    return index == d_capacity ? end() : iterator(d_slots_p[index].d_node_p);
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline bsl::pair<
    typename ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::iterator,
    bool>
ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::insert(
    const value_type& value)
{
    return insertImp(value, true);
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline bsl::pair<
    typename ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::iterator,
    bool>
ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::rinsert(
    const value_type& value)
{
    return insertImp(value, false);
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
void ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::reserve(
    size_t numElements)
{
    const size_t k_MAX_CAPACITY = bsl::numeric_limits<size_t>::max() /
                                  sizeof(Slot);

    size_t newCapacity = k_MIN_CAPACITY;
    while (maxElements(newCapacity) < numElements) {
        if (k_MAX_CAPACITY / 2 < newCapacity) {
            throw bsl::length_error(
                "ProbingOrderedHashMap: too many elements");
        }
        newCapacity *= 2;
    }
    if (d_capacity < newCapacity) {
        rehash(newCapacity);
    }
    if (d_size < numElements) {
        d_nodePool.reserveCapacity(static_cast<int>(
            bsl::min(numElements - d_size, static_cast<size_t>(INT_MAX))));
    }
}

// ACCESSORS
template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline typename ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::
    const_iterator
    ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::begin() const
{
    return const_iterator(d_sentinel_p->d_next_p);
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline typename ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::
    const_iterator
    ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::cbegin() const
{
    return begin();
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline typename ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::
    const_iterator
    ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::end() const
{
    return const_iterator(d_sentinel_p);
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline typename ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::
    const_iterator
    ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::cend() const
{
    return end();
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline size_t ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::count(
    const key_type& key) const
{
    return end() == find(key) ? 0 : 1;
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline bool ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::empty() const
{
    return 0 == d_size;
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline typename ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::
    const_iterator
    ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::find(
        const key_type& key) const
{
    if (0 == d_size) {
        return end();  // RETURN
    }

    const size_t index = findSlot(key, hashKey(key));
    return index == d_capacity ? end()
                               : const_iterator(d_slots_p[index].d_node_p);
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline size_t ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::size() const
{
    return d_size;
}

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
inline typename ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::
    allocator_type
    ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE>::get_allocator() const
{
    return d_allocator_p;
}

}  // close package namespace

namespace bslalg {

template <class KEY, class VALUE, class HASH, class VALUE_TYPE>
struct HasStlIterators<
    bmqc::ProbingOrderedHashMap<KEY, VALUE, HASH, VALUE_TYPE> >
: bsl::true_type {};

}  // close namespace bslalg

}  // close enterprise namespace

#endif
