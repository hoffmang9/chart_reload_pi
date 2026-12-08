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
#ifndef CHART_RELOAD_REQUEST_FOLDER_H
#define CHART_RELOAD_REQUEST_FOLDER_H

#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

namespace chart_reload {

namespace fs = std::filesystem;

// The plugin's side of the chart_reload folder (see PROTOCOL.md). Free of
// wxWidgets and OpenCPN so it can be tested on its own.
class RequestFolder {
public:
  // `dir` is <OpenCPN data folder>/chart_reload.
  explicit RequestFolder(fs::path dir) : dir_(std::move(dir)) {}

  const fs::path& dir() const { return dir_; }
  fs::path requests_dir() const { return dir_ / "requests"; }

  // Create the folder and its requests folder.
  bool Create() const;

  // Announce the plugin, running in process `pid`.
  bool WriteAlive(unsigned long pid, const std::string& version) const;
  // Withdraw the announcement, unless another process has replaced it.
  void RemoveAlive(unsigned long pid) const;

  // Requests waiting for an answer, oldest name first.
  std::vector<fs::path> Pending() const;
  // Write `result` for each request, then delete the request, even when its
  // result could not be written: a request left behind would start another
  // update. A request that is gone without a result tells the client that
  // no answer is coming (PROTOCOL.md). False if a result could not be
  // written.
  bool Answer(const std::vector<fs::path>& requests,
              const std::string& result) const;

  // Delete results and stray temporary files older than `max_age`.
  void RemoveOldFiles(std::chrono::milliseconds max_age) const;

private:
  fs::path dir_;
};

// Write `text` to `path` through a temporary file in the same folder, so a
// reader never sees a partial file.
bool WriteAtomically(const fs::path& path, const std::string& text);

}  // namespace chart_reload

#endif
