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
#ifndef CHART_RELOAD_PI_H
#define CHART_RELOAD_PI_H

#include <wx/wx.h>
#include <wx/timer.h>

#include "ocpn_plugin.h"

/**
 * Answers chart reload requests (see PROTOCOL.md) by starting an in-place
 * chart database update, and works around an OpenCPN bug that stops the
 * main 1 Hz and 10 Hz timers after such an update.
 */
class ChartReloadPi : public opencpn_plugin_118, public wxEvtHandler {
public:
  explicit ChartReloadPi(void* ppimgr);
  ~ChartReloadPi() override;

  int Init() override;
  bool DeInit() override;

  int GetAPIVersionMajor() override;
  int GetAPIVersionMinor() override;
  int GetPlugInVersionMajor() override;
  int GetPlugInVersionMinor() override;
  int GetPlugInVersionPatch() override;
  int GetPlugInVersionPost() override;
  const char* GetPlugInVersionPre() override;
  const char* GetPlugInVersionBuild() override;
  wxBitmap* GetPlugInBitmap() override;
  wxString GetCommonName() override;
  wxString GetShortDescription() override;
  wxString GetLongDescription() override;

  void SetPositionFixEx(PlugIn_Position_Fix_Ex& pfix) override;
  void SetPluginMessage(wxString& message_id, wxString& message_body) override;

private:
  void OnTick(wxTimerEvent& event);
  void HandleRequests(wxLongLong now);
  void StartUpdate(wxLongLong now);
  void WatchFrameTimer(wxLongLong now);
  bool CanRestartFrameTimer() const;
  void RestartFrameTimer();
  void WriteAlive();
  void RemoveAlive();
  void RemoveOldFiles(wxLongLong now);
  wxArrayString PendingRequests() const;
  void Answer(const wxArrayString& requests, const wxString& result);

  wxString m_dir;           // <OpenCPN data dir>/chart_reload
  wxString m_requests_dir;  // m_dir/requests
  wxTimer m_tick;
  wxBitmap m_bitmap;

  int m_ocpn_major = 0;  // OpenCPN version, from the "OpenCPN Config" message
  int m_ocpn_minor = 0;

  wxLongLong m_last_fix = 0;        // last position fix OpenCPN sent us
  wxLongLong m_last_restart = 0;    // last RestartFrameTimer()
  wxLongLong m_update_started = 0;  // last update we started, 0 if none
  wxLongLong m_watch_until = 0;     // watch the frame timer until then
  wxLongLong m_last_cleanup = 0;
  bool m_rerun = false;             // queued requests need another update
  int m_restarts = 0;               // frame timer restarts since the update
  bool m_restarting = false;        // inside RestartFrameTimer()
  int m_fixes_while_restarting = 0; // fixes sent during RestartFrameTimer()
  bool m_fix_logged = false;        // logged the first position fix
  bool m_waiting_logged = false;    // logged that the settings dialog is open
  bool m_untested_logged = false;   // logged an untested OpenCPN version
};

#endif
