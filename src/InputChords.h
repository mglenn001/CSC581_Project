#pragma once

/*
 * Watches for Chords (keys pressed at the same time) and Sequences (keys
 * pressed in order within a time limit), then sends an InputChord event.
 * Uses plain ints for keys and a callback for key state, so it works without
 * SDL or a window.
 */

#include <algorithm>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "EventManager.h"

class ChordDetector {
public:
    using KeyStateFn = std::function<bool(int key)>;

    ChordDetector(EventManager& events, KeyStateFn keyDown)
        : events_(events), keyDown_(std::move(keyDown)) {}

    // All keys must be pressed within windowMs. Fires once until a key is released
    void addChord(const std::string& name, std::vector<int> keys, int64_t windowMs = 120) {
        chords_.push_back({name, std::move(keys), windowMs, false});
        watchAll();
    }

    // Keys must be pressed in order, each within maxGapMs of the previous one
    void addSequence(const std::string& name, std::vector<int> keys, int64_t maxGapMs = 250) {
        sequences_.push_back({name, std::move(keys), maxGapMs});
        watchAll();
    }

    // Call once per frame with the current time and optional source ID
    void update(int64_t nowMs, int sourceId = 0) {
        // Track newly pressed and released keys this frame
        std::vector<int> pressedNow;
        for (int key : watched_) {
            bool down = keyDown_ && keyDown_(key);
            bool wasDown = held_.count(key) > 0;
            if (down && !wasDown) {
                held_.insert(key);
                lastPress_[key] = nowMs;
                pressedNow.push_back(key);
            } else if (!down && wasDown) {
                held_.erase(key);
            }
        }

        // Check chords: all keys held, pressed close together, not yet fired
        for (Chord& c : chords_) {
            bool allDown = std::all_of(c.keys.begin(), c.keys.end(),
                                       [this](int k) { return held_.count(k) > 0; });
            if (!allDown) {
                c.fired = false; // reset once any key is let go
                continue;
            }
            if (c.fired) {
                continue; // already fired while still held
            }
            int64_t first = nowMs, last = 0;
            for (int k : c.keys) {
                first = std::min(first, lastPress_[k]);
                last = std::max(last, lastPress_[k]);
            }
            if (last - first <= c.windowMs) {
                c.fired = true;
                raise(c.name, nowMs, sourceId);
            }
        }

        // Save recent presses and check if a sequence just completed
        for (int key : pressedNow) {
            history_.push_back({key, nowMs});
        }
        while (history_.size() > 16) {
            history_.pop_front();
        }
        if (!pressedNow.empty()) {
            for (const Sequence& s : sequences_) {
                if (matches(s)) {
                    raise(s.name, nowMs, sourceId);
                    history_.clear(); // clear history so extra taps don't re-trigger
                    break;
                }
            }
        }
    }

    // Clear held keys, press history, and fired chord states
    void reset() {
        held_.clear();
        history_.clear();
        for (Chord& c : chords_) c.fired = false;
    }

private:
    struct Chord {
        std::string name;
        std::vector<int> keys;
        int64_t windowMs;
        bool fired;
    };
    struct Sequence {
        std::string name;
        std::vector<int> keys;
        int64_t maxGapMs;
    };

    void watchAll() {
        std::set<int> keys;
        for (const Chord& c : chords_) keys.insert(c.keys.begin(), c.keys.end());
        for (const Sequence& s : sequences_) keys.insert(s.keys.begin(), s.keys.end());
        watched_.assign(keys.begin(), keys.end());
    }

    // Check if the most recent presses match the sequence in order and timing
    bool matches(const Sequence& s) const {
        if (s.keys.empty() || history_.size() < s.keys.size()) {
            return false;
        }
        size_t start = history_.size() - s.keys.size();
        for (size_t i = 0; i < s.keys.size(); i++) {
            const auto& press = history_.at(start + i);
            if (press.first != s.keys.at(i)) {
                return false;
            }
            if (i > 0 && press.second - history_.at(start + i - 1).second > s.maxGapMs) {
                return false;
            }
        }
        return true;
    }

    void raise(const std::string& name, int64_t nowMs, int sourceId) {
        GameEvent e;
        e.type = EventType::InputChord;
        e.priority = EventPriority::High;
        e.timestamp = nowMs;
        e.sourceId = sourceId;
        e.targetId = sourceId;
        e.detail = name;
        events_.raise(e);
    }

    EventManager& events_;
    KeyStateFn keyDown_;
    std::vector<Chord> chords_;
    std::vector<Sequence> sequences_;
    std::vector<int> watched_;
    std::set<int> held_;
    std::map<int, int64_t> lastPress_;
    std::deque<std::pair<int, int64_t>> history_; // (key, press time)
};