// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
#pragma once

#include <JuceHeader.h>
#include <cmath>
#include <cstring>
#include <cstdint>

namespace livetrack_rnnoise {

// Scan before the in-place processor overwrites the input. By default,
// even a single sample below the Auto L/R activity threshold counts.
inline int firstSignalOffset (const float* const* input, int channels, int length, float minimum = 0.0f) noexcept
{
    for (int i = 0; i < length; ++i)
        for (int ch = 0; ch < channels; ++ch)
            if (std::abs (input[ch][i]) > minimum)
                return i;
    return length;
}

// The host owns the bus layout. A mono fold never adds a bus, reallocates,
// or requests a latency change. All counters run in host samples.
class ChannelRouting
{
public:
    enum Source { average, automatic, leftOnly, rightOnly };
    enum AutoLevel { minus100, minus84, minus72, minus60 };

    static constexpr float detectionPeak (int level) noexcept
    {
        switch (level)
        {
            case minus84: return 0.00006309573445f;
            case minus72: return 0.00025118864315f;
            case minus60: return 0.001f;
            default:      return 0.00001f;
        }
    }

    enum class Activity : std::uint8_t { inactive, left, right, both };
    using Ramp = juce::SmoothedValue<float>;

    void prepare (double rate)
    {
        amount.reset (rate, 0.010);
        balance.reset (rate, 0.010);
        hold = juce::roundToInt (rate * 0.25);
        resetDetector();
        routingActive = false;
        busStarted = false;
    }

    // During digital pre-roll, changes from a late preset are still the
    // initial routing. Once either raw input has arrived, ramp all changes,
    // even when the current selection discards that input.
    void setBlockMode (bool mono, int source, const juce::AudioBuffer<float>& buffer,
                       int level = minus100)
    {
        setMode (mono, ! busStarted, source, level);
        if (! busStarted)
            busStarted = buffer.getNumChannels() == 1
                         || firstSignalOffset (buffer.getArrayOfReadPointers(), 2, buffer.getNumSamples())
                                < buffer.getNumSamples();
    }

    void setMode (bool mono, bool first, int source, int level = minus100)
    {
        // Changing sensitivity leaves the two activity timers intact. A
        // newly quiet input ages out using the usual hold and fade.
        minimum = detectionPeak (level);
        if (first)
        {
            routingActive = false;
            amount.setCurrentAndTargetValue (mono ? 1.0f : 0.0f);
        }
        else
            amount.setTargetValue (mono ? 1.0f : 0.0f);

        const bool needed = mono || amount.isSmoothing();
        if (! needed)
        {
            routingActive = false;
            return;
        }

        if (! routingActive || source != selection)
        {
            resetDetector();
            // Changing the source of an already audible mono stream must
            // use the same ramp, even when switching into automatic mode.
            if (routingActive && source == automatic)
                leftHold = rightHold = 1;
            const float initial = source == leftOnly ? 1.0f : (source == rightOnly ? 0.0f : 0.5f);
            if (! routingActive)
                balance.setCurrentAndTargetValue (initial);
            else
                balance.setTargetValue (initial);
            selection = source;
        }
        routingActive = true;
    }

    bool active() const noexcept { return routingActive; }
    Ramp currentRamp() const noexcept { return amount; }

    // Read on the audio thread only. Reuse the detector's hold time so
    // momentary gaps between samples don't flicker in the editor.
    Activity autoActivity() const noexcept
    {
        if (! routingActive || selection != automatic)
            return Activity::inactive;
        if (leftHold > 0)
            return rightHold > 0 ? Activity::both : Activity::left;
        return rightHold > 0 ? Activity::right : Activity::inactive;
    }

    void foldInput (float* left, float* right, int length) noexcept
    {
        for (int i = 0; i < length; ++i)
        {
            const float weight = selection == automatic ? automaticWeight (left[i], right[i])
                                                        : balance.getNextValue();
            const float mid = rightFirst ? weight * right[i] + (1.0f - weight) * left[i]
                                         : weight * left[i] + (1.0f - weight) * right[i];
            fold (left[i], right[i], mid, amount.getNextValue());
        }
    }

    // Fold previously queued stereo output during a mode change too. Once
    // the ramp finishes, both outputs must be identical even with different
    // histories in the two resamplers and in the recurrent network.
    static void foldOutput (float* left, float* right, int length, Ramp ramp) noexcept
    {
        // Once both outputs match, folding again can flush very quiet
        // values when the processor halves them before summing.
        if (! ramp.isSmoothing() && std::memcmp (left, right, sizeof (float) * static_cast<std::size_t> (length)) == 0)
            return;

        for (int i = 0; i < length; ++i)
        {
            const float mid = 0.5f * left[i] + 0.5f * right[i];
            fold (left[i], right[i], mid, ramp.getNextValue());
        }
    }

private:
    static void fold (float& left, float& right, float mid, float gain) noexcept
    {
        if (gain == 1.0f)
            left = right = mid;
        else if (gain != 0.0f)
        {
            left += gain * (mid - left);
            right += gain * (mid - right);
        }
    }

    void resetDetector() noexcept
    {
        leftHold = rightHold = 0;
        if (rightFirst)
        {
            balance.setCurrentAndTargetValue (1.0f - balance.getCurrentValue());
            rightFirst = false;
        }
    }

    float automaticWeight (float left, float right) noexcept
    {
        // Avoid following zero crossings or momentary gaps. A new phrase
        // after a long pause takes the first active side at unity gain.
        const bool fresh = leftHold == 0 && rightHold == 0;
        leftHold = std::abs (left) > minimum ? hold : juce::jmax (0, leftHold - 1);
        rightHold = std::abs (right) > minimum ? hold : juce::jmax (0, rightHold - 1);
        if (leftHold == 0 && rightHold == 0)
        {
            // Soft onsets can start below -100 dBFS. When the other
            // channel is digitally silent, pass the first samples at
            // unity without latching activity or changing the ramp.
            const float current = balance.getNextValue();
            if (right == 0.0f)
                return rightFirst ? 0.0f : 1.0f;
            if (left == 0.0f)
                return rightFirst ? 1.0f : 0.0f;
            return current;
        }

        // Track the first active side at full gain. This makes the same
        // ramp run in both orientations instead of separately accumulating
        // steps from 0 and 1. Only change sides at rest or at a fresh start.
        if (fresh || (! balance.isSmoothing() && balance.getCurrentValue() == 0.5f))
            rightFirst = leftHold == 0;
        const float leftGain = rightHold == 0 ? 1.0f : (leftHold == 0 ? 0.0f : 0.5f);
        const float target = rightFirst ? 1.0f - leftGain : leftGain;
        if (fresh)
            balance.setCurrentAndTargetValue (target);
        else
            balance.setTargetValue (target);
        return balance.getNextValue();
    }

    Ramp amount, balance;
    float minimum = detectionPeak (minus100);
    bool rightFirst = false;
    int selection = average;
    int hold = 1, leftHold = 0, rightHold = 0;
    bool routingActive = false, busStarted = false;
};

// An amplitude envelope, not an extra delay line. The engine consumes the
// original input from sample zero, even while the output is muted.
class StartupEnvelope
{
public:
    enum Mode : std::uint8_t { off, soft, quiet };
    enum class Phase : std::uint8_t { stopped, waiting, muted, fading, complete };

    // These choices affect the one-shot startup timer only. Keep the
    // original signal for the model, including while waiting for a peak.
    enum Level { any, minus84, minus72, minus66 };

    static constexpr float triggerPeak (int level) noexcept
    {
        switch (level)
        {
            case minus84: return 0.00006309573445f;
            case minus72: return 0.00025118864315f;
            case minus66: return 0.00050118723363f;
            default:      return 0.0f;
        }
    }

    void start (int mode, int latency, double rate, bool onSignal = false, int level = any) noexcept
    {
        elapsedBeforeSignal = 0;
        restore (mode, latency, rate, onSignal, level);
    }

    // The selected input may still be below its startup level even while
    // another input is live.
    // A negative count ignores preset changes until a host reset or an
    // explicit manual start. Pauses and ordinary edits must not re-arm.
    bool beforeSignal() const noexcept { return elapsedBeforeSignal >= 0; }

    void restore (int mode, int latency, double rate, bool onSignal, int level = any) noexcept
    {
        if (! beforeSignal())
            return;

        waiting = onSignal && mode != off;
        minimum = waiting ? triggerPeak (level) : 0.0f;
        mute = mode == off || waiting ? 0 : latency;
        if (mode == quiet)
            mute += juce::roundToInt (rate * 0.1);
        previousLatency = latency;
        rise = mode == off ? 0 : juce::roundToInt (rate * (mode == quiet ? 0.020 : 0.001));
        position = 0;

        // A timed start still counts from the first block, even if the
        // preset arrived partway through its fade. Clamp before narrowing.
        if (! waiting)
        {
            const auto passed = static_cast<int> (juce::jmin<std::int64_t> (elapsedBeforeSignal, mute + rise));
            position = juce::jmax (0, passed - mute);
            mute = juce::jmax (0, mute - passed);
        }
        nominal = mute;
    }

    bool waitingForSignal() const noexcept { return waiting; }

    bool trackingLatency() const noexcept { return ! waiting && rise > 0 && position == 0; }

    // A host may restore the gate or lookahead after the first callback.
    // Update only the initial silence. Once the fade begins, never re-arm.
    void updateLatency (int latency, int buffered) noexcept
    {
        if (! trackingLatency() || previousLatency == latency)
            return;

        // Keep the input-relative deadline separate from the drain time.
        // Repeated changes must not add earlier buffer tails to that deadline.
        nominal += latency - previousLatency;
        previousLatency = latency;
        mute = juce::jmax (nominal, juce::jmin (mute, buffered));
    }

    Phase phase() const noexcept
    {
        if (waiting)
            return Phase::waiting;
        if (mute > 0)
            return Phase::muted;
        return position < rise ? Phase::fading : Phase::complete;
    }

    // Observe the selected input, including with Startup off.
    // An ordinary pause between words must never re-arm this envelope.
    int leadingSilence (const float* const* input, int channels, int length, int latency) noexcept
    {
        if (! beforeSignal())
            return 0;

        const int offset = firstSignalOffset (input, channels, length, minimum);
        if (offset == length)
        {
            elapsedBeforeSignal += length;
            return waiting ? length : 0;
        }

        elapsedBeforeSignal = -1;
        if (! waiting)
            return 0;

        // Lookahead may have changed during an empty pre-roll.
        mute += latency;
        nominal = mute;
        previousLatency = latency;
        waiting = false;
        return offset;
    }

    void apply (float* const* output, int channels, int length, bool audible, int prefix = 0) noexcept
    {
        jassert (prefix >= 0 && prefix <= length);
        const int consumed = juce::jmin (mute, length - prefix);
        const int silent = prefix + consumed;
        if (audible && silent > 0)
            for (int ch = 0; ch < channels; ++ch)
                juce::FloatVectorOperations::clear (output[ch], silent);
        mute -= consumed;
        nominal -= consumed;

        for (int i = silent; i < length && position < rise; ++i, ++position)
        {
            if (audible)
            {
                const float t = static_cast<float> (position) / static_cast<float> (rise);
                const float gain = t * t * (3.0f - 2.0f * t);
                for (int ch = 0; ch < channels; ++ch)
                    output[ch][i] *= gain;
            }
        }
    }

private:
    std::int64_t elapsedBeforeSignal = 0;
    float minimum = 0.0f;
    bool waiting = false;
    int mute = 0, rise = 0, position = 0;
    int nominal = 0, previousLatency = 0;
};

} // namespace livetrack_rnnoise
