// Filters.h
// Small, allocation-free signal processing helpers for AVR and ESP32.
//
// The Arduino build system only compiles files inside the sketch folder, so
// this file is copied into every sketch that uses it. The canonical copy is
// docs/shared/Filters.h. Do not edit the copies independently.

#pragma once
#include <Arduino.h>
#include <math.h>

// Moving average over the last N samples. N is small, so the sum is recomputed
// on every call. That costs O(N) but avoids the slow drift that an incremental
// floating point sum would collect over days of running.
template <uint8_t N>
class MovingAverage {
 public:
  void add(float v) {
    buf_[head_] = v;
    head_ = (uint8_t)((head_ + 1) % N);
    if (count_ < N) ++count_;
  }
  float average() const {
    if (count_ == 0) return NAN;
    float s = 0.0f;
    for (uint8_t i = 0; i < count_; ++i) s += buf_[i];
    return s / count_;
  }
  bool full() const { return count_ == N; }
  uint8_t count() const { return count_; }
  void reset() {
    head_ = 0;
    count_ = 0;
  }

 private:
  float buf_[N] = {0};
  uint8_t head_ = 0;
  uint8_t count_ = 0;
};

// Median of the last N samples. Good at rejecting single-sample spikes
// (ultrasonic echoes, ADC glitches) that a mean would smear into the result.
// Use an odd N.
template <uint8_t N>
class MedianFilter {
 public:
  void add(float v) {
    buf_[head_] = v;
    head_ = (uint8_t)((head_ + 1) % N);
    if (count_ < N) ++count_;
  }
  float median() const {
    if (count_ == 0) return NAN;
    float tmp[N];
    for (uint8_t i = 0; i < count_; ++i) tmp[i] = buf_[i];
    for (uint8_t i = 1; i < count_; ++i) {  // insertion sort, fine for small N
      float key = tmp[i];
      int8_t j = (int8_t)i - 1;
      while (j >= 0 && tmp[j] > key) {
        tmp[j + 1] = tmp[j];
        --j;
      }
      tmp[j + 1] = key;
    }
    return tmp[count_ / 2];
  }
  uint8_t count() const { return count_; }
  void reset() {
    head_ = 0;
    count_ = 0;
  }

 private:
  float buf_[N] = {0};
  uint8_t head_ = 0;
  uint8_t count_ = 0;
};

// First order low-pass (exponential moving average):
//   y[n] = y[n-1] + alpha * (x[n] - y[n-1])
// alpha near 1 follows the input closely, alpha near 0 smooths heavily.
class ExponentialFilter {
 public:
  explicit ExponentialFilter(float alpha = 0.2f) : alpha_(alpha) {}
  float update(float v) {
    if (!primed_) {
      value_ = v;
      primed_ = true;
    } else {
      value_ += alpha_ * (v - value_);
    }
    return value_;
  }
  float value() const { return primed_ ? value_ : NAN; }
  void setAlpha(float a) { alpha_ = a; }
  void reset() { primed_ = false; }

 private:
  float alpha_;
  float value_ = 0.0f;
  bool primed_ = false;
};

// Running mean, variance, minimum and maximum (Welford's algorithm).
// Numerically stable and needs no sample storage.
class RunningStats {
 public:
  void add(float x) {
    ++n_;
    float delta = x - mean_;
    mean_ += delta / (float)n_;
    m2_ += delta * (x - mean_);
    if (n_ == 1 || x < min_) min_ = x;
    if (n_ == 1 || x > max_) max_ = x;
  }
  uint32_t count() const { return n_; }
  float mean() const { return n_ ? mean_ : NAN; }
  float variance() const { return n_ > 1 ? m2_ / (float)(n_ - 1) : NAN; }
  float stddev() const { return n_ > 1 ? sqrtf(m2_ / (float)(n_ - 1)) : NAN; }
  float minimum() const { return n_ ? min_ : NAN; }
  float maximum() const { return n_ ? max_ : NAN; }
  void reset() {
    n_ = 0;
    mean_ = 0.0f;
    m2_ = 0.0f;
    min_ = 0.0f;
    max_ = 0.0f;
  }

 private:
  uint32_t n_ = 0;
  float mean_ = 0.0f;
  float m2_ = 0.0f;
  float min_ = 0.0f;
  float max_ = 0.0f;
};
