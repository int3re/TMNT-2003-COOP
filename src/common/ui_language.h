#pragma once

#include <atomic>

// Each executable has its own live UI language. A launcher background job
// can format an error while the main thread is switching languages.
namespace lang {
inline std::atomic<bool> use_english{false};

inline bool english() { return use_english.load(std::memory_order_relaxed); }
inline void select(bool en) { use_english.store(en, std::memory_order_relaxed); }

template <class C>
const C* pick(const C* ru, const C* en) {
  return english() ? en : ru;
}

// Keep both strings for static tables. Resolve when the row is drawn.
template <class C>
struct Label {
  const C *ru, *en;
  constexpr Label(const C* russian, const C* english = nullptr) : ru(russian), en(english ? english : russian) {}
  const C* get() const { return pick(ru, en); }
};
}  // namespace lang
