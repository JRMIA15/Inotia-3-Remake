#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace inotia3::android {

// GL callbacks may arrive early/late even when frames are presented evenly.
// Average the last eight intervals, then repay the small phase error. Never
// smooth input or positions, guess a refresh rate, or accrue a long catch-up.
class FrameClock {
public:
    void reset(double nowMs) {
        last_ = nowMs;
        count_ = cursor_ = 0;
        carry_ = sum_ = 0;
    }
    float tick(double nowMs) {
        const double elapsed = nowMs - last_;
        const double due = elapsed + carry_;
        last_ = nowMs;
        if (elapsed <= 0.0 || elapsed > 35.0) {
            reset(nowMs);
            return float(std::clamp(due, 0.0, 50.0) * .001);
        }
        if (count_ == samples_.size()) sum_ -= samples_[cursor_];
        else ++count_;
        samples_[cursor_] = elapsed;
        cursor_ = (cursor_ + 1) % samples_.size();
        sum_ += elapsed;
        const double mean = sum_ / count_;
        // A late callback followed by an early one (e.g. 26 ms, 7 ms)
        // should not generate a long step immediately followed by a short step.
        const double limit = std::min(12.0, mean * .75);
        const double step = std::clamp(mean + (due - mean) * .04,
                                       std::max(0.0, due - limit), std::max(0.0, due + limit));
        carry_ = std::clamp(due - step, -limit, limit);
        return float(step * .001);
    }
private:
    std::array<double, 8> samples_{};
    std::size_t count_ = 0, cursor_ = 0;
    double last_ = 0, carry_ = 0, sum_ = 0;
};

} // namespace inotia3::android
