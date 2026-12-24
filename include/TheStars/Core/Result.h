#pragma once

#include "Error.h"

#include <cassert>
#include <optional>
#include <utility>

namespace TheStars
{
struct None
{
    bool operator==(const None&) const = default;
};

template <typename T>
class Result
{
public:
    static Result Success(const T& value) { return Result(ValueTag{}, value); }
    static Result Success(T&& value) { return Result(ValueTag{}, std::move(value)); }
    static Result Failure(const TheStars::Error& error) { return Result(ErrorTag{}, error); }
    static Result Failure(TheStars::Error&& error) { return Result(ErrorTag{}, std::move(error)); }

    bool HasValue() const noexcept { return Value_.has_value(); }
    bool HasError() const noexcept { return Error_.has_value(); }
    explicit operator bool() const noexcept { return HasValue(); }

    T& Value() &
    {
        assert(Value_.has_value());
        return *Value_;
    }

    const T& Value() const &
    {
        assert(Value_.has_value());
        return *Value_;
    }

    T&& Value() &&
    {
        assert(Value_.has_value());
        return std::move(*Value_);
    }

    TheStars::Error& Error() &
    {
        assert(Error_.has_value());
        return *Error_;
    }

    const TheStars::Error& Error() const &
    {
        assert(Error_.has_value());
        return *Error_;
    }

private:
    struct ValueTag {};
    struct ErrorTag {};

    explicit Result(ValueTag, const T& value) : Value_(value) {}
    explicit Result(ValueTag, T&& value) : Value_(std::move(value)) {}
    explicit Result(ErrorTag, const TheStars::Error& error) : Error_(error) {}
    explicit Result(ErrorTag, TheStars::Error&& error) : Error_(std::move(error)) {}

    std::optional<T> Value_;
    std::optional<TheStars::Error> Error_;
};

template <>
class Result<None>
{
public:
    Result() noexcept : Value_(None{}) {}

    static Result Success() noexcept { return Result(); }
    static Result Failure(const TheStars::Error& error) { return Result(error); }
    static Result Failure(TheStars::Error&& error) { return Result(std::move(error)); }

    bool HasValue() const noexcept { return Value_.has_value(); }
    bool HasError() const noexcept { return Error_.has_value(); }
    explicit operator bool() const noexcept { return HasValue(); }

    None& Value() & noexcept
    {
        assert(Value_.has_value());
        return *Value_;
    }

    const None& Value() const & noexcept
    {
        assert(Value_.has_value());
        return *Value_;
    }

    None&& Value() && noexcept
    {
        assert(Value_.has_value());
        return std::move(*Value_);
    }

    TheStars::Error& Error() & noexcept
    {
        assert(Error_.has_value());
        return *Error_;
    }

    const TheStars::Error& Error() const & noexcept
    {
        assert(Error_.has_value());
        return *Error_;
    }

private:
    explicit Result(const TheStars::Error& error) : Error_(error) {}
    explicit Result(TheStars::Error&& error) : Error_(std::move(error)) {}

    std::optional<None> Value_;
    std::optional<TheStars::Error> Error_;
};
}
