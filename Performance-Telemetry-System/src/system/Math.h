#pragma once

#include <stdint.h>

namespace pts {

template <typename T>
constexpr T minimum(T left, T right) {
  return left < right ? left : right;
}

template <typename T>
constexpr T maximum(T left, T right) {
  return left > right ? left : right;
}

template <typename T>
constexpr T clampValue(T value, T low, T high) {
  return value < low ? low : (value > high ? high : value);
}

inline int32_t mapClamped(int32_t value, int32_t inMin, int32_t inMax,
                          int32_t outMin, int32_t outMax) {
  if (inMax == inMin) return outMin;
  if (inMin < inMax) {
    if (value <= inMin) return outMin;
    if (value >= inMax) return outMax;
  } else {
    if (value >= inMin) return outMin;
    if (value <= inMax) return outMax;
  }
  return outMin + ((value - inMin) * (outMax - outMin)) / (inMax - inMin);
}

#if !defined(min)
template <typename T>
constexpr T min(T left, T right) {
  return minimum(left, right);
}
#endif

#if !defined(max)
template <typename T>
constexpr T max(T left, T right) {
  return maximum(left, right);
}
#endif

}  // namespace pts
