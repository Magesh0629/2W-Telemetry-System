#pragma once
namespace pts {
template <typename T> constexpr T minimum(T left,T right) { return left<right?left:right; }
template <typename T> constexpr T maximum(T left,T right) { return left>right?left:right; }
template <typename T> constexpr T min(T left,T right) { return minimum(left,right); }
template <typename T> constexpr T max(T left,T right) { return maximum(left,right); }
}
