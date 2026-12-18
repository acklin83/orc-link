#pragma once
//
// One slot of the parameter pool (core/Pool.h). It stands for one parameter of the
// hosted plug-in: name, value text and step count are that parameter's; its value is
// kept here and handed to the plug-in on the audio thread (Processor::processBlock).

#include "core/Pool.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

namespace orclink {

class PoolParam : public juce::AudioProcessorParameterWithID {
public:
    PoolParam(int slot, std::atomic<bool>& anyDirty)
        : juce::AudioProcessorParameterWithID(juce::ParameterID(poolId(slot), 1), juce::String::fromUTF8(kUnused)),
          anyDirty_(anyDirty)
    {
    }

    static constexpr const char* kUnused = "\xE2\x80\x93";   // "–": a slot the plug-in does not use

    // ── the DAW's side ────────────────────────────────────────────────────
    float getValue() const override { return value_.load(); }
    void setValue(float v) override
    {
        value_.store(v);
        dirty_.store(true);
        anyDirty_.store(true);
    }
    float getDefaultValue() const override { return default_.load(); }
    juce::String getName(int maximumLength) const override
    {
        const juce::SpinLock::ScopedLockType l(lock_);
        return (name_.isEmpty() ? juce::String::fromUTF8(kUnused) : name_).substring(0, maximumLength);
    }
    juce::String getLabel() const override
    {
        const juce::SpinLock::ScopedLockType l(lock_);
        return label_;
    }
    int getNumSteps() const override { return steps_.load(); }
    bool isDiscrete() const override { return discrete_.load(); }
    bool isBoolean() const override { return boolean_.load(); }

    // The plug-in's own text where it is safe to ask (the message thread), else a number.
    juce::String getText(float v, int maximumLength) const override
    {
        if (source_ != nullptr && juce::MessageManager::existsAndIsCurrentThread())
            return source_->getText(v, maximumLength);
        return juce::String(v, 3).substring(0, maximumLength);
    }
    float getValueForText(const juce::String& text) const override
    {
        if (source_ != nullptr && juce::MessageManager::existsAndIsCurrentThread())
            return source_->getValueForText(text);
        return juce::jlimit(0.0f, 1.0f, text.getFloatValue());
    }

    // ── ORC Link's side (message thread) ──────────────────────────────────
    // Takes on the hosted parameter p, or none (unused slot). The caller tells the
    // DAW afterwards (updateHostDisplay).
    void bind(juce::AudioProcessorParameter* p)
    {
        source_ = p;
        {
            const juce::SpinLock::ScopedLockType l(lock_);
            name_ = p != nullptr ? p->getName(128) : juce::String();
            label_ = p != nullptr ? p->getLabel() : juce::String();
        }
        steps_ = p != nullptr ? p->getNumSteps() : juce::AudioProcessor::getDefaultNumParameterSteps();
        discrete_ = p != nullptr && p->isDiscrete();
        boolean_ = p != nullptr && p->isBoolean();
        default_ = p != nullptr ? p->getDefaultValue() : 0.0f;
        dirty_ = false;
        const float v = p != nullptr ? p->getValue() : 0.0f;
        if (!juce::exactlyEqual(value_.exchange(v), v)) sendValueChangedMessageToListeners(v);
    }

    // The hosted plug-in moved it (its own window): tell the DAW, without sending it back.
    void fromHosted(float v)
    {
        if (std::abs(value_.load() - v) < 1.0e-6f) return;
        value_.store(v);
        sendValueChangedMessageToListeners(v);
    }

    // Audio thread: the value the DAW set since the last call, if any.
    bool takeDirty(float& v)
    {
        if (!dirty_.exchange(false)) return false;
        v = value_.load();
        return true;
    }

private:
    std::atomic<bool>& anyDirty_;
    std::atomic<float> value_ { 0.0f }, default_ { 0.0f };
    std::atomic<bool> dirty_ { false }, discrete_ { false }, boolean_ { false };
    std::atomic<int> steps_ { juce::AudioProcessor::getDefaultNumParameterSteps() };
    mutable juce::SpinLock lock_;
    juce::String name_, label_;
    juce::AudioProcessorParameter* source_ = nullptr;   // message thread only
};

} // namespace orclink
