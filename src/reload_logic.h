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
// tested on their own. Times are milliseconds on a steady clock (the plugin
// uses std::chrono::steady_clock): wall-clock time can step backwards, for
// example when GPS or NTP corrects it.

#include <cstdint>
#include <optional>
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
  // What to do now, on every tick. Records the start (kStart) or the queued
  // requests (kQueue) itself: the caller only carries the action out.
  Action Next(Millis now, bool have_requests, bool settings_open);
  // OpenCPN refused the update Next() last said to start. If requests
  // answered "queued" were waiting for it, try again once the window after
  // it has passed; requests answered with the refusal have been told.
  void Refused() { rerun_ = starting_rerun_; }

private:
  std::optional<Millis> started_;  // when the last update started
  bool rerun_ = false;             // queued requests need another update
  bool starting_rerun_ = false;    // the last start was such an update
};

// What the frame timer is doing, judged by position fixes.
enum class TimerState {
  kNotWatching,   // no update in the last kWatchMs
  kRunning,       // fixes are arriving, or a restart is too recent to judge
  kRunningAgain,  // fixes arrived after restarts
  kStopped,       // no fix for kStoppedMs: restart the timer
};

struct TimerCheck {
  TimerState state;
  // kStopped: restarts so far (0 the first time). kRunningAgain: how many
  // restarts it took. Otherwise 0.
  int restarts = 0;
};

// Watches OpenCPN's 1 Hz frame timer after an update (see
// ChartReloadPi::RestartFrameTimer).
class FrameTimerWatch {
public:
  void UpdateStarted(Millis now) {
    update_started_ = now;
    restarts_ = 0;
  }
  // A position fix from the frame timer, not from a restart.
  void Fix(Millis now) { last_fix_ = now; }
  void Restarted(Millis now) {
    last_restart_ = now;
    ++restarts_;
  }
  // What the timer is doing now, on every tick. Starts counting restarts
  // over once the timer runs again.
  TimerCheck Next(Millis now);

private:
  // Signs of life: the timer counts as stopped kStoppedMs after the last.
  // Watching lasts kWatchMs from the update.
  std::optional<Millis> update_started_;
  Millis last_fix_ = 0;
  Millis last_restart_ = 0;
  int restarts_ = 0;  // since the update, or since the timer last ran again
};

struct OpenCpnVersion {
  int major;
  int minor;
};

// The OpenCPN version from the body of the "OpenCPN Config" plugin message,
// if it has one.
std::optional<OpenCpnVersion> ParseOpenCpnVersion(const std::string& config);

// Whether RestartFrameTimer() is known to be right for this OpenCPN: the
// frame timer's ID and handler are the same in 5.8 through 5.14.
bool CanRestartFrameTimer(const OpenCpnVersion& version);

}  // namespace chart_reload

#endif
