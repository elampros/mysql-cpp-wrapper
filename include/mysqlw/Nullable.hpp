// mysqlw/Nullable.hpp - an optional<T> for C++11.
//
// std::optional needs C++17 and we target gcc 4.8 on CentOS 7, so the wrapper
// carries its own. The semantics follow std::optional with one deliberate
// difference, chosen for correctness over convenience: dereferencing an empty
// Nullable throws NullValueError instead of being undefined behaviour.
#ifndef MYSQLW_NULLABLE_HPP
#define MYSQLW_NULLABLE_HPP

#include <new>
#include <type_traits>
#include <utility>

#include "mysqlw/Error.hpp"

namespace mysqlw {

/// Tag type for "SQL NULL". Lets you write `stmt.bind(0, mysqlw::null)` and
/// `Nullable<int> x = mysqlw::null;`.
struct NullType {
    // Prevents NullType{} from being confused with an int 0 in overload sets.
    struct Tag {};
    explicit constexpr NullType(Tag) {}
};

constexpr NullType null{NullType::Tag{}};

/// A value that may be absent, i.e. SQL NULL.
template <typename T>
class Nullable {
public:
    typedef T value_type;

    Nullable() : hasValue_(false) {}
    Nullable(NullType) : hasValue_(false) {}

    Nullable(const T& value) : hasValue_(false) { construct(value); }
    Nullable(T&& value) : hasValue_(false) { construct(std::move(value)); }

    Nullable(const Nullable& other) : hasValue_(false) {
        if (other.hasValue_) { construct(*other.pointer()); }
    }

    Nullable(Nullable&& other) : hasValue_(false) {
        if (other.hasValue_) { construct(std::move(*other.pointer())); }
    }

    ~Nullable() { reset(); }

    Nullable& operator=(const Nullable& other) {
        if (this != &other) { assignFrom(other); }
        return *this;
    }

    Nullable& operator=(Nullable&& other) {
        if (this != &other) { moveFrom(other); }
        return *this;
    }

    Nullable& operator=(NullType) {
        reset();
        return *this;
    }

    Nullable& operator=(const T& value) {
        if (hasValue_) { *pointer() = value; } else { construct(value); }
        return *this;
    }

    Nullable& operator=(T&& value) {
        if (hasValue_) { *pointer() = std::move(value); } else { construct(std::move(value)); }
        return *this;
    }

    /// True when a value is present.
    bool hasValue() const { return hasValue_; }

    /// True when the value is absent, i.e. SQL NULL.
    bool isNull() const { return !hasValue_; }

    /// Allows `if (value) { ... }`. Explicit, so a Nullable<bool> cannot be
    /// mistaken for its own contents in a boolean context by accident.
    explicit operator bool() const { return hasValue_; }

    /// The value. Throws NullValueError when absent.
    T& value() {
        requireValue();
        return *pointer();
    }

    const T& value() const {
        requireValue();
        return *pointer();
    }

    /// The value, or `fallback` when absent. Never throws on account of NULL.
    T valueOr(const T& fallback) const {
        return hasValue_ ? *pointer() : fallback;
    }

    /// Checked dereference; throws NullValueError when absent.
    T& operator*() { return value(); }
    const T& operator*() const { return value(); }
    T* operator->() { requireValue(); return pointer(); }
    const T* operator->() const { requireValue(); return pointer(); }

    /// Destroys any contained value, leaving the Nullable empty.
    void reset() {
        if (hasValue_) {
            pointer()->~T();
            hasValue_ = false;
        }
    }

    /// Constructs the value in place, replacing any existing one.
    template <typename... Args>
    T& emplace(Args&&... args) {
        reset();
        new (storage()) T(std::forward<Args>(args)...);
        hasValue_ = true;
        return *pointer();
    }

    void swap(Nullable& other) {
        if (hasValue_ && other.hasValue_) {
            using std::swap;
            swap(*pointer(), *other.pointer());
        } else if (hasValue_) {
            other.construct(std::move(*pointer()));
            reset();
        } else if (other.hasValue_) {
            construct(std::move(*other.pointer()));
            other.reset();
        }
    }

private:
    void requireValue() const {
        if (!hasValue_) {
            throw NullValueError("value is NULL");
        }
    }

    void* storage() { return static_cast<void*>(&storage_); }
    const void* storage() const { return static_cast<const void*>(&storage_); }

    T* pointer() { return static_cast<T*>(storage()); }
    const T* pointer() const { return static_cast<const T*>(storage()); }

    template <typename U>
    void construct(U&& value) {
        new (storage()) T(std::forward<U>(value));
        hasValue_ = true;
    }

    void assignFrom(const Nullable& other) {
        if (other.hasValue_) {
            if (hasValue_) { *pointer() = *other.pointer(); } else { construct(*other.pointer()); }
        } else {
            reset();
        }
    }

    void moveFrom(Nullable& other) {
        if (other.hasValue_) {
            if (hasValue_) {
                *pointer() = std::move(*other.pointer());
            } else {
                construct(std::move(*other.pointer()));
            }
        } else {
            reset();
        }
    }

    typename std::aligned_storage<sizeof(T), std::alignment_of<T>::value>::type storage_;
    bool hasValue_;
};

template <typename T>
void swap(Nullable<T>& a, Nullable<T>& b) { a.swap(b); }

/// Two Nullables are equal when both are NULL, or both hold equal values.
template <typename T>
bool operator==(const Nullable<T>& a, const Nullable<T>& b) {
    if (a.hasValue() != b.hasValue()) { return false; }
    return !a.hasValue() || a.value() == b.value();
}

template <typename T>
bool operator!=(const Nullable<T>& a, const Nullable<T>& b) { return !(a == b); }

template <typename T>
bool operator==(const Nullable<T>& a, const T& b) { return a.hasValue() && a.value() == b; }

template <typename T>
bool operator==(const T& a, const Nullable<T>& b) { return b == a; }

template <typename T>
bool operator!=(const Nullable<T>& a, const T& b) { return !(a == b); }

template <typename T>
bool operator!=(const T& a, const Nullable<T>& b) { return !(b == a); }

template <typename T>
bool operator==(const Nullable<T>& a, NullType) { return a.isNull(); }

template <typename T>
bool operator==(NullType, const Nullable<T>& a) { return a.isNull(); }

template <typename T>
bool operator!=(const Nullable<T>& a, NullType) { return a.hasValue(); }

template <typename T>
bool operator!=(NullType, const Nullable<T>& a) { return a.hasValue(); }

/// Convenience factory, so you can write makeNullable(42) without naming T.
template <typename T>
Nullable<typename std::decay<T>::type> makeNullable(T&& value) {
    return Nullable<typename std::decay<T>::type>(std::forward<T>(value));
}

} // namespace mysqlw

#endif // MYSQLW_NULLABLE_HPP
