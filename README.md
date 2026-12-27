# Avaota A1 Monitor

A 1 Hz dashboard for the Avaota A1 onboard 240 × 135 SPI panel. Shows CPU,
temperature, memory, disk, network and optional LT6911C input status.
HDMI and DP outputs stay untouched.

![Dashboard](docs/dashboard.png)

## Install

Download the ARM64 package from [Releases](https://github.com/AvaotaSBC/avaota-a1-monitor/releases/latest).
The service starts automatically and requires the `fb_avaota_st7789v3` driver.

```sh
sudo apt install ./avaota-a1-monitor_*_arm64.deb
```

## Build and release

```sh
sudo apt install build-essential debhelper python3-pil fonts-dejavu-core gcc-aarch64-linux-gnu libc6-dev-arm64-cross
make deb  # ARM64 package and SHA256SUMS in dist/
```

Push a tag such as `v1.0.0` or [run the workflow](https://github.com/AvaotaSBC/avaota-a1-monitor/actions/workflows/release.yml).
An empty tag uses the version in `debian/changelog`.
