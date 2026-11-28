# Tree Fiddy Update Tool

`treefiddy-update` updates a Tree Fiddy mouse over Bluetooth from macOS, Linux or Windows, and changes its settings. It is a single file with nothing to install. The whole procedure is in [Update over Bluetooth](../README.md#update-over-bluetooth).

## Build

Needs Go 1.25 or later. To build locally run, from the repository root:

```sh
cd host && go build -o build/treefiddy-update .
```

Without `-o`, Go names the binary `host`. On macOS the build also needs the Xcode command-line tools: the tool uses CoreBluetooth through cgo, so the macOS binary can only be built on a Mac.

Note that Linux and Windows binaries can be cross-compiled from any OS with `CGO_ENABLED=0`, for example:

```sh
CGO_ENABLED=0 GOOS=windows GOARCH=amd64 go build -o build/treefiddy-update.exe .
```

`scripts/build-tools.sh` builds all platforms this way into `host/build/`, plus a universal macOS binary when run on a Mac.

## Use

```sh
treefiddy-update firmware.bin           # update the paired, connected mouse
treefiddy-update -info                  # show its firmware version
treefiddy-update -recover firmware.bin  # the mouse is already in update mode
treefiddy-update -config                # list the mouse's settings
treefiddy-update -config invert_x=on    # change settings (saved on the mouse); "defaults" resets all
```

`firmware.bin` is the `firmware/m240/build/treefiddy-<version>.bin` that `scripts/build.sh --release` produces. `-h` lists all options; `TFU_DEBUG=1` prints every Bluetooth scan result.
