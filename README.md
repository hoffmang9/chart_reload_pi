# chart_reload_pi

An OpenCPN plugin that lets a program running outside OpenCPN make it load
charts that program changed, without restarting OpenCPN.

A chart downloader such as [enc-sync](https://github.com/hoffmang9/enc-sync)
runs on a schedule, writes new chart cells into OpenCPN's chart folders, and
then drops a request file into `chart_reload/requests/` in OpenCPN's data
folder. The plugin notices the request within a second or two and starts an
in-place chart database update, the same as *Scan Charts and Update Database*
in the chart settings. Any other program can do the same; the file protocol
is in [PROTOCOL.md](PROTOCOL.md).

## Why a plugin

Released OpenCPN versions (5.14 and earlier) offer no way for another program
to start a chart database update, so downloaders restart OpenCPN instead. A
plugin can start one through OpenCPN's plugin API (`UpdateChartDBInplace()`),
but in OpenCPN 5.14 that call stops OpenCPN's main 1 Hz and 10 Hz timers
and nothing starts them again
([OpenCPN#5518](https://github.com/OpenCPN/OpenCPN/issues/5518)): own ship,
AIS targets, tracks and anchor watch freeze until OpenCPN restarts.

So after starting an update the plugin watches for the position fix OpenCPN
sends plugins on every tick of the 1 Hz timer. If the fixes stop for 3
seconds, it sends that timer's event to OpenCPN's main window once. The
handler runs a normal tick and starts both timers again, so own ship freezes
for about 3 seconds. This uses the timer's internal ID, which is the same in
every release from 5.8 to 5.14, so the plugin only does it on those versions.
On an OpenCPN where the timers keep running (5.12 and earlier, and any version
with the bug fixed), it never does anything.

The plugin's other chart API calls are not an alternative on 5.14:
`ForceChartDBUpdate()` does nothing unless the settings dialog is open, and
`AddChartToDBInPlace()` / `RemoveChartFromDBInPlace()` start a background
update and then delete the chart database it works on.

## Behaviour

- Requests that arrive together are answered by one update.
- An update re-reads every chart in OpenCPN's chart folders. A request within
  5 minutes of the last update is answered `queued`, and one more update runs
  when the 5 minutes have passed.
- While the OpenCPN settings dialog is open, requests wait until it closes.
- Messages go to OpenCPN's log (`opencpn.log`), prefixed `chart_reload_pi:`.

## Build

macOS (arm64 and x86_64, macOS 11 or later):

```bash
scripts/build-macos.sh
```

It downloads OpenCPN's macOS dependency bundle (the wxWidgets build that
OpenCPN.app ships) into `build/deps` the first time, and builds
`build/libchart_reload_pi.dylib` against it, pointing it at the wxWidgets
libraries inside OpenCPN.app.

Linux, with wxWidgets 3.2 development files installed (`libwxgtk3.2-dev` on
Debian):

```bash
cmake -S . -B build && cmake --build build
```

Windows (32-bit, like OpenCPN for Windows), with Visual Studio, the
[wxWidgets 3.2.9](https://github.com/wxWidgets/wxWidgets/releases/tag/v3.2.9)
headers and `vc14x_Dev` libraries unpacked in `wx`, and
`api-18/msvc-wx32/opencpn.lib` from
[OpenCPN/opencpn-libs](https://github.com/OpenCPN/opencpn-libs):

```bash
cmake -S . -B build -A Win32 -DwxWidgets_ROOT_DIR=wx -DwxWidgets_LIB_DIR=wx/lib/vc14x_dll -DOPENCPN_LIB=opencpn.lib
```

```bash
cmake --build build --config Release
```

Each build also makes `chart_reload_test`, which tests the plugin's logic and
its side of [the protocol](PROTOCOL.md) without OpenCPN:

```bash
ctest --test-dir build --output-on-failure
```

CI builds and tests the plugin for the OpenCPN plugin catalog's macOS
(universal), Debian 12 and 13 (x86_64 and arm64) and Windows (32-bit)
targets, and checks formatting (`clang-format`) and the scripts
(`shellcheck`). The armhf, Flatpak and Android targets are not built yet.

## Install

Until there are release packages for OpenCPN's plugin manager, copy the
library into OpenCPN's user plugin folder, then restart OpenCPN and enable
**Chart Reload** under *Options → Plugins*:

| Platform | Folder |
|---|---|
| macOS | `~/Library/Application Support/OpenCPN/Contents/PlugIns/` |
| Linux | `~/.local/lib/opencpn/` |

## License

GPL-2.0-or-later, like OpenCPN. `api/ocpn_plugin.h` is OpenCPN's plugin API
header for API 1.18, `api-18/ocpn_plugin.h` from
[OpenCPN/opencpn-libs](https://github.com/OpenCPN/opencpn-libs), the header
that goes with the Windows `opencpn.lib` there.
