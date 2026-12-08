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

#include <wx/timer.h>
#include <wx/wx.h>

#include <cstdint>  // ocpn_plugin.h uses uint8_t without including it
#include <memory>
#include <optional>

#include "ocpn_plugin.h"
#include "reload_logic.h"
#include "request_folder.h"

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
  void HandleRequests(chart_reload::Millis now);
  // Starts an update; false if OpenCPN refused.
  bool StartUpdate(chart_reload::Millis now);
  void WatchFrameTimer(chart_reload::Millis now);
  void RestartFrameTimer(bool log);

  std::unique_ptr<chart_reload::RequestFolder> m_folder;
  wxTimer m_tick;
  wxBitmap m_bitmap;

  chart_reload::Scheduler m_scheduler;
  chart_reload::FrameTimerWatch m_watch;
  chart_reload::Millis m_last_cleanup = 0;

  // From the "OpenCPN Config" message.
  std::optional<chart_reload::OpenCpnVersion> m_ocpn_version;

  bool m_restarting = false;         // inside RestartFrameTimer()
  int m_fixes_while_restarting = 0;  // fixes sent during RestartFrameTimer()
  bool m_fix_logged = false;         // logged the first position fix
  bool m_waiting_logged = false;     // logged that the settings dialog is open
  bool m_untested_logged = false;    // logged an untested OpenCPN version
};

#endif
