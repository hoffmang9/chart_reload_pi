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

Action Scheduler::Next(Millis now, bool have_requests, bool settings_open) {
  bool recent = started_ && now - *started_ < kRerunWindowMs;
  bool rerun_due = rerun_ && !recent;
  if (!have_requests && !rerun_due) return Action::kNothing;
  // The update would conflict with the settings dialog, which has its own
  // copy of the chart folders.
  if (settings_open) return Action::kWaitForSettings;
  if (recent) {
    if (!have_requests) return Action::kNothing;
    rerun_ = true;
    return Action::kQueue;
  }
  started_ = now;
  starting_rerun_ = rerun_;
  rerun_ = false;
  return Action::kStart;
}

TimerCheck FrameTimerWatch::Next(Millis now) {
  if (!update_started_ || now > *update_started_ + kWatchMs) {
    return {TimerState::kNotWatching};
  }
  // Each restart starts OpenCPN's timer over, so give it time to fire before
  // judging it again. Restarting on every tick would keep resetting a timer
  // that is about to fire, and it never would.
  Millis last_sign = std::max({*update_started_, last_fix_, last_restart_});
  if (now - last_sign >= kStoppedMs) return {TimerState::kStopped, restarts_};
  if (restarts_ > 0 && last_fix_ > last_restart_) {
    int took = restarts_;
    restarts_ = 0;
    return {TimerState::kRunningAgain, took};
  }
  return {TimerState::kRunning};
}

namespace {

// At most four digits, so std::stoi cannot throw; a longer number is no
// version.
std::optional<int> ParseField(const std::string& config, const char* name) {
  std::regex pattern(std::string("\"") + name +
                     "\"\\s*:\\s*([0-9]{1,4})(?![0-9])");
  std::smatch match;
  if (!std::regex_search(config, match, pattern)) return std::nullopt;
  return std::stoi(match[1].str());
}

}  // namespace

std::optional<OpenCpnVersion> ParseOpenCpnVersion(const std::string& config) {
  std::optional<int> major = ParseField(config, "OpenCPN Version Major");
  std::optional<int> minor = ParseField(config, "OpenCPN Version Minor");
  if (!major || !minor) return std::nullopt;
  return OpenCpnVersion{*major, *minor};
}

bool CanRestartFrameTimer(const OpenCpnVersion& version) {
  return version.major == 5 && version.minor >= 8 && version.minor <= 14;
}

}  // namespace chart_reload
