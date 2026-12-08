# Chart reload protocol, version 1

A program that changes chart files (a downloader such as
[enc-sync](https://github.com/hoffmang9/enc-sync), a sync script, anything)
asks a running OpenCPN to load them by dropping a request file into a folder.
The chart_reload_pi plugin, running inside OpenCPN, picks the request up,
starts an in-place chart database update ("Scan Charts and Update Database"),
and writes back a result.

Everything happens in one folder on the local disk, never in the chart
folders: those are often synced (iCloud Drive and the like), and a request
there could reach another computer's OpenCPN.

## The folder

`<OpenCPN data folder>/chart_reload/`, where the OpenCPN data folder is the
one holding `opencpn.ini`:

| Platform | OpenCPN data folder |
|---|---|
| macOS | `~/Library/Preferences/opencpn` |
| Linux | `~/.opencpn` |
| Linux, Flatpak | `~/.var/app/org.opencpn.OpenCPN/config/opencpn` |
| Windows | `C:\ProgramData\opencpn` |

OpenCPN started with `--configdir` or in portable mode uses another folder;
clients should let the user set it.

## Is the plugin running?

While it runs, the plugin keeps `chart_reload/alive`, a text file of
`key=value` lines:

```
pid=12345
protocol=1
version=0.1.0
```

`pid` is OpenCPN's process ID. The plugin writes the file when OpenCPN loads
it and deletes it when OpenCPN unloads it, but a crash leaves it behind, so a
client must check that `pid` is a running OpenCPN before relying on it.
Ignore the file if `protocol` is not a version you know.

## Requests

To ask for a reload, create a file named `<id>.request` in
`chart_reload/requests/`, where `<id>` is unique (for example the time in
milliseconds and your process ID: `1765152000123-4242`). Its content is
ignored; a line saying who asked helps when reading the folder by hand.
Create it under another name first (for example `<id>.request.tmp`) and
rename it into place, so the plugin never reads a half-written file.

The plugin checks the folder every second or two. Requests that arrive
together are answered by one update.

## Results

For each request it handles, the plugin writes `<id>.result` (written under
another name and renamed into place) and then deletes `<id>.request`. The
result is `key=value` lines; `status` is always present:

| status | Meaning |
|---|---|
| `started` | OpenCPN started updating its chart database. The update runs in the background; charts appear when it finishes. |
| `queued` | An update started in the last few minutes may not have seen these changes, so another one will start when that window has passed. No further answer comes; if OpenCPN refuses that update, the plugin tries again after another window. |
| `failed` | OpenCPN refused the update. `message` says why. (OpenCPN 5.14 never refuses.) |

A request stays in place, unanswered, while the update cannot start, for
example while the OpenCPN settings dialog is open. It is answered when the
update starts. A client that stops waiting may leave the request there: it
still causes an update later. The client deletes the result after reading it;
the plugin deletes results older than a day.

If the plugin cannot write a result (a full disk, say), it deletes the
request all the same, since a request left in place would start another
update, and logs why in OpenCPN's log. Because a result is always in place
before its request is deleted, a request that is gone with no result means
no answer is coming: treat it as failed rather than wait.

## Example

```sh
dir=~/Library/Preferences/opencpn/chart_reload
id=$(date +%s)-$$
echo "from=my-script" > "$dir/requests/$id.request.tmp"
mv "$dir/requests/$id.request.tmp" "$dir/requests/$id.request"
while [ ! -e "$dir/requests/$id.result" ] && [ -e "$dir/requests/$id.request" ]
do sleep 1; done
if [ -e "$dir/requests/$id.result" ]; then
  cat "$dir/requests/$id.result" && rm "$dir/requests/$id.result"
else
  echo "status=failed (the plugin could not answer; see opencpn.log)"
fi
```
