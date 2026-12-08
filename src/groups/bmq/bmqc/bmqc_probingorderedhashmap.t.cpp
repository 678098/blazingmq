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

#include <bmqc_probingorderedhashmap.h>

#include <bmqc_orderedhashmap.h>

// BDE
#include <bsl_algorithm.h>
#include <bsl_iostream.h>
#include <bsl_limits.h>
#include <bsl_map.h>
#include <bsl_memory.h>
#include <bsl_stdexcept.h>
#include <bsl_string.h>
#include <bsl_unordered_map.h>
#include <bsl_utility.h>
#include <bsl_vector.h>
#include <bslh_hash.h>
#include <bslma_allocator.h>
#include <bslma_newdeleteallocator.h>
#include <bslma_testallocator.h>
#include <bsls_timeutil.h>
#include <bsls_types.h>

// TEST DRIVER
#include <bmqtst_table.h>
#include <bmqtst_testhelper.h>

// CONVENIENCE
using namespace BloombergLP;
using namespace bsl;

namespace {

typedef bmqc::ProbingOrderedHashMap<size_t, size_t> SizeMap;
typedef SizeMap::iterator                           SizeIter;
typedef SizeMap::const_iterator                     SizeConstIter;
typedef bsl::pair<SizeIter, bool>                   SizeRc;

/// @brief Advance the specified `state` of a linear congruential generator.
///
/// @return A pseudo random number.
bsls::Types::Uint64 nextRandom(bsls::Types::Uint64* state)
{
    BSLS_ASSERT_OPT(state);

    *state = *state * 6364136223846793005ULL + 1442695040888963407ULL;
    return *state >> 17;
}

/// @brief Hash function mapping every key to the same slot.
struct ConstantHasher {
    size_t operator()(size_t) const { return 0; }
};

/// @brief Hash function mapping all keys near the last slot, so probe
///        chains wrap around the end of the index.
struct WrapHasher {
    size_t operator()(size_t key) const { return ~size_t(0) - key % 3; }
};

/// @brief Key counting destructor calls.
struct TestKeyType {
    // CLASS DATA
    static size_t s_numDeletions;

    // DATA
    size_t d_a;

    // CREATORS
    TestKeyType(size_t a)
    : d_a(a)
    {
    }

    ~TestKeyType() { ++s_numDeletions; }
};

size_t TestKeyType::s_numDeletions = 0;

bool operator==(const TestKeyType& lhs, const TestKeyType& rhs)
{
    return lhs.d_a == rhs.d_a;
}

template <class HASH_ALGORITHM>
void hashAppend(HASH_ALGORITHM& hashAlgo, const TestKeyType& key)
{
    using bslh::hashAppend;
    hashAppend(hashAlgo, key.d_a);
}

/// @brief Value counting destructor calls.
struct TestValueType {
    // CLASS DATA
    static size_t s_numDeletions;

    // DATA
    size_t d_b;

    // CREATORS
    TestValueType(size_t b)
    : d_b(b)
    {
    }

    ~TestValueType() { ++s_numDeletions; }
};

size_t TestValueType::s_numDeletions = 0;

/// @brief Check that the specified `map` holds exactly the keys of the
///        specified `model`, in the same order, each mapped to `3 * key`.
template <class MAP>
void verifyAgainstModel(const MAP& map, const bsl::vector<size_t>& model)
{
    BMQTST_ASSERT_EQ(model.size(), map.size());
    BMQTST_ASSERT_EQ(model.empty(), map.empty());

    typename MAP::const_iterator cit = map.begin();
    for (size_t i = 0; i < model.size(); ++i, ++cit) {
        BMQTST_ASSERT_D(i, cit != map.end());
        BMQTST_ASSERT_EQ_D(i, model[i], cit->first);
        BMQTST_ASSERT_EQ_D(i, 3 * model[i], cit->second);
        BMQTST_ASSERT_D(i, map.find(model[i]) == cit);
    }
    BMQTST_ASSERT(cit == map.end());
}

/// @brief Apply random operations to a map and to a simple model, and check
///        that both always agree.
///
/// @param numOps      Number of random operations.
/// @param keyRange    Keys are taken from [0, `keyRange`).
/// @param verifyEvery Full comparison is done once per this many operations.
template <class HASH>
void runModelTest(size_t numOps, size_t keyRange, size_t verifyEvery)
{
    typedef bmqc::ProbingOrderedHashMap<size_t, size_t, HASH> Map;
    typedef typename Map::iterator                            Iter;
    typedef bsl::pair<Iter, bool>                             Rc;

    Map                 map(bmqtst::TestHelperUtil::allocator());
    bsl::vector<size_t> model(bmqtst::TestHelperUtil::allocator());
    bsls::Types::Uint64 rng = 12345;

    for (size_t op = 0; op < numOps; ++op) {
        const size_t key    = nextRandom(&rng) % keyRange;
        const size_t action = nextRandom(&rng) % 10;

        bsl::vector<size_t>::iterator modelIt = bsl::find(model.begin(),
                                                          model.end(),
                                                          key);
        const bool                    present = modelIt != model.end();

        switch (action) {
        case 0:
        case 1:
        case 2: {
            Rc rc = map.insert(bsl::make_pair(key, 3 * key));
            BMQTST_ASSERT_EQ_D(op, !present, rc.second);
            BMQTST_ASSERT_EQ_D(op, key, rc.first->first);
            if (!present) {
                model.emplace_back(key);
            }
        } break;
        case 3: {
            Rc rc = map.rinsert(bsl::make_pair(key, 3 * key));
            BMQTST_ASSERT_EQ_D(op, !present, rc.second);
            BMQTST_ASSERT_EQ_D(op, key, rc.first->first);
            if (!present) {
                model.insert(model.begin(), key);
            }
        } break;
        case 4:
        case 5: {
            BMQTST_ASSERT_EQ_D(op, present ? 1U : 0U, map.erase(key));
            if (present) {
                model.erase(modelIt);
            }
        } break;
        case 6:
        case 7: {
            Iter it = map.find(key);
            BMQTST_ASSERT_EQ_D(op, present, it != map.end());
            if (present) {
                Iter next = it;
                ++next;
                BMQTST_ASSERT_D(op, map.erase(it) == next);
                model.erase(modelIt);
            }
        } break;
        case 8: {
            map.reserve(map.size() + nextRandom(&rng) % keyRange);
        } break;
        default: {
            if (0 == nextRandom(&rng) % 50) {
                map.clear();
                model.clear();
            }
        } break;
        }

        if (0 == op % verifyEvery) {
            verifyAgainstModel(map, model);
        }
    }

    verifyAgainstModel(map, model);
}

/// @brief Value whose copy constructor throws after a set number of copies.
struct ThrowingValue {
    // CLASS DATA

    /// Number of copies left before one throws; negative means never.
    static int s_copiesLeft;

    /// Number of live objects.
    static int s_numAlive;

    // CREATORS
    ThrowingValue() { ++s_numAlive; }

    ThrowingValue(const ThrowingValue&)
    {
        if (0 == s_copiesLeft) {
            throw s_copiesLeft;
        }
        if (0 < s_copiesLeft) {
            --s_copiesLeft;
        }
        ++s_numAlive;
    }

    ~ThrowingValue() { --s_numAlive; }
};

int ThrowingValue::s_copiesLeft = -1;
int ThrowingValue::s_numAlive   = 0;

}  // close unnamed namespace

// ============================================================================
//                                    TESTS
// ----------------------------------------------------------------------------

static void test1_breathingTest()
// ------------------------------------------------------------------------
// BREATHING TEST
// ------------------------------------------------------------------------
{
    bmqtst::TestHelper::printTestName("BREATHING TEST");

    typedef bmqc::ProbingOrderedHashMap<size_t, bsl::string> MyMapType;
    typedef MyMapType::iterator                              IterType;

    const bsl::string s("foo", bmqtst::TestHelperUtil::allocator());

    MyMapType        map(bmqtst::TestHelperUtil::allocator());
    const MyMapType& cmap = map;
    BMQTST_ASSERT(map.begin() == map.end());
    BMQTST_ASSERT(cmap.begin() == cmap.end());

    map.clear();

    BMQTST_ASSERT_EQ(0U, map.count(1));
    BMQTST_ASSERT_EQ(0U, map.erase(1));
    BMQTST_ASSERT(map.end() == map.find(1));
    BMQTST_ASSERT(cmap.end() == cmap.find(1));
    BMQTST_ASSERT(cmap.empty());
    BMQTST_ASSERT_EQ(0U, cmap.size());

    bsl::pair<IterType, bool> rc = map.insert(bsl::make_pair(1, s));
    BMQTST_ASSERT(rc.second);
    BMQTST_ASSERT(rc.first != map.end());
    BMQTST_ASSERT_EQ(1U, rc.first->first);
    BMQTST_ASSERT_EQ(s, rc.first->second);
    BMQTST_ASSERT_EQ(1U, cmap.count(1));
    BMQTST_ASSERT(cmap.find(1) == rc.first);
    BMQTST_ASSERT_EQ(1U, cmap.size());
    BMQTST_ASSERT(!cmap.empty());

    BMQTST_ASSERT_EQ(1U, map.erase(1));
    BMQTST_ASSERT(map.begin() == map.end());
    BMQTST_ASSERT(cmap.end() == cmap.find(1));
    BMQTST_ASSERT(map.get_allocator() == bmqtst::TestHelperUtil::allocator());
}

static void test2_insert()
// ------------------------------------------------------------------------
// INSERT
//
// Concerns:
//   Elements inserted at the back are iterated in insertion order, both
//   forward and backward, while the index grows.
// ------------------------------------------------------------------------
{
    bmqtst::TestHelper::printTestName("INSERT");

    const size_t k_NUM_ELEMENTS = 100 * 1000;

    SizeMap map(bmqtst::TestHelperUtil::allocator());
    for (size_t i = 0; i < k_NUM_ELEMENTS; ++i) {
        SizeRc rc = map.insert(bsl::make_pair(i, i + 1));
        BMQTST_ASSERT_D(i, rc.second);
        BMQTST_ASSERT_EQ_D(i, i, rc.first->first);
        BMQTST_ASSERT_EQ_D(i, i + 1, rc.first->second);
    }
    BMQTST_ASSERT_EQ(k_NUM_ELEMENTS, map.size());

    const SizeMap& cmap = map;
    size_t         i    = 0;
    for (SizeConstIter cit = cmap.begin(); cit != cmap.end(); ++cit, ++i) {
        BMQTST_ASSERT_EQ_D(i, i, cit->first);
        BMQTST_ASSERT_EQ_D(i, i + 1, cit->second);
    }
    BMQTST_ASSERT_EQ(k_NUM_ELEMENTS, i);

    SizeConstIter cit = cmap.end();
    while (cit != cmap.begin()) {
        --cit;
        --i;
        BMQTST_ASSERT_EQ_D(i, i, cit->first);
    }
    BMQTST_ASSERT_EQ(0U, i);

    for (i = 0; i < k_NUM_ELEMENTS; ++i) {
        SizeRc rc = map.insert(bsl::make_pair(i, 0));
        BMQTST_ASSERT_D(i, !rc.second);
        BMQTST_ASSERT_D(i, rc.first == map.find(i));
        BMQTST_ASSERT_EQ_D(i, i + 1, rc.first->second);
    }
    BMQTST_ASSERT_EQ(k_NUM_ELEMENTS, map.size());
}

static void test3_rinsert()
// ------------------------------------------------------------------------
// RINSERT
//
// Concerns:
//   Elements inserted at the front are iterated in reverse insertion order,
//   and `end()` is not changed.
// ------------------------------------------------------------------------
{
    bmqtst::TestHelper::printTestName("RINSERT");

    const size_t k_NUM_ELEMENTS = 100 * 1000;

    SizeMap        map(bmqtst::TestHelperUtil::allocator());
    const SizeIter endIt = map.end();
    for (size_t i = 0; i < k_NUM_ELEMENTS; ++i) {
        SizeRc rc = map.rinsert(bsl::make_pair(i, i + 1));
        BMQTST_ASSERT_D(i, rc.second);
        BMQTST_ASSERT_D(i, rc.first == map.begin());
        BMQTST_ASSERT_D(i, endIt == map.end());
    }

    size_t i = k_NUM_ELEMENTS;
    for (SizeConstIter cit = map.begin(); cit != map.end(); ++cit) {
        --i;
        BMQTST_ASSERT_EQ_D(i, i, cit->first);
        BMQTST_ASSERT_EQ_D(i, i + 1, cit->second);
    }
    BMQTST_ASSERT_EQ(0U, i);
}

static void test4_insertEraseInsert()
// ------------------------------------------------------------------------
// INSERT ERASE INSERT
//
// Concerns:
//   Erased keys are not found, other keys stay findable and ordered, and
//   erased keys can be inserted again at the back.
// ------------------------------------------------------------------------
{
    bmqtst::TestHelper::printTestName("INSERT ERASE INSERT");

    const size_t k_NUM_ELEMENTS = 100 * 1000;
    const size_t k_STEP         = 10;

    SizeMap map(bmqtst::TestHelperUtil::allocator());
    for (size_t i = 0; i < k_NUM_ELEMENTS; ++i) {
        map.insert(bsl::make_pair(i, i + 1));
    }

    for (size_t i = 0; i < k_NUM_ELEMENTS; i += k_STEP) {
        BMQTST_ASSERT_EQ_D(i, 1U, map.erase(i));
        BMQTST_ASSERT_EQ_D(i, 0U, map.erase(i));
    }

    for (size_t i = 0; i < k_NUM_ELEMENTS; ++i) {
        BMQTST_ASSERT_EQ_D(i, 0 != i % k_STEP, map.end() != map.find(i));
    }

    for (size_t i = 0; i < k_NUM_ELEMENTS; i += k_STEP) {
        BMQTST_ASSERT_D(i, map.insert(bsl::make_pair(i, i + 1)).second);
    }

    SizeIter it = map.begin();
    for (size_t i = 0; i < k_NUM_ELEMENTS; ++i) {
        if (0 != i % k_STEP) {
            BMQTST_ASSERT_EQ_D(i, i, it->first);
            ++it;
        }
    }
    for (size_t i = 0; i < k_NUM_ELEMENTS; i += k_STEP) {
        BMQTST_ASSERT_EQ_D(i, i, it->first);
        BMQTST_ASSERT_EQ_D(i, i + 1, it->second);
        ++it;
    }
    BMQTST_ASSERT(it == map.end());
}

static void test5_clear()
// ------------------------------------------------------------------------
// CLEAR
//
// Concerns:
//   `clear` removes all elements, and the container stays usable.
// ------------------------------------------------------------------------
{
    bmqtst::TestHelper::printTestName("CLEAR");

    const size_t k_NUM_ELEMENTS = 100;

    SizeMap map(bmqtst::TestHelperUtil::allocator());
    map.clear();
    BMQTST_ASSERT(map.empty());

    for (int round = 0; round < 3; ++round) {
        for (size_t i = 0; i < k_NUM_ELEMENTS; ++i) {
            BMQTST_ASSERT_D(i, map.insert(bsl::make_pair(i, i)).second);
        }
        BMQTST_ASSERT_EQ(k_NUM_ELEMENTS, map.size());

        map.clear();
        BMQTST_ASSERT(map.empty());
        BMQTST_ASSERT_EQ(0U, map.size());
        BMQTST_ASSERT(map.begin() == map.end());
        for (size_t i = 0; i < k_NUM_ELEMENTS; ++i) {
            BMQTST_ASSERT_D(i, map.end() == map.find(i));
        }
    }
}

static void test6_destructors()
// ------------------------------------------------------------------------
// DESTRUCTORS
//
// Concerns:
//   `erase`, `clear` and the destructor destroy keys and values exactly
//   once.
// ------------------------------------------------------------------------
{
    bmqtst::TestHelper::printTestName("DESTRUCTORS");

    typedef bmqc::ProbingOrderedHashMap<TestKeyType, TestValueType> MyMapType;

    const size_t k_NUM_ELEMENTS = 100;

    {
        MyMapType map(bmqtst::TestHelperUtil::allocator());
        for (size_t i = 0; i < k_NUM_ELEMENTS; ++i) {
            map.insert(bsl::make_pair(TestKeyType(i), TestValueType(i)));
        }

        TestKeyType::s_numDeletions   = 0;
        TestValueType::s_numDeletions = 0;
        for (size_t i = 0; i < k_NUM_ELEMENTS / 2; ++i) {
            map.erase(map.begin());
        }
        BMQTST_ASSERT_EQ(k_NUM_ELEMENTS / 2, TestKeyType::s_numDeletions);
        BMQTST_ASSERT_EQ(k_NUM_ELEMENTS / 2, TestValueType::s_numDeletions);

        TestKeyType::s_numDeletions   = 0;
        TestValueType::s_numDeletions = 0;
        map.clear();
        BMQTST_ASSERT_EQ(k_NUM_ELEMENTS / 2, TestKeyType::s_numDeletions);
        BMQTST_ASSERT_EQ(k_NUM_ELEMENTS / 2, TestValueType::s_numDeletions);

        for (size_t i = 0; i < k_NUM_ELEMENTS; ++i) {
            map.insert(bsl::make_pair(TestKeyType(i), TestValueType(i)));
        }
        TestKeyType::s_numDeletions   = 0;
        TestValueType::s_numDeletions = 0;
    }
    BMQTST_ASSERT_EQ(k_NUM_ELEMENTS, TestKeyType::s_numDeletions);
    BMQTST_ASSERT_EQ(k_NUM_ELEMENTS, TestValueType::s_numDeletions);
}

static void test7_eraseIterator()
// ------------------------------------------------------------------------
// ERASE ITERATOR
//
// Concerns:
//   `erase(const_iterator)` returns the next element, and erasing while
//   iterating visits every element.
// ------------------------------------------------------------------------
{
    bmqtst::TestHelper::printTestName("ERASE ITERATOR");

    const size_t k_NUM_ELEMENTS = 10000;

    SizeMap map(bmqtst::TestHelperUtil::allocator());
    for (size_t i = 0; i < k_NUM_ELEMENTS; ++i) {
        map.insert(bsl::make_pair(i, i));
    }

    SizeIter it = map.erase(map.find(9000));
    BMQTST_ASSERT(it == map.find(9001));
    BMQTST_ASSERT(map.end() == map.find(9000));

    for (size_t i = 9001; it != map.end(); ++it, ++i) {
        BMQTST_ASSERT_EQ_D(i, i, it->first);
    }

    const SizeMap& cmap = map;
    for (SizeConstIter cit = cmap.begin(); cit != cmap.end();) {
        map.erase(cit++);
    }
    BMQTST_ASSERT(map.empty());
}

static void test8_eraseRange()
// ------------------------------------------------------------------------
// ERASE RANGE
// ------------------------------------------------------------------------
{
    bmqtst::TestHelper::printTestName("ERASE RANGE");

    const size_t k_NUM_ELEMENTS = 100;

    SizeMap map(bmqtst::TestHelperUtil::allocator());
    for (size_t i = 0; i < k_NUM_ELEMENTS; ++i) {
        map.insert(bsl::make_pair(i, i));
    }

    BMQTST_ASSERT(map.erase(map.begin(), map.begin()) == map.begin());
    BMQTST_ASSERT(map.erase(map.end(), map.end()) == map.end());
    BMQTST_ASSERT_EQ(k_NUM_ELEMENTS, map.size());

    SizeConstIter second = ++map.begin();
    BMQTST_ASSERT(map.erase(map.begin(), second) == second);
    BMQTST_ASSERT(map.begin() == second);
    BMQTST_ASSERT_EQ(1U, map.begin()->first);

    BMQTST_ASSERT(map.erase(--map.end(), map.end()) == map.end());
    BMQTST_ASSERT_EQ(k_NUM_ELEMENTS - 2, map.size());
    BMQTST_ASSERT_EQ(k_NUM_ELEMENTS - 2, (--map.end())->first);

    BMQTST_ASSERT(map.erase(map.begin(), map.end()) == map.end());
    BMQTST_ASSERT(map.empty());
}

static void test9_copyAndAssign()
// ------------------------------------------------------------------------
// COPY AND ASSIGN
//
// Concerns:
//   Copies hold the same elements in the same order, and do not depend on
//   the source.
// ------------------------------------------------------------------------
{
    bmqtst::TestHelper::printTestName("COPY AND ASSIGN");

    const size_t k_NUM_ELEMENTS = 10000;

    bslma::Allocator* alloc = bmqtst::TestHelperUtil::allocator();

    bsl::vector<size_t>      model(alloc);
    bsl::shared_ptr<SizeMap> source = bsl::allocate_shared<SizeMap>(alloc);
    for (size_t i = 0; i < k_NUM_ELEMENTS; ++i) {
        source->rinsert(bsl::make_pair(i, 3 * i));
        model.insert(model.begin(), i);
    }

    SizeMap copy(*source, alloc);

    SizeMap assigned(alloc);
    for (size_t i = 0; i < k_NUM_ELEMENTS / 2; ++i) {
        assigned.insert(bsl::make_pair(k_NUM_ELEMENTS + i, 0));
    }
    assigned = *source;

    SizeMap empty(alloc);
    SizeMap emptied(*source, alloc);
    emptied = empty;
    BMQTST_ASSERT(emptied.empty());

    source.reset();

    verifyAgainstModel(copy, model);
    verifyAgainstModel(assigned, model);
}

static void test10_previousEndIterator()
// ------------------------------------------------------------------------
// PREVIOUS END ITERATOR
//
// Concerns:
//   `end()` taken before `insert` refers to the newly inserted element.
// ------------------------------------------------------------------------
{
    bmqtst::TestHelper::printTestName("PREVIOUS END ITERATOR");

    SizeMap        map(bmqtst::TestHelperUtil::allocator());
    const SizeMap& cmap = map;

    size_t i = 0;
    for (; i < 10000; ++i) {
        SizeIter      endIt  = map.end();
        SizeConstIter endCit = cmap.end();
        SizeRc        rc     = map.insert(bsl::make_pair(i, i * i));
        BMQTST_ASSERT_D(i, rc.first == endIt);
        BMQTST_ASSERT_D(i, rc.first == endCit);
        BMQTST_ASSERT_EQ_D(i, i, endIt->first);
        BMQTST_ASSERT_EQ_D(i, i * i, endIt->second);
    }

    map.erase(i - 1);
    SizeIter endIt = map.end();
    SizeRc   rc    = map.insert(bsl::make_pair(i, i * i));
    BMQTST_ASSERT(rc.first == endIt);
    BMQTST_ASSERT_EQ(i, endIt->first);

    ++i;
    endIt = map.end();
    map.rinsert(bsl::make_pair(i, i * i));
    BMQTST_ASSERT(endIt == map.end());

    ++i;
    rc = map.insert(bsl::make_pair(i, i * i));
    BMQTST_ASSERT(endIt == rc.first);
    BMQTST_ASSERT_EQ(i, endIt->first);
}

static void test11_stabilityOnGrowth()
// ------------------------------------------------------------------------
// STABILITY ON GROWTH
//
// Concerns:
//   Iterators and references stay valid while the index grows.
// ------------------------------------------------------------------------
{
    bmqtst::TestHelper::printTestName("STABILITY ON GROWTH");

    const size_t k_NUM_KEPT     = 10;
    const size_t k_NUM_ELEMENTS = 100 * 1000;

    SizeMap               map(bmqtst::TestHelperUtil::allocator());
    bsl::vector<SizeIter> iters(bmqtst::TestHelperUtil::allocator());
    bsl::vector<size_t*>  values(bmqtst::TestHelperUtil::allocator());
    for (size_t i = 0; i < k_NUM_KEPT; ++i) {
        SizeRc rc = map.insert(bsl::make_pair(i, i));
        iters.emplace_back(rc.first);
        values.emplace_back(&rc.first->second);
    }

    for (size_t i = k_NUM_KEPT; i < k_NUM_ELEMENTS; ++i) {
        map.insert(bsl::make_pair(i, i));
    }
    map.reserve(4 * k_NUM_ELEMENTS);

    for (size_t i = 0; i < k_NUM_KEPT; ++i) {
        BMQTST_ASSERT_D(i, iters[i] == map.find(i));
        BMQTST_ASSERT_EQ_D(i, i, iters[i]->first);
        BMQTST_ASSERT_EQ_D(i, values[i], &map.find(i)->second);
    }
}

static void test12_randomOperations()
// ------------------------------------------------------------------------
// RANDOM OPERATIONS
//
// Concerns:
//   Random sequences of all modifying operations keep the container equal
//   to a simple model, including when all keys collide and when probe
//   chains wrap around the end of the index.
// ------------------------------------------------------------------------
{
    bmqtst::TestHelper::printTestName("RANDOM OPERATIONS");

    runModelTest<bsl::hash<size_t> >(200 * 1000, 2000, 997);
    runModelTest<ConstantHasher>(5 * 1000, 100, 1);
    runModelTest<WrapHasher>(5 * 1000, 100, 1);
}

static void test13_copyThrows()
// ------------------------------------------------------------------------
// COPY THROWS
//
// Concerns:
//   If copying an element throws during copy construction, all memory is
//   freed and all copied elements are destroyed.
// ------------------------------------------------------------------------
{
    bmqtst::TestHelper::printTestName("COPY THROWS");

    typedef bmqc::ProbingOrderedHashMap<size_t, ThrowingValue> MyMapType;

    const int k_NUM_ELEMENTS = 100;

    MyMapType source(bmqtst::TestHelperUtil::allocator());
    for (int i = 0; i < k_NUM_ELEMENTS; ++i) {
        source.insert(bsl::make_pair(i, ThrowingValue()));
    }
    BMQTST_ASSERT_EQ(k_NUM_ELEMENTS, ThrowingValue::s_numAlive);

    for (int numCopies = 0; numCopies < k_NUM_ELEMENTS; numCopies += 7) {
        bslma::TestAllocator ta("copy");
        bool                 caught = false;
        ThrowingValue::s_copiesLeft = numCopies;
        try {
            MyMapType copy(source, &ta);
        }
        catch (int) {
            caught = true;
        }
        ThrowingValue::s_copiesLeft = -1;

        BMQTST_ASSERT_D(numCopies, caught);
        BMQTST_ASSERT_EQ_D(numCopies,
                           k_NUM_ELEMENTS,
                           ThrowingValue::s_numAlive);
        BMQTST_ASSERT_EQ_D(numCopies, 0, ta.numBlocksInUse());
    }
}

static void test14_reserveLimit()
// ------------------------------------------------------------------------
// RESERVE LIMIT
//
// Concerns:
//   Reserving more elements than an index can hold throws
//   `bsl::length_error` and leaves the container unchanged.
// ------------------------------------------------------------------------
{
    bmqtst::TestHelper::printTestName("RESERVE LIMIT");

    const size_t k_MAX        = bsl::numeric_limits<size_t>::max();
    const size_t k_REQUESTS[] = {k_MAX, k_MAX / 2, k_MAX / 16};

    SizeMap map(bmqtst::TestHelperUtil::allocator());
    map.insert(bsl::make_pair(1, 2));

    for (size_t i = 0; i < sizeof(k_REQUESTS) / sizeof(*k_REQUESTS); ++i) {
        bool caught = false;
        try {
            map.reserve(k_REQUESTS[i]);
        }
        catch (const bsl::length_error&) {
            caught = true;
        }
        BMQTST_ASSERT_D(i, caught);
        BMQTST_ASSERT_EQ_D(i, 1U, map.size());
        BMQTST_ASSERT_EQ_D(i, 2U, map.find(1)->second);
    }
}

// ============================================================================
//                                 BENCHMARKS
// ----------------------------------------------------------------------------

namespace {

const size_t k_BENCH_NUM_ELEMENTS = 1000 * 1000;

/// @brief Make keys for benchmarks.
///
/// @param[out] keys     Filled with distinct keys.
/// @param      isRandom Keys are random if `true`, and sequential otherwise.
void makeKeys(bsl::vector<size_t>* keys, bool isRandom)
{
    BSLS_ASSERT_OPT(keys);

    keys->clear();
    keys->reserve(k_BENCH_NUM_ELEMENTS);
    for (size_t i = 0; i < k_BENCH_NUM_ELEMENTS; ++i) {
        // The splitmix64 finalizer is a bijection, so keys stay distinct
        // while all their bits look random.
        bsls::Types::Uint64 x = i;
        if (isRandom) {
            x ^= x >> 30;
            x *= 0xbf58476d1ce4e5b9ULL;
            x ^= x >> 27;
            x *= 0x94d049bb133111ebULL;
            x ^= x >> 31;
        }
        keys->emplace_back(static_cast<size_t>(x));
    }
}

/// @brief Add a result row to the specified `table`.
void addRow(bmqtst::Table*     table,
            bsl::string_view   mapName,
            bsl::string_view   keysName,
            bsls::Types::Int64 elapsed)
{
    BSLS_ASSERT_OPT(table);

    table->column("Map").insertValue(mapName);
    table->column("Keys").insertValue(keysName);
    table->column("Per op (ns)")
        .insertValue(static_cast<bsls::Types::Uint64>(elapsed) /
                     k_BENCH_NUM_ELEMENTS);
}

/// @brief Measure inserting the specified `keys` into an empty `MAP`.
template <class MAP>
void benchInsert(bmqtst::Table*             table,
                 bsl::string_view           mapName,
                 bsl::string_view           keysName,
                 const bsl::vector<size_t>& keys)
{
    MAP map(&bslma::NewDeleteAllocator::singleton());

    const bsls::Types::Int64 begin = bsls::TimeUtil::getTimer();
    for (size_t i = 0; i < keys.size(); ++i) {
        map.insert(bsl::make_pair(keys[i], i));
    }
    const bsls::Types::Int64 end = bsls::TimeUtil::getTimer();

    addRow(table, mapName, keysName, end - begin);
}

/// @brief Measure finding each of the specified `keys` in a `MAP`.
template <class MAP>
void benchFind(bmqtst::Table*             table,
               bsl::string_view           mapName,
               bsl::string_view           keysName,
               const bsl::vector<size_t>& keys)
{
    MAP map(&bslma::NewDeleteAllocator::singleton());
    for (size_t i = 0; i < keys.size(); ++i) {
        map.insert(bsl::make_pair(keys[i], i));
    }

    size_t                   sum   = 0;
    const bsls::Types::Int64 begin = bsls::TimeUtil::getTimer();
    for (size_t i = 0; i < keys.size(); ++i) {
        sum += map.find(keys[i])->second;
    }
    const bsls::Types::Int64 end = bsls::TimeUtil::getTimer();

    BMQTST_ASSERT_EQ(keys.size() * (keys.size() - 1) / 2, sum);
    addRow(table, mapName, keysName, end - begin);
}

/// @brief Measure erasing a `MAP` element by element from the front.
template <class MAP>
void benchEraseIterator(bmqtst::Table*             table,
                        bsl::string_view           mapName,
                        bsl::string_view           keysName,
                        const bsl::vector<size_t>& keys)
{
    MAP map(&bslma::NewDeleteAllocator::singleton());
    for (size_t i = 0; i < keys.size(); ++i) {
        map.insert(bsl::make_pair(keys[i], i));
    }

    const bsls::Types::Int64 begin = bsls::TimeUtil::getTimer();
    for (typename MAP::iterator it = map.begin(); it != map.end();) {
        it = map.erase(it);
    }
    const bsls::Types::Int64 end = bsls::TimeUtil::getTimer();

    BMQTST_ASSERT(map.empty());
    addRow(table, mapName, keysName, end - begin);
}

/// @brief Measure erasing each of the specified `keys` from a `MAP`.
template <class MAP>
void benchEraseKey(bmqtst::Table*             table,
                   bsl::string_view           mapName,
                   bsl::string_view           keysName,
                   const bsl::vector<size_t>& keys)
{
    MAP map(&bslma::NewDeleteAllocator::singleton());
    for (size_t i = 0; i < keys.size(); ++i) {
        map.insert(bsl::make_pair(keys[i], i));
    }

    const bsls::Types::Int64 begin = bsls::TimeUtil::getTimer();
    for (size_t i = 0; i < keys.size(); ++i) {
        map.erase(keys[i]);
    }
    const bsls::Types::Int64 end = bsls::TimeUtil::getTimer();

    BMQTST_ASSERT(map.empty());
    addRow(table, mapName, keysName, end - begin);
}

typedef bmqc::OrderedHashMap<size_t, size_t>        OldMap;
typedef bmqc::ProbingOrderedHashMap<size_t, size_t> NewMap;
typedef bsl::unordered_map<size_t, size_t>          StdMap;
typedef bsl::map<size_t, size_t>                    TreeMap;

const bsl::string_view k_OLD_NAME = "bmqc::OrderedHashMap";
const bsl::string_view k_NEW_NAME = "bmqc::ProbingOrderedHashMap";
const bsl::string_view k_STD_NAME = "bsl::unordered_map";
const bsl::string_view k_TREE_NAME = "bsl::map";
const bsl::string_view k_SEQ_NAME = "sequential";
const bsl::string_view k_RND_NAME = "random";

}  // close unnamed namespace

static void testN1_insertPerformance()
{
    bmqtst::TestHelper::printTestName("INSERT PERFORMANCE");

    bsl::vector<size_t> seqKeys(bmqtst::TestHelperUtil::allocator());
    bsl::vector<size_t> rndKeys(bmqtst::TestHelperUtil::allocator());
    makeKeys(&seqKeys, false);
    makeKeys(&rndKeys, true);

    bmqtst::Table table(bmqtst::TestHelperUtil::allocator());
    benchInsert<OldMap>(&table, k_OLD_NAME, k_SEQ_NAME, seqKeys);
    benchInsert<NewMap>(&table, k_NEW_NAME, k_SEQ_NAME, seqKeys);
    benchInsert<StdMap>(&table, k_STD_NAME, k_SEQ_NAME, seqKeys);
    benchInsert<TreeMap>(&table, k_TREE_NAME, k_SEQ_NAME, seqKeys);
    benchInsert<OldMap>(&table, k_OLD_NAME, k_RND_NAME, rndKeys);
    benchInsert<NewMap>(&table, k_NEW_NAME, k_RND_NAME, rndKeys);
    benchInsert<StdMap>(&table, k_STD_NAME, k_RND_NAME, rndKeys);
    benchInsert<TreeMap>(&table, k_TREE_NAME, k_RND_NAME, rndKeys);
    table.print(bsl::cout);
}

static void testN2_findPerformance()
{
    bmqtst::TestHelper::printTestName("FIND PERFORMANCE");

    bsl::vector<size_t> seqKeys(bmqtst::TestHelperUtil::allocator());
    bsl::vector<size_t> rndKeys(bmqtst::TestHelperUtil::allocator());
    makeKeys(&seqKeys, false);
    makeKeys(&rndKeys, true);

    bmqtst::Table table(bmqtst::TestHelperUtil::allocator());
    benchFind<OldMap>(&table, k_OLD_NAME, k_SEQ_NAME, seqKeys);
    benchFind<NewMap>(&table, k_NEW_NAME, k_SEQ_NAME, seqKeys);
    benchFind<StdMap>(&table, k_STD_NAME, k_SEQ_NAME, seqKeys);
    benchFind<TreeMap>(&table, k_TREE_NAME, k_SEQ_NAME, seqKeys);
    benchFind<OldMap>(&table, k_OLD_NAME, k_RND_NAME, rndKeys);
    benchFind<NewMap>(&table, k_NEW_NAME, k_RND_NAME, rndKeys);
    benchFind<StdMap>(&table, k_STD_NAME, k_RND_NAME, rndKeys);
    benchFind<TreeMap>(&table, k_TREE_NAME, k_RND_NAME, rndKeys);
    table.print(bsl::cout);
}

static void testN3_eraseIteratorPerformance()
{
    bmqtst::TestHelper::printTestName("ERASE ITERATOR PERFORMANCE");

    bsl::vector<size_t> seqKeys(bmqtst::TestHelperUtil::allocator());
    bsl::vector<size_t> rndKeys(bmqtst::TestHelperUtil::allocator());
    makeKeys(&seqKeys, false);
    makeKeys(&rndKeys, true);

    bmqtst::Table table(bmqtst::TestHelperUtil::allocator());
    benchEraseIterator<OldMap>(&table, k_OLD_NAME, k_SEQ_NAME, seqKeys);
    benchEraseIterator<NewMap>(&table, k_NEW_NAME, k_SEQ_NAME, seqKeys);
    benchEraseIterator<StdMap>(&table, k_STD_NAME, k_SEQ_NAME, seqKeys);
    benchEraseIterator<TreeMap>(&table, k_TREE_NAME, k_SEQ_NAME, seqKeys);
    benchEraseIterator<OldMap>(&table, k_OLD_NAME, k_RND_NAME, rndKeys);
    benchEraseIterator<NewMap>(&table, k_NEW_NAME, k_RND_NAME, rndKeys);
    benchEraseIterator<StdMap>(&table, k_STD_NAME, k_RND_NAME, rndKeys);
    benchEraseIterator<TreeMap>(&table, k_TREE_NAME, k_RND_NAME, rndKeys);
    table.print(bsl::cout);
}

static void testN4_eraseKeyPerformance()
{
    bmqtst::TestHelper::printTestName("ERASE KEY PERFORMANCE");

    bsl::vector<size_t> seqKeys(bmqtst::TestHelperUtil::allocator());
    bsl::vector<size_t> rndKeys(bmqtst::TestHelperUtil::allocator());
    makeKeys(&seqKeys, false);
    makeKeys(&rndKeys, true);

    bmqtst::Table table(bmqtst::TestHelperUtil::allocator());
    benchEraseKey<OldMap>(&table, k_OLD_NAME, k_SEQ_NAME, seqKeys);
    benchEraseKey<NewMap>(&table, k_NEW_NAME, k_SEQ_NAME, seqKeys);
    benchEraseKey<StdMap>(&table, k_STD_NAME, k_SEQ_NAME, seqKeys);
    benchEraseKey<TreeMap>(&table, k_TREE_NAME, k_SEQ_NAME, seqKeys);
    benchEraseKey<OldMap>(&table, k_OLD_NAME, k_RND_NAME, rndKeys);
    benchEraseKey<NewMap>(&table, k_NEW_NAME, k_RND_NAME, rndKeys);
    benchEraseKey<StdMap>(&table, k_STD_NAME, k_RND_NAME, rndKeys);
    benchEraseKey<TreeMap>(&table, k_TREE_NAME, k_RND_NAME, rndKeys);
    table.print(bsl::cout);
}

// ============================================================================
//                                MAIN PROGRAM
// ----------------------------------------------------------------------------

int main(int argc, char* argv[])
{
    bsls::TimeUtil::initialize();

    bmqtst::TestGuard guard(argc, argv);

    switch (guard.testCase()) {
    case 0:
    case 14: test14_reserveLimit(); break;
    case 13: test13_copyThrows(); break;
    case 12: test12_randomOperations(); break;
    case 11: test11_stabilityOnGrowth(); break;
    case 10: test10_previousEndIterator(); break;
    case 9: test9_copyAndAssign(); break;
    case 8: test8_eraseRange(); break;
    case 7: test7_eraseIterator(); break;
    case 6: test6_destructors(); break;
    case 5: test5_clear(); break;
    case 4: test4_insertEraseInsert(); break;
    case 3: test3_rinsert(); break;
    case 2: test2_insert(); break;
    case 1: test1_breathingTest(); break;
    case -1: testN1_insertPerformance(); break;
    case -2: testN2_findPerformance(); break;
    case -3: testN3_eraseIteratorPerformance(); break;
    case -4: testN4_eraseKeyPerformance(); break;
    default: guard.caseNotFound(); break;
    }

    return guard.finish();
}
