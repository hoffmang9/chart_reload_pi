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

// Tests for the plugin's logic and its side of the request protocol. No
// wxWidgets or OpenCPN needed: run the binary, it exits non-zero on failure.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

#include "reload_logic.h"
#include "request_folder.h"

using namespace chart_reload;

namespace {

int failures = 0;

#define CHECK(condition)                                                    \
  do {                                                                      \
    if (!(condition)) {                                                     \
      std::fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, \
                   #condition);                                             \
      ++failures;                                                           \
    }                                                                       \
  } while (0)

std::string Read(const fs::path& path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)),
                     std::istreambuf_iterator<char>());
}

void Write(const fs::path& path, const std::string& text) {
  std::ofstream(path, std::ios::binary) << text;
}

std::vector<std::string> Names(const fs::path& dir) {
  std::vector<std::string> names;
  for (const auto& entry : fs::directory_iterator(dir)) {
    names.push_back(entry.path().filename().string());
  }
  std::sort(names.begin(), names.end());
  return names;
}

// A fresh, empty folder, deleted when the test ends.
class TempDir {
public:
  TempDir() {
    std::random_device random;
    path_ = fs::temp_directory_path() /
            ("chart_reload_test-" + std::to_string(random()));
    fs::create_directories(path_);
  }
  ~TempDir() {
    std::error_code error;
    fs::remove_all(path_, error);
  }
  const fs::path& path() const { return path_; }

private:
  fs::path path_;
};

void SchedulerStartsAndQueues() {
  Scheduler scheduler;
  CHECK(scheduler.Decide(1000, false, false) == Action::kNothing);
  CHECK(scheduler.Decide(1000, true, true) == Action::kWaitForSettings);
  CHECK(scheduler.Decide(1000, true, false) == Action::kStart);
  scheduler.Started(1000);

  // Within the window: queue, then rerun once the window has passed, even
  // with no new requests.
  Millis later = 1000 + kRerunWindowMs - 1;
  CHECK(scheduler.Decide(later, false, false) == Action::kNothing);
  CHECK(scheduler.Decide(later, true, false) == Action::kQueue);
  scheduler.Queued();
  CHECK(scheduler.Decide(later, false, false) == Action::kNothing);
  Millis due = 1000 + kRerunWindowMs;
  CHECK(scheduler.Decide(due, false, true) == Action::kWaitForSettings);
  CHECK(scheduler.Decide(due, false, false) == Action::kStart);
  scheduler.Started(due);
  CHECK(scheduler.Decide(due + kRerunWindowMs, false, false) ==
        Action::kNothing);
}

void WatchIgnoresTheTimerWithoutAnUpdate() {
  FrameTimerWatch watch;
  CHECK(watch.Check(100000) == TimerState::kNotWatching);
  watch.UpdateStarted(0);
  CHECK(watch.Check(kWatchMs + 1) == TimerState::kNotWatching);
}

void WatchRestartsAStoppedTimerUntilItRuns() {
  FrameTimerWatch watch;
  watch.Fix(9000);
  watch.UpdateStarted(10000);
  watch.Fix(10500);  // the last fix before the timers stop
  CHECK(watch.Check(11000) == TimerState::kRunning);
  CHECK(watch.Check(13499) == TimerState::kRunning);
  CHECK(watch.Check(13500) == TimerState::kStopped);
  watch.Restarted(13500);

  // Too soon after a restart to tell: OpenCPN's timer needs a full second
  // to fire, and restarting it each tick would reset it forever.
  CHECK(watch.Check(14500) == TimerState::kRunning);
  CHECK(watch.Check(16499) == TimerState::kRunning);
  // No fix: restart again.
  CHECK(watch.Check(16500) == TimerState::kStopped);
  watch.Restarted(16500);
  CHECK(watch.restarts() == 2);

  watch.Fix(17501);
  CHECK(watch.Check(18000) == TimerState::kRunningAgain);
  CHECK(watch.recovered_after() == 2);
  CHECK(watch.restarts() == 0);
  watch.Fix(18501);
  CHECK(watch.Check(19000) == TimerState::kRunning);
}

void ParsesTheOpenCpnVersion() {
  int major = 0;
  int minor = 0;
  ParseOpenCpnVersion(
      "{\n  \"OpenCPN Version Major\" : 5,\n  \"OpenCPN Version Minor\" : "
      "14,\n  \"OpenCPN Version Patch\" : 2\n}",
      &major, &minor);
  CHECK(major == 5);
  CHECK(minor == 14);
  ParseOpenCpnVersion("{}", &major, &minor);
  CHECK(major == 5);
  CHECK(minor == 14);
}

void KnowsWhichVersionsItCanFix() {
  CHECK(!CanRestartFrameTimer(0, 0));  // no "OpenCPN Config" message yet
  CHECK(!CanRestartFrameTimer(5, 7));
  CHECK(CanRestartFrameTimer(5, 8));
  CHECK(CanRestartFrameTimer(5, 14));
  CHECK(!CanRestartFrameTimer(5, 15));
  CHECK(!CanRestartFrameTimer(6, 0));
}

void AliveFileFollowsTheProtocol() {
  TempDir temp;
  RequestFolder folder(temp.path() / "chart_reload");
  CHECK(folder.Create());
  CHECK(fs::is_directory(folder.requests_dir()));
  CHECK(folder.WriteAlive(4242, "0.1.0"));
  CHECK(Read(folder.dir() / "alive") ==
        "pid=4242\nprotocol=1\nversion=0.1.0\n");

  // Another OpenCPN's file stays.
  folder.RemoveAlive(42);
  CHECK(fs::exists(folder.dir() / "alive"));
  folder.RemoveAlive(4242);
  CHECK(!fs::exists(folder.dir() / "alive"));
  folder.RemoveAlive(4242);  // already gone
}

void RequestsAreAnsweredAndRemoved() {
  TempDir temp;
  RequestFolder folder(temp.path() / "chart_reload");
  CHECK(folder.Pending().empty());  // no folder yet
  CHECK(folder.Create());
  fs::path requests = folder.requests_dir();
  Write(requests / "2-7.request", "from=test\n");
  Write(requests / "1-7.request", "from=test\n");
  Write(requests / "3-7.request.tmp", "half written");
  Write(requests / "0-7.result", "status=started\n");
  fs::create_directory(requests / "4-7.request");  // not a file

  std::vector<fs::path> pending = folder.Pending();
  CHECK(pending.size() == 2);
  CHECK(pending.size() == 2 && pending[0].filename() == "1-7.request");

  CHECK(folder.Answer(pending, "status=started\n"));
  CHECK(Names(requests) ==
        (std::vector<std::string>{"0-7.result", "1-7.result", "2-7.result",
                                  "3-7.request.tmp", "4-7.request"}));
  CHECK(Read(requests / "1-7.result") == "status=started\n");
  CHECK(folder.Pending().empty());
}

void OldResultsAreRemoved() {
  TempDir temp;
  RequestFolder folder(temp.path() / "chart_reload");
  CHECK(folder.Create());
  fs::path requests = folder.requests_dir();
  auto old = fs::file_time_type::clock::now() - std::chrono::hours(25);
  for (const char* name : {"1.result", "2.request.tmp", "3.request"}) {
    Write(requests / name, "x");
    fs::last_write_time(requests / name, old);
  }
  Write(requests / "4.result", "fresh");
  folder.RemoveOldFiles(std::chrono::hours(24));
  // Unanswered requests stay, however old.
  CHECK(Names(requests) == (std::vector<std::string>{"3.request", "4.result"}));
}

void WritesAtomically() {
  TempDir temp;
  fs::path path = temp.path() / "file";
  CHECK(WriteAtomically(path, "one\n"));
  CHECK(WriteAtomically(path, "two\n"));
  CHECK(Read(path) == "two\n");
  CHECK(Names(temp.path()) == std::vector<std::string>{"file"});
  CHECK(!WriteAtomically(temp.path() / "missing" / "file", "x"));
}

}  // namespace

int main() {
  SchedulerStartsAndQueues();
  WatchIgnoresTheTimerWithoutAnUpdate();
  WatchRestartsAStoppedTimerUntilItRuns();
  ParsesTheOpenCpnVersion();
  KnowsWhichVersionsItCanFix();
  AliveFileFollowsTheProtocol();
  RequestsAreAnsweredAndRemoved();
  OldResultsAreRemoved();
  WritesAtomically();
  if (failures) {
    std::fprintf(stderr, "%d check(s) failed\n", failures);
    return 1;
  }
  std::printf("all tests passed\n");
  return 0;
}
