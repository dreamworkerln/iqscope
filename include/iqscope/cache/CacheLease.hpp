#pragma once

#include <memory>
#include <utility>

namespace iqscope::cache {

template <class Key, class Value, class Hash, class Equal> class TypedCache;

// Copies pin the same immutable value. The view is valid while a lease is owned.
template <class Value> class CacheLease {
  public:
    CacheLease() noexcept = default;

    [[nodiscard]] explicit operator bool() const noexcept { return static_cast<bool>(value_); }
    [[nodiscard]] const Value* get() const noexcept { return value_.get(); }
    [[nodiscard]] const Value& operator*() const noexcept { return *value_; }
    [[nodiscard]] const Value* operator->() const noexcept { return value_.get(); }
    void reset() noexcept { value_.reset(); }

  private:
    template <class, class, class, class> friend class TypedCache;

    explicit CacheLease(std::shared_ptr<const Value> value) noexcept : value_(std::move(value)) {}

    std::shared_ptr<const Value> value_;
};

} // namespace iqscope::cache
