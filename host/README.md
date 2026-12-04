# Tree Fiddy Config Tool

`treefiddy-config` configures a Tree Fiddy mouse over Bluetooth from macOS, Linux or Windows: it lists and changes the mouse's settings and updates its firmware. It is a single file with nothing to install. The procedures are in [Update over Bluetooth](../README.md#update-over-bluetooth) and [Change settings over Bluetooth](../README.md#change-settings-over-bluetooth).

## Build

Needs Go 1.25 or later. To build locally run, from the repository root:

```sh
cd host && go build -o build/treefiddy-config .
```

Without `-o`, Go names the binary `host`. On macOS the build also needs the Xcode command-line tools: the tool uses CoreBluetooth through cgo, so the macOS binary can only be built on a Mac.

Note that Linux and Windows binaries can be cross-compiled from any OS with `CGO_ENABLED=0`, for example:

```sh
CGO_ENABLED=0 GOOS=windows GOARCH=amd64 go build -o build/treefiddy-config.exe .
```

`scripts/build-tools.sh` builds all platforms this way into `host/build/`, plus a universal macOS binary when run on a Mac.

## Use

```sh
treefiddy-config -list                    # the settings: value, default, range, description
treefiddy-config -get [name ...]          # settings as name=value lines (all without names)
treefiddy-config -set invert_x=on ...     # change settings (saved on the mouse); "defaults" resets all
treefiddy-config -info                    # firmware version
treefiddy-config -set-password            # set the mouse's password, or change it
treefiddy-config -remove-password         # remove it
treefiddy-config -update firmware.bin     # update the paired, connected mouse
treefiddy-config -recover firmware.bin    # the mouse is already in update mode
```

`firmware.bin` is the `firmware/m240/build/treefiddy-<version>.bin` that `scripts/build.sh --release` produces, or a release's `treefiddy-<version>-ble-update.bin`; releases also have the tool built for each platform. With a password set on the mouse, `-set`, `-update` and the password options ask for it (from the terminal, or one line per password from standard input). `-h` lists all options; `TFC_DEBUG=1` prints every Bluetooth scan result.
