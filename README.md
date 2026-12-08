# chart_reload_pi

<img src="src/icon.svg" width="64" height="64" alt="">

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
  when the 5 minutes have passed. If OpenCPN refuses that update (5.14 never
  does), it is tried again 5 minutes later.
- While the OpenCPN settings dialog is open, requests wait until it closes.
- Messages go to OpenCPN's log (`opencpn.log`), prefixed `chart_reload_pi:`.

## Build

Each platform has a script that sets up wxWidgets and then runs
`scripts/build.sh`, which builds with warnings as errors, runs the tests,
and checks the plugin with `scripts/check-plugin.sh` (it exports what
OpenCPN looks for, and on macOS it holds both architectures, loads
wxWidgets from OpenCPN.app and is signed). The scripts run from any
folder. Each builds in `build-<platform>` and keeps what it downloads in
`deps/<platform>`, both in the repository, and everything it downloads is
pinned to a SHA-256.

macOS (arm64 and x86_64, macOS 11 or later):

```bash
scripts/build-macos.sh
```

It downloads OpenCPN's macOS dependency bundle (the wxWidgets build that
OpenCPN.app ships) into `deps/macos` the first time, and builds
`build-macos/libchart_reload_pi.dylib` against it, pointing it at the wxWidgets
libraries inside OpenCPN.app.

Linux, with wxWidgets 3.2 development files installed (`libwxgtk3.2-dev` on
Debian):

```bash
scripts/build.sh build-linux
```

It builds a Release; set `BUILD_TYPE` (for example `BUILD_TYPE=Debug`) for
another type.

`scripts/build-debian.sh` does the same in a fresh Debian container, and
`scripts/build-flatpak.sh 25.08` builds for the Flathub OpenCPN on runtime
25.08 inside the Flatpak SDK (needs `flatpak`).

Windows, in Git Bash with Visual Studio:

| OpenCPN | Target | wxWidgets |
|---|---|---|
| 5.14 and earlier (32-bit) | `msvc-wx32` | [3.2.9](https://github.com/wxWidgets/wxWidgets/releases/tag/v3.2.9) `vc14x` |
| 5.15 and later (64-bit) | `msvc-64` | [3.3.4](https://github.com/wxWidgets/wxWidgets/releases/tag/v3.3.4) `vc14x_x64` |

```bash
scripts/build-windows.sh msvc-wx32
```

It downloads wxWidgets and OpenCPN's import library `opencpn.lib` (from
[OpenCPN/opencpn-libs](https://github.com/OpenCPN/opencpn-libs)) into
`deps/<target>` and builds `build-<target>/Release/chart_reload_pi.dll`.

The tests (`chart_reload_test`) cover the plugin's logic and its side of
[the protocol](PROTOCOL.md). They need neither wxWidgets nor OpenCPN, and
`scripts/test-core.sh` builds just them, with AddressSanitizer and
UndefinedBehaviorSanitizer:

```bash
scripts/test-core.sh
```

## Platforms

CI builds, tests and packages the plugin for these OpenCPN plugin catalog
targets, and checks formatting (`clang-format`), the scripts (`shellcheck`)
and every package's metadata against the catalog's schema:

| Catalog target | Versions | Notes |
|---|---|---|
| `darwin-wx32` | 11 | One file for arm64 and x86_64; macOS 11 or later |
| `debian-x86_64` | 12, 13, 14 | Ubuntu 23.04 to 24.04 use the Debian 12 package, Ubuntu 26.04 (OpenCPN 5.15) the Debian 13 one |
| `debian-arm64` | 12, 13, 14 | Includes 64-bit Raspberry Pi OS |
| `debian-armhf` | 12, 13, 14 | 32-bit Raspberry Pi OS |
| `flatpak-x86_64`, `flatpak-aarch64` | 24.08, 25.08 | Flathub's OpenCPN 5.12 and 5.14; no OpenCPN Flatpak uses 26.08 yet |
| `msvc-wx32` | 10 | 32-bit Windows OpenCPN, 5.14 and earlier |
| `msvc-64` | 10 | 64-bit Windows OpenCPN, 5.15 and later |

OpenCPN only offers a Linux package built for its own Debian release or
Flatpak runtime, so each one is built separately, in a container for that
release. The armhf packages build on GitHub's arm64 runners: natively on
machines that run 32-bit ARM code, under QEMU on those that don't.

There is no Android package, on purpose. The plugin exists for programs
outside OpenCPN, and on Android no other app can write into OpenCPN's
private data folder, so no request could ever reach it. Its frame timer
workaround is also written for the desktop OpenCPN window.

## Releases

Pushing a tag `v<version>`, matching the version in `CMakeLists.txt`, makes
CI publish every package as a GitHub pre-release: for each target a
`chart_reload_pi-<version>_<target>-<target version>-<arch>.tar.gz` and the
matching `.xml` catalog metadata, with the tarball's address and checksum
(`scripts/package.sh` makes them, and `scripts/check-packages.sh` checks
them against the catalog's schema before anything is published; it works on
a downloaded release too; the release job checks again what it publishes).
On a tag that does not match the version, the lint job fails within
seconds, so nothing is published, although the builds still run to the
end. A pull request against the
[OpenCPN plugin catalog](https://github.com/OpenCPN/plugins) adds the `.xml`
files to its `metadata` folder.

Every CI run, for pull requests and for `main`, also has all the packages
in one artifact, `chart_reload_pi-packages`, on the run's *Summary* page.

## Install

From a release, download the `.tar.gz` for your platform and install it with
*Options → Plugins → Import plugin…* in OpenCPN, then enable **Chart Reload**.

Or quit OpenCPN, copy the built library into its user plugin folder, start
OpenCPN and enable **Chart Reload** under *Options → Plugins*. (On macOS,
overwriting the library of a running OpenCPN gets OpenCPN killed for an
invalid code signature.)

| Platform | Folder |
|---|---|
| macOS | `~/Library/Application Support/OpenCPN/Contents/PlugIns/` |
| Linux | `~/.local/lib/opencpn/` |

## License

GPL-2.0-or-later, like OpenCPN. `api/ocpn_plugin.h` is OpenCPN's plugin API
header for API 1.18, `api-18/ocpn_plugin.h` from
[OpenCPN/opencpn-libs](https://github.com/OpenCPN/opencpn-libs), the header
that goes with the Windows `opencpn.lib` there.
