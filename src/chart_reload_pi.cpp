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
#include "chart_reload_pi.h"

#include <wx/dcmemory.h>
#include <wx/dir.h>
#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/regex.h>
#include <wx/utils.h>

#include "version.h"

namespace {

// How often the plugin looks for requests and checks the frame timer.
constexpr int kTickMs = 1000;
// An update started this recently may not have seen new files: answer
// "queued" and run another one when the window has passed.
constexpr long kRerunWindowMs = 5 * 60 * 1000;
// After an update, how long to make sure OpenCPN's main timer keeps running.
constexpr long kWatchMs = 30 * 60 * 1000;
// No position fix for this long means the main timer has stopped.
constexpr long kStoppedMs = 3000;
// Results and stray temporary files older than this are deleted.
constexpr long kMaxResultAgeMs = 24L * 60 * 60 * 1000;
constexpr long kCleanupEveryMs = 60L * 60 * 1000;

// OpenCPN's 1 Hz frame timer, FRAME_TIMER_1 in model/include/model/idents.h:
// wxID_HIGHEST + 3 in every release from 5.8 through 5.14.
constexpr int kFrameTimer1Id = wxID_HIGHEST + 3;

wxLongLong Now() { return wxGetUTCTimeMillis(); }

wxString Join(const wxString& dir, const wxString& name) {
  return dir + wxFileName::GetPathSeparator() + name;
}

// Write `text` to `path` through a temporary file in the same folder, so a
// reader never sees a partial file.
bool WriteAtomically(const wxString& path, const wxString& text) {
  wxString tmp = path + ".tmp";
  {
    wxFFile file(tmp, "w");
    if (!file.IsOpened() || !file.Write(text)) return false;
  }
  return wxRenameFile(tmp, path, true);
}

void Log(const wxString& message) {
  wxLogMessage("chart_reload_pi: %s", message);
}

}  // namespace

extern "C" DECL_EXP opencpn_plugin* create_pi(void* ppimgr) {
  return new ChartReloadPi(ppimgr);
}

extern "C" DECL_EXP void destroy_pi(opencpn_plugin* p) { delete p; }

ChartReloadPi::ChartReloadPi(void* ppimgr) : opencpn_plugin_118(ppimgr) {}

ChartReloadPi::~ChartReloadPi() = default;

int ChartReloadPi::Init() {
  m_dir = Join(*GetpPrivateApplicationDataLocation(), "chart_reload");
  m_requests_dir = Join(m_dir, "requests");
  if (!wxFileName::Mkdir(m_requests_dir, wxS_DIR_DEFAULT,
                         wxPATH_MKDIR_FULL)) {
    Log("cannot create " + m_requests_dir);
  }
  WriteAlive();

  m_bitmap = wxBitmap(32, 32);
  {
    wxMemoryDC dc(m_bitmap);
    dc.SetBackground(wxBrush(wxColour(40, 110, 170)));
    dc.Clear();
    dc.SetPen(wxPen(*wxWHITE, 3));
    dc.SetBrush(*wxTRANSPARENT_BRUSH);
    dc.DrawCircle(16, 16, 9);
  }

  m_tick.SetOwner(this);
  Bind(wxEVT_TIMER, &ChartReloadPi::OnTick, this, m_tick.GetId());
  m_tick.Start(kTickMs, wxTIMER_CONTINUOUS);
  Log("watching " + m_requests_dir);

  return WANTS_NMEA_EVENTS | WANTS_PLUGIN_MESSAGING;
}

bool ChartReloadPi::DeInit() {
  m_tick.Stop();
  Unbind(wxEVT_TIMER, &ChartReloadPi::OnTick, this, m_tick.GetId());
  RemoveAlive();
  return true;
}

int ChartReloadPi::GetAPIVersionMajor() { return 1; }
int ChartReloadPi::GetAPIVersionMinor() { return 18; }
int ChartReloadPi::GetPlugInVersionMajor() { return PLUGIN_VERSION_MAJOR; }
int ChartReloadPi::GetPlugInVersionMinor() { return PLUGIN_VERSION_MINOR; }
int ChartReloadPi::GetPlugInVersionPatch() { return PLUGIN_VERSION_PATCH; }
int ChartReloadPi::GetPlugInVersionPost() { return 0; }
const char* ChartReloadPi::GetPlugInVersionPre() { return PLUGIN_VERSION_PRE; }
const char* ChartReloadPi::GetPlugInVersionBuild() { return ""; }
wxBitmap* ChartReloadPi::GetPlugInBitmap() { return &m_bitmap; }
wxString ChartReloadPi::GetCommonName() { return "Chart Reload"; }

wxString ChartReloadPi::GetShortDescription() {
  return "Reload charts when another program changes them";
}

wxString ChartReloadPi::GetLongDescription() {
  return "Lets a chart downloader running outside OpenCPN (for example "
         "enc-sync) make a running OpenCPN load the charts it changed, "
         "without restarting OpenCPN. Requests are files in the "
         "chart_reload folder of the OpenCPN data folder; see PROTOCOL.md.";
}

void ChartReloadPi::SetPositionFixEx(PlugIn_Position_Fix_Ex&) {
  // OpenCPN sends a fix on every tick of its 1 Hz frame timer, with or
  // without a GPS, so fixes show that the timer is running. The tick that
  // RestartFrameTimer() runs itself proves nothing.
  if (m_restarting) {
    ++m_fixes_while_restarting;
    return;
  }
  m_last_fix = Now();
  if (!m_fix_logged) {
    Log("receiving position fixes from OpenCPN's main timer");
    m_fix_logged = true;
  }
}

void ChartReloadPi::SetPluginMessage(wxString& message_id,
                                     wxString& message_body) {
  if (message_id != "OpenCPN Config") return;
  wxRegEx major("\"OpenCPN Version Major\"[[:space:]]*:[[:space:]]*([0-9]+)");
  wxRegEx minor("\"OpenCPN Version Minor\"[[:space:]]*:[[:space:]]*([0-9]+)");
  long value = 0;
  if (major.Matches(message_body) && major.GetMatch(message_body, 1).ToLong(&value))
    m_ocpn_major = static_cast<int>(value);
  if (minor.Matches(message_body) && minor.GetMatch(message_body, 1).ToLong(&value))
    m_ocpn_minor = static_cast<int>(value);
}

void ChartReloadPi::OnTick(wxTimerEvent&) {
  wxLongLong now = Now();
  WatchFrameTimer(now);
  HandleRequests(now);
  if (now - m_last_cleanup > kCleanupEveryMs) {
    RemoveOldFiles(now);
    m_last_cleanup = now;
  }
}

wxArrayString ChartReloadPi::PendingRequests() const {
  wxArrayString requests;
  if (!wxDir::Exists(m_requests_dir)) return requests;
  wxDir::GetAllFiles(m_requests_dir, &requests, "*.request", wxDIR_FILES);
  // wx matches "*.request" against "x.request.tmp" on some platforms.
  for (size_t i = requests.size(); i-- > 0;) {
    if (!requests[i].EndsWith(".request")) requests.RemoveAt(i);
  }
  return requests;
}

void ChartReloadPi::HandleRequests(wxLongLong now) {
  wxArrayString requests = PendingRequests();
  bool rerun_due =
      m_rerun && now - m_update_started >= kRerunWindowMs;
  if (requests.empty() && !rerun_due) return;

  // The update would conflict with the settings dialog, which has its own
  // copy of the chart folders. Leave the requests until it is closed.
  wxDialog* options = GetActiveOptionsDialog();
  if (options && options->IsShown()) {
    if (!m_waiting_logged) {
      Log("chart reload requested; waiting for the settings dialog to close");
      m_waiting_logged = true;
    }
    return;
  }
  m_waiting_logged = false;

  if (m_update_started != 0 && now - m_update_started < kRerunWindowMs) {
    if (!requests.empty()) {
      Answer(requests, "status=queued\n");
      m_rerun = true;
    }
    return;
  }

  StartUpdate(now);
  if (!requests.empty()) {
    Answer(requests, "status=started\n");
  }
}

void ChartReloadPi::StartUpdate(wxLongLong now) {
  wxArrayString dirs = GetChartDBDirArrayString();
  Log(wxString::Format("updating the chart database (%zu chart folders)",
                       dirs.size()));
  m_update_started = now;
  m_watch_until = now + kWatchMs;
  m_rerun = false;
  m_restarts = 0;
  // Every folder must be passed: the list replaces OpenCPN's chart folders.
  UpdateChartDBInplace(dirs, false, false);
}

void ChartReloadPi::Answer(const wxArrayString& requests,
                           const wxString& result) {
  for (const wxString& request : requests) {
    wxString path = request.BeforeLast('.') + ".result";
    if (!WriteAtomically(path, result)) {
      Log("cannot write " + path);
    }
    wxRemoveFile(request);
  }
}

// OpenCPN 5.14 stops the frame's 1 Hz and 10 Hz timers when a plugin calls
// UpdateChartDBInplace() and never starts them again (OpenCPN issue #5518):
// own ship, AIS, tracks and anchor watch freeze. The 1 Hz timer's handler restarts both timers each time it
// runs, so when position fixes stop after an update, run that handler once
// by sending it a timer event.
void ChartReloadPi::WatchFrameTimer(wxLongLong now) {
  if (m_update_started == 0 || now > m_watch_until) return;
  // Each restart starts OpenCPN's timer over, so give it time to fire
  // before restarting it again.
  wxLongLong last_sign = m_last_fix > m_last_restart ? m_last_fix : m_last_restart;
  if (now - last_sign < kStoppedMs) {
    if (m_restarts > 0 && m_last_fix > m_last_restart) {
      Log(wxString::Format("OpenCPN's main timer is running again (%d restart%s)",
                           m_restarts, m_restarts == 1 ? "" : "s"));
      m_restarts = 0;
    }
    return;
  }
  if (!CanRestartFrameTimer()) {
    if (!m_untested_logged) {
      Log(wxString::Format(
          "OpenCPN's main timer seems stopped, but restarting it is only "
          "tested on OpenCPN 5.8 to 5.14 (this is %d.%d)",
          m_ocpn_major, m_ocpn_minor));
      m_untested_logged = true;
    }
    return;
  }
  if (m_restarts == 0) Log("OpenCPN's main timer stopped; restarting it");
  RestartFrameTimer();
  m_last_restart = now;
  ++m_restarts;
}

bool ChartReloadPi::CanRestartFrameTimer() const {
  return m_ocpn_major == 5 && m_ocpn_minor >= 8 && m_ocpn_minor <= 14;
}

void ChartReloadPi::RestartFrameTimer() {
  wxWindow* frame = wxTheApp ? wxTheApp->GetTopWindow() : nullptr;
  if (!frame) return;
  // A timer that is never started, used only to build the event: OpenCPN's
  // frame dispatches EVT_TIMER(FRAME_TIMER_1) by ID to MyFrame::OnFrameTimer1.
  wxTimer frame_timer(frame, kFrameTimer1Id);
  wxTimerEvent event(frame_timer);
  m_restarting = true;
  m_fixes_while_restarting = 0;
  bool handled = frame->GetEventHandler()->ProcessEvent(event);
  m_restarting = false;
  if (m_restarts == 0) {
    Log(wxString::Format("sent the timer event to %s: handled=%d, ran the "
                         "timer handler=%d",
                         frame->GetClassInfo()->GetClassName(), handled,
                         m_fixes_while_restarting > 0));
  }
}

void ChartReloadPi::WriteAlive() {
  wxString text = wxString::Format("pid=%lu\nprotocol=1\nversion=%s\n",
                                   wxGetProcessId(), PLUGIN_VERSION_STRING);
  if (!WriteAtomically(Join(m_dir, "alive"), text)) {
    Log("cannot write " + Join(m_dir, "alive"));
  }
}

void ChartReloadPi::RemoveAlive() {
  // Only remove our own file: another OpenCPN may have replaced it.
  wxString path = Join(m_dir, "alive");
  wxFFile file(path, "r");
  wxString text;
  if (!file.IsOpened() || !file.ReadAll(&text)) return;
  file.Close();
  if (text.Contains(wxString::Format("pid=%lu\n", wxGetProcessId()))) {
    wxRemoveFile(path);
  }
}

void ChartReloadPi::RemoveOldFiles(wxLongLong now) {
  if (!wxDir::Exists(m_requests_dir)) return;
  wxArrayString files;
  wxDir::GetAllFiles(m_requests_dir, &files, wxEmptyString, wxDIR_FILES);
  for (const wxString& path : files) {
    if (!path.EndsWith(".result") && !path.EndsWith(".tmp")) continue;
    wxDateTime modified = wxFileName(path).GetModificationTime();
    if (modified.IsValid() &&
        now - modified.GetValue() > kMaxResultAgeMs) {
      wxRemoveFile(path);
    }
  }
}
