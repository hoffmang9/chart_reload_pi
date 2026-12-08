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
#include <optional>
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
  CHECK(scheduler.Next(1000, false, false) == Action::kNothing);
  // Waiting for the settings dialog records nothing.
  CHECK(scheduler.Next(1000, true, true) == Action::kWaitForSettings);
  CHECK(scheduler.Next(1000, true, false) == Action::kStart);

  // Within the window: queue, then rerun once the window has passed, even
  // with no new requests.
  Millis later = 1000 + kRerunWindowMs - 1;
  CHECK(scheduler.Next(later, false, false) == Action::kNothing);
  CHECK(scheduler.Next(later, true, false) == Action::kQueue);
  CHECK(scheduler.Next(later, false, false) == Action::kNothing);
  Millis due = 1000 + kRerunWindowMs;
  CHECK(scheduler.Next(due, false, true) == Action::kWaitForSettings);
  CHECK(scheduler.Next(due, false, false) == Action::kStart);
  CHECK(scheduler.Next(due + kRerunWindowMs, false, false) == Action::kNothing);
}

void SchedulerStartsAtTimeZero() {
  // A steady clock may start near zero.
  Scheduler scheduler;
  CHECK(scheduler.Next(0, true, false) == Action::kStart);
  CHECK(scheduler.Next(1, true, false) == Action::kQueue);
}

void SchedulerRetriesARefusedRerun() {
  Scheduler scheduler;
  CHECK(scheduler.Next(0, true, false) == Action::kStart);
  CHECK(scheduler.Next(1, true, false) == Action::kQueue);
  // The rerun the queued request waits for is refused: try again after
  // another window, without new requests.
  Millis due = kRerunWindowMs;
  CHECK(scheduler.Next(due, false, false) == Action::kStart);
  scheduler.Refused();
  CHECK(scheduler.Next(due + kRerunWindowMs - 1, false, false) ==
        Action::kNothing);
  CHECK(scheduler.Next(due + kRerunWindowMs, false, false) == Action::kStart);
  // That one runs: nothing more.
  CHECK(scheduler.Next(due + 3 * kRerunWindowMs, false, false) ==
        Action::kNothing);
}

void SchedulerDoesNotRetryARefusedFirstStart() {
  // The requests were answered with the refusal; nothing else waits.
  Scheduler scheduler;
  CHECK(scheduler.Next(0, true, false) == Action::kStart);
  scheduler.Refused();
  CHECK(scheduler.Next(kRerunWindowMs, false, false) == Action::kNothing);
}

void WatchIgnoresTheTimerWithoutAnUpdate() {
  FrameTimerWatch watch;
  CHECK(watch.Next(100000).state == TimerState::kNotWatching);
  watch.UpdateStarted(0);
  CHECK(watch.Next(kWatchMs + 1).state == TimerState::kNotWatching);
}

void WatchRestartsAStoppedTimerUntilItRuns() {
  FrameTimerWatch watch;
  watch.Fix(9000);
  watch.UpdateStarted(10000);
  watch.Fix(10500);  // the last fix before the timers stop
  CHECK(watch.Next(11000).state == TimerState::kRunning);
  CHECK(watch.Next(13499).state == TimerState::kRunning);
  TimerCheck check = watch.Next(13500);
  CHECK(check.state == TimerState::kStopped);
  CHECK(check.restarts == 0);
  watch.Restarted(13500);

  // Too soon after a restart to tell: OpenCPN's timer needs a full second
  // to fire, and restarting it each tick would reset it forever.
  CHECK(watch.Next(14500).state == TimerState::kRunning);
  CHECK(watch.Next(16499).state == TimerState::kRunning);
  // No fix: restart again.
  check = watch.Next(16500);
  CHECK(check.state == TimerState::kStopped);
  CHECK(check.restarts == 1);
  watch.Restarted(16500);

  watch.Fix(17501);
  check = watch.Next(18000);
  CHECK(check.state == TimerState::kRunningAgain);
  CHECK(check.restarts == 2);
  watch.Fix(18501);
  CHECK(watch.Next(19000).state == TimerState::kRunning);

  // Stopped again later: counting starts over.
  check = watch.Next(21501);
  CHECK(check.state == TimerState::kStopped);
  CHECK(check.restarts == 0);
}

void WatchCountsFromTheUpdateWithoutFixes() {
  // No fix has ever arrived: the timer is judged from the update's start.
  FrameTimerWatch watch;
  watch.UpdateStarted(100000);
  CHECK(watch.Next(102999).state == TimerState::kRunning);
  CHECK(watch.Next(103000).state == TimerState::kStopped);
}

void ParsesTheOpenCpnVersion() {
  std::optional<OpenCpnVersion> version = ParseOpenCpnVersion(
      "{\n  \"OpenCPN Version Major\" : 5,\n  \"OpenCPN Version Minor\" : "
      "14,\n  \"OpenCPN Version Patch\" : 2\n}");
  CHECK(version && version->major == 5 && version->minor == 14);
  CHECK(!ParseOpenCpnVersion("{}"));
  CHECK(!ParseOpenCpnVersion("{\"OpenCPN Version Major\": 5}"));
  CHECK(
      !ParseOpenCpnVersion("{\"OpenCPN Version Major\": 99999999999999999999, "
                           "\"OpenCPN Version Minor\": 1}"));
}

void KnowsWhichVersionsItCanFix() {
  CHECK(!CanRestartFrameTimer({5, 7}));
  CHECK(CanRestartFrameTimer({5, 8}));
  CHECK(CanRestartFrameTimer({5, 14}));
  CHECK(!CanRestartFrameTimer({5, 15}));
  CHECK(!CanRestartFrameTimer({6, 0}));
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

void UnanswerableRequestsAreRemoved() {
  // The result cannot be written (here a folder is in its way): the request
  // goes anyway, and Answer() says so.
  TempDir temp;
  RequestFolder folder(temp.path() / "chart_reload");
  CHECK(folder.Create());
  fs::path requests = folder.requests_dir();
  Write(requests / "5-7.request", "from=test\n");
  fs::create_directories(requests / "5-7.result" / "in-the-way");
  CHECK(!folder.Answer(folder.Pending(), "status=started\n"));
  CHECK(Names(requests) == std::vector<std::string>{"5-7.result"});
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
  SchedulerStartsAtTimeZero();
  SchedulerRetriesARefusedRerun();
  SchedulerDoesNotRetryARefusedFirstStart();
  WatchIgnoresTheTimerWithoutAnUpdate();
  WatchRestartsAStoppedTimerUntilItRuns();
  WatchCountsFromTheUpdateWithoutFixes();
  ParsesTheOpenCpnVersion();
  KnowsWhichVersionsItCanFix();
  AliveFileFollowsTheProtocol();
  RequestsAreAnsweredAndRemoved();
  UnanswerableRequestsAreRemoved();
  OldResultsAreRemoved();
  WritesAtomically();
  if (failures) {
    std::fprintf(stderr, "%d check(s) failed\n", failures);
    return 1;
  }
  std::printf("all tests passed\n");
  return 0;
}
