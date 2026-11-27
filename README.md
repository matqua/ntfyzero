# ntfyzero

An unofficial [ntfy](https://ntfy.sh) notification client for the M5Stack CardputerZero.

ntfyzero subscribes to topics on one or more ntfy servers, shows incoming messages on the
320×170 screen, and alerts with sound, an on-screen banner and an optional screen flash. Alert
behaviour has global defaults and per-topic overrides.

![Topics](screenshot/topics.png) ![Message](screenshot/message.png)
![Link QR code](screenshot/link.png) ![Topic alert settings](screenshot/alerts.png)

Version 0.1.0, tested on a CardputerZero (Debian 13 image). ntfyzero is not affiliated with the
ntfy project.

## Features

- Subscribe to topics on any ntfy server, including several servers at once.
- Username/password or access-token authentication per server, and an option to skip TLS
  verification for self-hosted servers.
- Live delivery over a streaming connection with automatic reconnect and catch-up.
- Per-topic message lists and an all-topics inbox, with unread counts.
- Message detail with title, body, priority, tags, click URL, actions and attachments.
- `http` actions run from the device; `view` actions and click URLs are shown as text and as a
  QR code, because the device has no browser.
- Image attachments (PNG/JPEG) can be downloaded and previewed under a size limit.
- Publish a message to a subscribed topic with title, priority and tags.
- Global and per-topic alert settings: minimum priority, mute, sound and tone, volume, popup,
  screen flash, repeat until acknowledged, quiet hours and urgent bypass.

Not supported: UnifiedPush, Firebase, ntfy account management, email or phone-call publishing,
message templates and Markdown rendering (Markdown is shown as plain text).

## Keys

| Key | Action |
| --- | --- |
| `4`–`8` | The five actions shown in the bottom bar |
| `ESC` | Back; on the home screen, hold to quit |
| Arrows, or `F`/`Z`/`X`/`C` when no text field is focused | Up/left/down/right |
| `Enter` | Open or confirm |
| `fn`+`H` | Show or hide help for the current screen |
| `fn`+`J` | Screenshot |
| `sym` then a key | The symbol printed on that key, in text fields |

Messages and alerts arrive only while ntfyzero is open. The launcher stops the app when you go
HOME; on the next start it fetches what arrived in the meantime from the server's cache.

## Data and privacy

ntfyzero stores its files in the standard per-user locations:

| Path | Contents |
| --- | --- |
| `$XDG_CONFIG_HOME/ntfyzero/` (default `~/.config/ntfyzero/`) | `settings.json`, `servers.json`, `subscriptions.json` |
| `$XDG_DATA_HOME/ntfyzero/` (default `~/.local/share/ntfyzero/`) | Message history and downloaded attachments |

Changes are saved every five minutes and whenever the app exits, including when you go HOME, to
keep SD card writes low. A sudden power loss can lose up to five minutes of read status and edits.

Files are written with mode `0600`. **Server passwords and access tokens are stored in plain
text** in `servers.json`, as the reference ntfy Android client does. Use an access token with
the narrowest permissions you can, and do not reuse an important password.

## Building

The project uses CMake presets. Desktop builds run an SDL simulator of the device; device builds
cross-compile for the CardputerZero and produce a Debian package.

### NixOS

All commands run inside `nix-shell` (see `shell.nix`):

```sh
nix-shell --run sim                                           # build and run the simulator
nix-shell --run 'cmake --workflow --preset cp0-cross-package' # device .deb in dist/
```

`sim` exists because the `linux-x86-64` preset hardcodes `/usr/bin/gcc`. To build the simulator
without running it:

```sh
nix-shell --run 'cmake --preset linux-x86-64 -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ && cmake --build --preset linux-x86-64-dbg'
```

Unit tests for the protocol and alert logic run on the desktop build:

```sh
nix-shell --run 'ctest --test-dir build/linux-x86-64 -C Debug --output-on-failure'
```

### Network test tool

The build also produces `ntfyzero-cli`, a small tool for exercising the network layer. It is not
installed by the package.

```sh
B=build/linux-x86-64/Debug
$B/ntfyzero-cli subscribe mytopic                    # print parsed events until Ctrl-C
$B/ntfyzero-cli publish --title Hi --priority 4 mytopic "hello"
$B/ntfyzero-cli poll --since all mytopic
$B/ntfyzero-cli auth --token tk_... --server https://ntfy.example.com mytopic
$B/ntfyzero-cli selftest                             # live checks against ntfy.sh on a random topic
```

### Other Linux distributions

Install CMake 3.31 or newer, Ninja, a C++17 compiler, and the development packages for SDL2,
FreeType, fmt, libpng, libjpeg, zlib and libcurl. Then:

```sh
cmake --preset linux-x86-64
cmake --build --preset linux-x86-64-dbg
./build/linux-x86-64/Debug/ntfyzero
```

For the device package, install an `aarch64-linux-gnu` cross toolchain and run:

```sh
cmake --workflow --preset cp0-cross-package
```

The first cross build downloads the CardputerZero BSP sysroot into `.cache/`. The package is
written to `dist/ntfyzero_<version>_rev1_arm64.deb`.

## Installing on the device

Copy the package to the device and install it:

```sh
REMOTE_USER=<user> REMOTE_HOST=<device-ip> ./deploy.sh
# then, on the device:
sudo apt install ./ntfyzero_<version>_rev1_arm64.deb
```

The package installs the launcher entry and icons under `/usr/share/APPLaunch/`, the binary at
`/usr/bin/ntfyzero`, and assets under `/usr/share/ntfyzero/`. It does not install a system
service.

## Source layout

```text
src/core/        protocol types, JSON parsing, alert rules and stores (no LVGL, no curl)
src/net/         libcurl: streaming subscriber, poll, publish, auth check, downloads
src/platform/    audio, backlight, keyboard input and device status
src/model/       application state
src/viewmodel/   LVGL subjects and UI actions
src/view/        screens and widgets
src/app/         application lifecycle, screen routing and assets
third_party/     vendored single-header libraries
tests/           unit tests for src/core
```

The UI follows the CardputerZero Template's MVVM structure: input → view-model action → model
update → LVGL subject → bound widgets. Network threads never touch LVGL; they post events to a
queue that the UI thread drains.

## Third-party components

| Component | License | Use |
| --- | --- | --- |
| [CardputerZero Template](https://github.com/CardputerZero/Template) | MIT | Project scaffold, UI framework code |
| [LVGL](https://lvgl.io) 9.5 | MIT | UI toolkit (fetched at build time) |
| [fmt](https://fmt.dev) | MIT | Logging (system or fetched) |
| [libcurl](https://curl.se) | curl | HTTP and TLS (system library) |
| [libpng](http://www.libpng.org/pub/png/libpng.html) and [libjpeg-turbo](https://libjpeg-turbo.org) | libpng; IJG/BSD | Attachment previews (system libraries, also used by LVGL) |
| [nlohmann/json](https://github.com/nlohmann/json) 3.12.0 | MIT (`third_party/nlohmann/LICENSE.MIT`) | JSON parsing, vendored single header |
| [miniaudio](https://miniaud.io) 0.11.22 | Public domain or MIT-0 (`third_party/miniaudio/LICENSE`) | Alert sound playback, vendored single header |
| [Phosphor Icons](https://phosphoricons.com) font in `assets/fonts/` | MIT (`assets/fonts/LICENSE.txt`) | UI icons and the app icon |

## License

MIT. See `LICENSE`.
