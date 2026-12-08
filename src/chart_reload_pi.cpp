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

#include <wx/bmpbndl.h>
#include <wx/utils.h>

#include <chrono>

#include "icon_svg.h"
#include "version.h"

// wxWidgets 3.2 and later draw SVG with their built-in NanoSVG, except in
// ports without raw bitmap access, which OpenCPN does not use.
#ifndef wxHAS_SVG
#error "the plugin icon needs a wxWidgets with SVG support (wxHAS_SVG)"
#endif

using chart_reload::Action;
using chart_reload::Millis;
using chart_reload::TimerState;

namespace {

// How often the plugin looks for requests and checks the frame timer.
constexpr int kTickMs = 1000;
// Results and stray temporary files older than this are deleted.
constexpr std::chrono::hours kMaxResultAge(24);
constexpr Millis kCleanupEveryMs = 60L * 60 * 1000;

// OpenCPN's 1 Hz frame timer, FRAME_TIMER_1 in model/include/model/idents.h:
// wxID_HIGHEST + 3 in every release from 5.8 through 5.14.
constexpr int kFrameTimer1Id = wxID_HIGHEST + 3;

// The plugin list scales the icon to four characters wide, up to about 64
// pixels on a high-resolution screen.
constexpr int kIconPx = 64;

// Steady, unlike wxGetUTCTimeMillis(): the computer's clock can step back
// (GPS or NTP), and the scheduler and timer watch measure intervals.
Millis Now() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

chart_reload::fs::path ToPath(const wxString& path) {
#ifdef _WIN32
  return chart_reload::fs::path(path.ToStdWstring());
#else
  return chart_reload::fs::path(path.ToStdString(wxConvUTF8));
#endif
}

wxString FromPath(const chart_reload::fs::path& path) {
#ifdef _WIN32
  return wxString(path.wstring());
#else
  return wxString(path.string().c_str(), wxConvUTF8);
#endif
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
  m_folder = std::make_unique<chart_reload::RequestFolder>(
      ToPath(*GetpPrivateApplicationDataLocation()) / "chart_reload");
  wxString requests = FromPath(m_folder->requests_dir());
  if (!m_folder->Create()) Log("cannot create " + requests);
  if (!m_folder->WriteAlive(wxGetProcessId(), PLUGIN_VERSION_STRING)) {
    Log("cannot write " + FromPath(m_folder->dir() / "alive"));
  }

  m_folder->RemoveOldFiles(kMaxResultAge);
  m_last_cleanup = Now();

  m_tick.SetOwner(this);
  Bind(wxEVT_TIMER, &ChartReloadPi::OnTick, this, m_tick.GetId());
  m_tick.Start(kTickMs, wxTIMER_CONTINUOUS);
  Log("watching " + requests);

  return WANTS_NMEA_EVENTS | WANTS_PLUGIN_MESSAGING;
}

bool ChartReloadPi::DeInit() {
  m_tick.Stop();
  Unbind(wxEVT_TIMER, &ChartReloadPi::OnTick, this, m_tick.GetId());
  if (m_folder) m_folder->RemoveAlive(wxGetProcessId());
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
// OpenCPN may ask before Init(), for a plugin that is installed but disabled.
wxBitmap* ChartReloadPi::GetPlugInBitmap() {
  if (!m_bitmap.IsOk()) {
    const wxSize size(kIconPx, kIconPx);
    m_bitmap = wxBitmapBundle::FromSVG(kIconSvg, size).GetBitmap(size);
  }
  return &m_bitmap;
}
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
  m_watch.Fix(Now());
  if (!m_fix_logged) {
    Log("receiving position fixes from OpenCPN's main timer");
    m_fix_logged = true;
  }
}

void ChartReloadPi::SetPluginMessage(wxString& message_id,
                                     wxString& message_body) {
  if (message_id != "OpenCPN Config") return;
  if (auto version = chart_reload::ParseOpenCpnVersion(
          message_body.ToStdString(wxConvUTF8))) {
    m_ocpn_version = version;
  }
}

void ChartReloadPi::OnTick(wxTimerEvent&) {
  Millis now = Now();
  WatchFrameTimer(now);
  HandleRequests(now);
  if (now - m_last_cleanup > kCleanupEveryMs) {
    m_folder->RemoveOldFiles(kMaxResultAge);
    m_last_cleanup = now;
  }
}

void ChartReloadPi::HandleRequests(Millis now) {
  std::vector<chart_reload::fs::path> requests = m_folder->Pending();
  wxDialog* options = GetActiveOptionsDialog();
  bool settings_open = options && options->IsShown();
  Action action = m_scheduler.Next(now, !requests.empty(), settings_open);
  if (action == Action::kWaitForSettings) {
    if (!m_waiting_logged) {
      Log("chart reload requested; waiting for the settings dialog to close");
      m_waiting_logged = true;
    }
    return;
  }
  m_waiting_logged = false;
  if (action == Action::kNothing) return;

  std::string result = "status=queued\n";
  if (action == Action::kStart) {
    result = "status=started\n";
    if (!StartUpdate(now)) {
      m_scheduler.Refused();
      result =
          "status=failed\nmessage=OpenCPN refused the chart database update\n";
    }
  }
  if (!requests.empty() && !m_folder->Answer(requests, result)) {
    // The requests are gone anyway, or every tick would start another
    // update; a request removed without a result tells clients (PROTOCOL.md).
    Log("cannot write results in " + FromPath(m_folder->requests_dir()));
  }
}

bool ChartReloadPi::StartUpdate(Millis now) {
  wxArrayString dirs = GetChartDBDirArrayString();
  Log(wxString::Format("updating the chart database (%d chart folders)",
                       static_cast<int>(dirs.size())));
  // Watch even if OpenCPN refuses: it stops its timers before it decides.
  m_watch.UpdateStarted(now);
  // Every folder must be passed: the list replaces OpenCPN's chart folders.
  if (UpdateChartDBInplace(dirs, false, false)) return true;
  Log("OpenCPN refused the chart database update");
  return false;
}

// OpenCPN 5.14 stops the frame's 1 Hz and 10 Hz timers when a plugin calls
// UpdateChartDBInplace() and never starts them again (OpenCPN issue #5518):
// own ship, AIS, tracks and anchor watch freeze. The 1 Hz timer's handler
// restarts both timers each time it runs, so when position fixes stop after
// an update, run that handler once by sending it a timer event.
void ChartReloadPi::WatchFrameTimer(Millis now) {
  chart_reload::TimerCheck check = m_watch.Next(now);
  switch (check.state) {
    case TimerState::kNotWatching:
    case TimerState::kRunning:
      return;
    case TimerState::kRunningAgain:
      Log(wxString::Format(
          "OpenCPN's main timer is running again (%d restart%s)",
          check.restarts, check.restarts == 1 ? "" : "s"));
      return;
    case TimerState::kStopped:
      break;
  }
  if (!m_ocpn_version || !chart_reload::CanRestartFrameTimer(*m_ocpn_version)) {
    if (!m_untested_logged) {
      wxString version =
          m_ocpn_version
              ? wxString::Format("this is %d.%d", m_ocpn_version->major,
                                 m_ocpn_version->minor)
              : wxString("this version is unknown");
      Log("OpenCPN's main timer seems stopped, but restarting it is only "
          "tested on OpenCPN 5.8 to 5.14 (" +
          version + ")");
      m_untested_logged = true;
    }
    return;
  }
  bool first = check.restarts == 0;
  if (first) Log("OpenCPN's main timer stopped; restarting it");
  RestartFrameTimer(first);
  m_watch.Restarted(now);
}

void ChartReloadPi::RestartFrameTimer(bool log) {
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
  if (log) {
    Log(
        wxString::Format("sent the timer event to %s: handled=%d, ran the "
                         "timer handler=%d",
                         frame->GetClassInfo()->GetClassName(), handled,
                         m_fixes_while_restarting > 0));
  }
}
