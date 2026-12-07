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
#include "reload_logic.h"

#include <algorithm>
#include <regex>

namespace chart_reload {

Action Scheduler::Decide(Millis now, bool have_requests,
                         bool settings_open) const {
  bool rerun_due = rerun_ && now - started_ >= kRerunWindowMs;
  if (!have_requests && !rerun_due) return Action::kNothing;
  // The update would conflict with the settings dialog, which has its own
  // copy of the chart folders.
  if (settings_open) return Action::kWaitForSettings;
  if (started_ != 0 && now - started_ < kRerunWindowMs) {
    return have_requests ? Action::kQueue : Action::kNothing;
  }
  return Action::kStart;
}

TimerState FrameTimerWatch::Check(Millis now) {
  if (watch_until_ == 0 || now > watch_until_) return TimerState::kNotWatching;
  // Each restart starts OpenCPN's timer over, so give it time to fire before
  // judging it again. Restarting on every tick would keep resetting a timer
  // that is about to fire, and it never would.
  Millis last_sign = std::max(last_fix_, last_restart_);
  if (now - last_sign >= kStoppedMs) return TimerState::kStopped;
  if (restarts_ > 0 && last_fix_ > last_restart_) {
    recovered_after_ = restarts_;
    restarts_ = 0;
    return TimerState::kRunningAgain;
  }
  return TimerState::kRunning;
}

namespace {

void ParseField(const std::string& config, const char* name, int* value) {
  std::regex pattern(std::string("\"") + name + "\"\\s*:\\s*([0-9]+)");
  std::smatch match;
  if (std::regex_search(config, match, pattern)) {
    *value = std::stoi(match[1].str());
  }
}

}  // namespace

void ParseOpenCpnVersion(const std::string& config, int* major, int* minor) {
  ParseField(config, "OpenCPN Version Major", major);
  ParseField(config, "OpenCPN Version Minor", minor);
}

bool CanRestartFrameTimer(int major, int minor) {
  return major == 5 && minor >= 8 && minor <= 14;
}

}  // namespace chart_reload
