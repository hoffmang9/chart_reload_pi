/*
 * chart_reload_pi: reload OpenCPN's charts when another program asks.
 *
 * Copyright (C) 2026 Gene Hoffman
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the Free
 * Software Foundation; either version 2 of the License, or (at your option)
 * any later version. See LICENSE.
 */
#ifndef CHART_RELOAD_LOGIC_H
#define CHART_RELOAD_LOGIC_H

// The plugin's decisions, kept free of wxWidgets and OpenCPN so they can be
// tested on their own. Times are milliseconds on any steady scale.

#include <cstdint>
#include <string>

namespace chart_reload {

using Millis = std::int64_t;

// An update started this recently may not have seen new files: answer
// "queued" and run another one when the window has passed.
constexpr Millis kRerunWindowMs = 5 * 60 * 1000;
// After an update, how long to make sure OpenCPN's main timer keeps running.
constexpr Millis kWatchMs = 30 * 60 * 1000;
// No position fix for this long means the main timer has stopped.
constexpr Millis kStoppedMs = 3000;

// What to do about pending requests.
enum class Action {
  kNothing,          // no requests, no rerun due
  kWaitForSettings,  // leave the requests until the settings dialog closes
  kQueue,            // answer "queued"; an update runs when the window ends
  kStart,            // start an update and answer "started"
};

// Decides when to start chart database updates.
class Scheduler {
public:
  Action Decide(Millis now, bool have_requests, bool settings_open) const;
  void Queued() { rerun_ = true; }
  void Started(Millis now) {
    started_ = now;
    rerun_ = false;
  }

private:
  Millis started_ = 0;  // last update started, 0 if none
  bool rerun_ = false;  // queued requests need another update
};

// What the frame timer is doing, judged by position fixes.
enum class TimerState {
  kNotWatching,   // no update in the last kWatchMs
  kRunning,       // fixes are arriving, or a restart is too recent to judge
  kRunningAgain,  // fixes arrived after restarts; see recovered_after()
  kStopped,       // no fix for kStoppedMs: restart the timer
};

// Watches OpenCPN's 1 Hz frame timer after an update (see
// ChartReloadPi::RestartFrameTimer).
class FrameTimerWatch {
public:
  void UpdateStarted(Millis now) {
    watch_until_ = now + kWatchMs;
    restarts_ = 0;
  }
  // A position fix from the frame timer, not from a restart.
  void Fix(Millis now) { last_fix_ = now; }
  void Restarted(Millis now) {
    last_restart_ = now;
    ++restarts_;
  }
  // Restarts since the update, or since the timer was last seen running.
  int restarts() const { return restarts_; }
  // After kRunningAgain: how many restarts it took.
  int recovered_after() const { return recovered_after_; }
  TimerState Check(Millis now);

private:
  Millis watch_until_ = 0;
  Millis last_fix_ = 0;
  Millis last_restart_ = 0;
  int restarts_ = 0;
  int recovered_after_ = 0;
};

// The OpenCPN version from the body of the "OpenCPN Config" plugin message.
// Leaves `major` and `minor` alone if they are missing.
void ParseOpenCpnVersion(const std::string& config, int* major, int* minor);

// Whether RestartFrameTimer() is known to be right for this OpenCPN: the
// frame timer's ID and handler are the same in 5.8 through 5.14.
bool CanRestartFrameTimer(int major, int minor);

}  // namespace chart_reload

#endif
