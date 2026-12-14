#pragma once
// Fixed-timestep accumulator (the "fix your timestep" pattern).
// Feed it real frame time; it tells you how many fixed simulation steps to run
// and the interpolation factor (alpha) to use when rendering.
#include "core/Types.h"

namespace sd {

class FixedTimestep {
public:
    explicit FixedTimestep(f64 stepSeconds = 1.0 / 60.0, f64 maxFrameSeconds = 0.25, int maxSteps = 8)
        : m_step(stepSeconds), m_maxFrame(maxFrameSeconds), m_maxSteps(maxSteps) {}

    // Add elapsed real time. Large spikes are clamped so the sim never spirals.
    void advance(f64 frameSeconds) {
        if (frameSeconds < 0.0) frameSeconds = 0.0;
        if (frameSeconds > m_maxFrame) frameSeconds = m_maxFrame;
        m_accumulator += frameSeconds;
    }

    // Returns true while a fixed step should run, consuming one step of time.
    bool step() {
        if (m_accumulator >= m_step && m_stepsThisFrame < m_maxSteps) {
            m_accumulator -= m_step;
            ++m_stepsThisFrame;
            ++m_totalSteps;
            return true;
        }
        if (m_stepsThisFrame >= m_maxSteps && m_accumulator >= m_step) {
            // Too far behind: drop the extra time rather than stall.
            m_accumulator = 0.0;
        }
        m_stepsThisFrame = 0;
        return false;
    }

    // Blend factor between the previous and current simulation state, in [0, 1).
    f64 alpha() const { return m_accumulator / m_step; }
    f64 stepSeconds() const { return m_step; }
    u64 totalSteps() const { return m_totalSteps; }
    void setStepSeconds(f64 s) { m_step = s; }

private:
    f64 m_step;
    f64 m_maxFrame;
    int m_maxSteps;
    f64 m_accumulator = 0.0;
    int m_stepsThisFrame = 0;
    u64 m_totalSteps = 0;
};

} // namespace sd
