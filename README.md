# Avaota A1 Monitor

A one-second system dashboard for the Avaota A1 onboard 240 × 135 SPI screen.
The service runs under an unprivileged systemd account and needs only libc at runtime.

![Dashboard with example data](docs/dashboard.png)

- The top row shows the IPv4 address of the default interface and local time.
- The CPU graph covers 50 seconds. Its vertical range follows the recent peak.
  Temperature is the higher reading from the two CPU clusters.
- RAM uses MemAvailable. Disk shows occupied blocks on the root filesystem.
- The arrows show receive and transmit rates in decimal bytes per second.
- The LT6911C dot is green while streaming, amber when locked and idle, and red
  when the signal is missing. Without the vendor signal_debug attribute,
  the dashboard shows system uptime instead.

## Install on the board

The kernel must expose the onboard panel through fb_avaota_st7789v3.
Installing the package starts the service and enables it at boot.

```sh
sudo apt install ./avaota-a1-monitor_1.0.0_arm64.deb
sudo avaota-a1-monitor --check
systemctl status avaota-a1-monitor
```

The read-only check verifies the SPI driver, the `avaota,a1-tft114` device
tree identity, device number and RGB565 layout. The framebuffer index may vary.
The service retries every five seconds if the panel is unavailable. It never
sets display modes, opens DRM or capture devices, or changes VT bindings.

Stop the service with `sudo systemctl stop avaota-a1-monitor` before using the
panel for another application. It restores the saved screen if its last frame
is still present. Start it again with `sudo systemctl start avaota-a1-monitor`.

## Build the ARM64 package

On Debian or Ubuntu, install the following build dependencies. The cross
compiler and ARM64 development headers are only needed on a non-ARM64 host.

```sh
sudo apt install build-essential debhelper python3-pil fonts-dejavu-core
sudo apt install gcc-aarch64-linux-gnu libc6-dev-arm64-cross
make check
make deb
(cd dist && sha256sum -c SHA256SUMS)
```

The package and checksums are in `dist/`. The build rasterizes DejaVu Sans
Bold on the build machine. The font notice is in `debian/copyright`.

## Tested hardware

Avaota A1 (T527), Armbian Debian 13, vendor Linux 6.6.98, ST7789V3 SPI
panel and LT6911C HDMI input. Verified framebuffer readback, SPI transfers,
service stop and start, and One-KVM coexistence. External HDMI and DP displays
were unavailable during testing.
