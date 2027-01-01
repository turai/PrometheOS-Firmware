# Building PrometheOS on Linux

```sh
cmake -B out/build
cmake --build out/build --parallel 4
```

The files are then in `out/build/dist/`: `prometheos-*.xbe`, the flash images `prometheos-*.bin` and, for Modxo, `.uf2` files for each board.
No Windows, XDK or existing PrometheOS image is needed. The first run fetches RXDK, oxos and the Modxo firmware.

You need CMake 3.24, make, gcc, Python 3, git, curl, jq, unzip, Rust (cargo), the .NET 8 runtime, and LLVM 21 with clang and lld.

With Nix, `shell.nix` has all the tools: run `nix-shell` first.

XPP wireless adapters only work in builds made with `PrometheOSXbe/PrometheOSXbe/xppSecrets.h`. README.md says how to make it.

The Modxo firmware for the Pico W (`official_picow`, with Bluetooth pads) comes from [cerbios-whiplash](https://github.com/turai/cerbios-whiplash) and is built with Nix. Without Nix that image is left out.
Its `.uf2` has everything, the radio firmware included. The `.bin` leaves the radio firmware out, so install the `.uf2` first.

A `.uf2` writes all of the first 1 MB, empty parts included, so nothing of what was on the board before is left in between. That also clears PrometheOS's settings and its list of BIOS banks: install your BIOS again afterwards.

## Options

Give them to the first command, for example `cmake -B out/build -DPROMETHEOS_TARGETS="Modxo;Tools;Xenium"`.

| Option | Default | |
| --- | --- | --- |
| `PROMETHEOS_TARGETS` | `Modxo;Tools` | `all`, or any of Modxo, Tools, Aladdin1mb, Aladdin2mb, Xenium, Xecuter, Xchanger, Smartxx, SmartxxOpx, Dummy (an image for xemu) |
| `PROMETHEOS_MODXO_BOARDS` | `all` | `all`, `none`, or any of official_pico, official_pico2, official_picow, rp2040_zero_tiny, yd_rp2040, xiao_rp2040 |
| `PROMETHEOS_MODXO_FIRMWARE` | | a Modxo firmware `.bin` of your own; makes `prometheos-modxo-custom` |
| `PROMETHEOS_MODXO_CHIP` | `rp2040` | that firmware's chip: `rp2040` or `rp2350` |
| `PROMETHEOS_SPLASH` | `oxos/splash.svg` | the boot splash |
| `PROMETHEOS_SERIAL` | `OFF` | the kernel logs to the debug serial port |
| `WHIPLASH_SOURCE` | | a cerbios-whiplash checkout for the `official_picow` firmware, instead of its main branch |
| `OXOS_LLVM` | | the `bin` folder of LLVM 21, if it is not on the PATH |
| `OXOS_SOURCE` | | an oxos checkout to use, with `oxos/title-in-flash.patch` applied |
| `RXDK_ROOT` | `out/rxdk` | an RXDK installation to use (SDK 1.3.21 or later) |

## How an image is made

- RXDK compiles the XBE. The same XBE can also be started from a hard disk.
- oxos, an open-source kernel, is the boot bank. `oxos/title-in-flash.patch` lets it start an XBE from the modchip's flash.
- The web pages in `PrometheOSUtility/PrometheOSWeb/wwwroot` are minified and built into the XBE. Edit them there; nothing else needs updating.
- `packer/` compresses the XBE and puts it together with the boot bank. `prom-pack layouts` lists where the parts go for each modchip.
