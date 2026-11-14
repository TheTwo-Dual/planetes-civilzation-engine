// ============================================================
// DefinitionTable.h - compile-time key -> value lookup table
//
// Phase 5 stores the four main lines' balance knobs in a constexpr
// table so the logic layer looks values up by key instead of naming a
// Balance constant inline. The table is header-only and read-only; no
// runtime config file is involved.
//
// `at` and `contains` are constexpr and resolve an enumerator by O(1)
// indexing, which requires each table's keys to be dense and in order (see
// entries_are_dense below; BalanceTable.h asserts it for every table).
// `contains` lets callers (and the completeness test) probe for a key, and
// tolerates absent keys. Callers of `at` must only pass keys known to be
// present; the table-completeness test enforces that for every enumerator.
// ============================================================
#ifndef CIVILIZATION_DEFINITION_TABLE_H
#define CIVILIZATION_DEFINITION_TABLE_H

#include <cassert>
#include <cstddef>
#include <utility>

template <typename Key, typename Value, std::size_t N>
class DefinitionTable {
public:
    constexpr DefinitionTable(const std::pair<Key, Value>* entries, std::size_t count)
        : entries_(entries), count_(count) {}

    constexpr std::size_t size() const { return count_; }

    // O(1) bounds check; valid because the keys are dense (0..count-1).
    constexpr bool contains(Key key) const {
        return static_cast<std::size_t>(key) < count_;
    }

    // Returns the value bound to `key`, or a value-initialized Value when
    // the key is absent. Callers must still treat missing keys as an error;
    // the completeness test guarantees every declared enumerator is present.
    //
    // NOTE: the assert below relies on all TUs compiling this header with the
    // same NDEBUG setting. Linking TUs with mismatched NDEBUG is an ODR
    // violation ([basic.def.odr]/6) and can silently skip the check. This
    // project builds a single configuration per binary, so the assert is
    // safe; if a mixed-NDEBUG build is ever introduced, replace it with an
    // explicit `if (!(static_cast<std::size_t>(key) < count_))
    // __builtin_trap();`.
    constexpr Value at(Key key) const {
        assert(static_cast<std::size_t>(key) < count_);
        return static_cast<std::size_t>(key) < count_
            ? entries_[static_cast<std::size_t>(key)].second
            : Value{};
    }

    // Entry access for tests and diagnostics; `index` must be < size().
    constexpr Key key_at(std::size_t index) const { return entries_[index].first; }
    constexpr Value value_at(std::size_t index) const { return entries_[index].second; }

private:
    const std::pair<Key, Value>* entries_;
    std::size_t count_;
};

// Verifies that a table's keys are dense and ordered: entries[i].first must
// equal i. BalanceTable.h asserts this for every table so the O(1) indexing
// in contains()/at() is valid; the completeness tests call it at runtime too.
template <typename Key, typename Value, std::size_t N>
constexpr bool entries_are_dense(const std::pair<Key, Value> (&entries)[N]) {
    for (std::size_t i = 0; i < N; ++i) {
        if (static_cast<std::size_t>(entries[i].first) != i) return false;
    }
    return true;
}

// Deduces the entry count from a constexpr array reference.
template <typename Key, typename Value, std::size_t N>
constexpr DefinitionTable<Key, Value, N>
make_definition_table(const std::pair<Key, Value> (&entries)[N]) {
    return DefinitionTable<Key, Value, N>(entries, N);
}

#endif // CIVILIZATION_DEFINITION_TABLE_H
