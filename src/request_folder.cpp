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
#include "request_folder.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <system_error>

namespace chart_reload {

bool WriteAtomically(const fs::path& path, const std::string& text) {
  fs::path tmp = path;
  tmp += ".tmp";
  {
    std::ofstream file(tmp, std::ios::binary | std::ios::trunc);
    if (!file || !file.write(text.data(), text.size()) || !file.flush()) {
      return false;
    }
  }
  std::error_code error;
  fs::rename(tmp, path, error);
  if (!error) return true;
  std::error_code ignored;  // keep `error`: the rename failed
  fs::remove(tmp, ignored);
  return false;
}

bool RequestFolder::Create() const {
  std::error_code error;
  fs::create_directories(requests_dir(), error);
  return fs::is_directory(requests_dir(), error);
}

bool RequestFolder::WriteAlive(unsigned long pid,
                               const std::string& version) const {
  return WriteAtomically(
      dir_ / "alive",
      "pid=" + std::to_string(pid) + "\nprotocol=1\nversion=" + version + "\n");
}

void RequestFolder::RemoveAlive(unsigned long pid) const {
  fs::path path = dir_ / "alive";
  std::ifstream file(path, std::ios::binary);
  std::string text((std::istreambuf_iterator<char>(file)),
                   std::istreambuf_iterator<char>());
  file.close();
  // Another OpenCPN may have replaced the file: only remove our own.
  std::string ours = "pid=" + std::to_string(pid) + "\n";
  if (text.compare(0, ours.size(), ours) == 0) {
    std::error_code error;
    fs::remove(path, error);
  }
}

std::vector<fs::path> RequestFolder::Pending() const {
  std::vector<fs::path> requests;
  std::error_code error;
  for (fs::directory_iterator it(requests_dir(), error), end;
       !error && it != end; it.increment(error)) {
    if (it->is_regular_file(error) && it->path().extension() == ".request") {
      requests.push_back(it->path());
    }
  }
  std::sort(requests.begin(), requests.end());
  return requests;
}

bool RequestFolder::Answer(const std::vector<fs::path>& requests,
                           const std::string& result) const {
  bool ok = true;
  for (const fs::path& request : requests) {
    fs::path answer = request;
    answer.replace_extension(".result");
    // The result goes first: a client that sees its request gone may stop
    // looking for the result.
    ok = WriteAtomically(answer, result) && ok;
    std::error_code error;
    fs::remove(request, error);
  }
  return ok;
}

void RequestFolder::RemoveOldFiles(std::chrono::milliseconds max_age) const {
  auto now = fs::file_time_type::clock::now();
  std::vector<fs::path> old;
  std::error_code error;
  for (fs::directory_iterator it(requests_dir(), error), end;
       !error && it != end; it.increment(error)) {
    fs::path extension = it->path().extension();
    if (extension != ".result" && extension != ".tmp") continue;
    std::error_code time_error;
    auto modified = it->last_write_time(time_error);
    if (!time_error && now - modified > max_age) old.push_back(it->path());
  }
  for (const fs::path& path : old) fs::remove(path, error);
}

}  // namespace chart_reload
