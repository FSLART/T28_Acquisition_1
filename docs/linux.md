# Setup on Linux (Ubuntu 22.04 / 24.04)

On Windows? Do [windows.md](windows.md) first; it sends you back here inside WSL2.

What you end up with:

```
~/lart-zephyr/                 the "workspace"
  .venv/                       Python tools (west, twister, ...)
  <your-repo>/                 your firmware repo (made from this template)
  zephyr/                      Zephyr, at the version pinned in your repo's west.yml
  modules/hal/stm32, cmsis*    ST and ARM libraries
~/zephyr-sdk-<version>/        compiler (arm-zephyr-eabi-gcc), OpenOCD, other host tools
```

Takes about 30 minutes and 4 GB of disk, mostly downloads.

## 1. System packages

```bash
sudo apt update
sudo apt install --no-install-recommends git cmake ninja-build gperf ccache dfu-util \
  device-tree-compiler wget python3-dev python3-venv python3-tk xz-utils file make gcc \
  gcc-multilib g++-multilib libsdl2-dev libmagic1
```

Check the versions: CMake ≥ 3.20.5, Python ≥ 3.10, dtc ≥ 1.4.6.

```bash
cmake --version; python3 --version; dtc --version
```

## 2. Workspace and Python tools

```bash
mkdir ~/lart-zephyr && cd ~/lart-zephyr
python3 -m venv .venv
source .venv/bin/activate
pip install west
```

Every new terminal: `source ~/lart-zephyr/.venv/bin/activate` (the prompt shows `(.venv)`).
Tip: add it to `~/.bashrc` as an alias, e.g. `alias lart='source ~/lart-zephyr/.venv/bin/activate'`.

Get your repo and Zephyr (replace the URL with your repo, made from this template):

```bash
west init -m https://github.com/FSLART/<your-repo> .
west update --narrow -o=--depth=1
```

`--narrow -o=--depth=1` skips the git history: about 2 GB instead of 5 GB.

Install Zephyr's Python packages, **then** register Zephyr with CMake (this order matters):

```bash
west packages pip --install
west zephyr-export
```

## 3. Zephyr SDK (compiler and tools)

```bash
west sdk install -t arm-zephyr-eabi
```

Installs `~/zephyr-sdk-<version>` with the ARM compiler and host tools (OpenOCD).
The version comes from the Zephyr release pinned in `west.yml`.

## 4. ST-LINK USB permissions (udev rules)

Without this, flashing fails with `LIBUSB_ERROR_ACCESS` unless you use `sudo`.

```bash
sudo cp ~/zephyr-sdk-*/hosttools/sysroots/x86_64-pokysdk-linux/usr/share/openocd/contrib/60-openocd.rules /etc/udev/rules.d/
sudo udevadm control --reload
sudo udevadm trigger
sudo usermod -aG dialout $USER     # serial ports; log out and in again afterwards
```

Unplug and replug the ST-LINK.

## 5. First build and tests

```bash
cd ~/lart-zephyr/<your-repo>
west build -b t28_acq1 app
```

Ends with a memory table (`FLASH: ... RAM: ...`). The firmware is
`build/zephyr/zephyr.hex` / `zephyr.elf`.

Rebuild from scratch (after changing the board or Kconfig): add `-p`.

```bash
west build -p -b t28_acq1 app
```

Run the unit tests on your PC (no hardware):

```bash
west twister -T tests --integration
```

Ends with `executed test cases passed (100.00%)`.

## 6. Flash and see the console

Connect the ST-LINK to the board's SWD pins (SWDIO, SWCLK, GND, and 3.3 V sense),
power the board, then:

```bash
west flash
```

Use STM32CubeProgrammer instead of OpenOCD (needs it installed):
`west flash -r stm32cubeprogrammer`.

Console: connect a USB-serial adapter to the board's USART1 (PA9 = TX, PA10 = RX, GND),
or use the ST-LINK V2-1/V3 virtual COM port if your cable has it:

```bash
python -m serial.tools.miniterm /dev/ttyUSB0 115200    # or /dev/ttyACM0
```

`Ctrl+]` exits. You should see something like:

```
*** Booting Zephyr OS build v4.5.0 ***
[00:00:00.001,000] <inf> acq1: T28 Acquisition 1 running
```

If no other CAN node is on the bus the CAN state leaves `error-active`: nobody is
acknowledging the frames. Connect the bus (with a second node or a CAN adapter
listening, and 120 Ω termination) and it returns to `error-active`.

Debug with GDB: `west debug` (breakpoints, step, inspect variables).

## Troubleshooting

| Problem | Fix |
|---|---|
| `west: command not found` | venv not active: `source ~/lart-zephyr/.venv/bin/activate` |
| `ModuleNotFoundError: No module named 'jsonschema'` (or similar) | Run `west packages pip --install` with the venv active. |
| Strange Python errors and you use ROS | A sourced ROS setup (`/opt/ros/...`) changes `PYTHONPATH`. Use a terminal without ROS sourced, or `unset PYTHONPATH`. |
| `Could not find a package configuration file provided by "Zephyr"` | Run `west zephyr-export`. |
| `No board named 't28_acq1' found` | Repo outside a west workspace: use `just build` (see the [guide](../GUIDE.md)). |
| `LIBUSB_ERROR_ACCESS` | Do section 4, replug the ST-LINK. |
| `Error: init mode failed (unable to connect to the target)` | Check SWD wiring and board power; hold the board's reset button while starting `west flash`. |
| `Permission denied: '/dev/ttyUSB0'` | `sudo usermod -aG dialout $USER`, then log out and in. |

## Updating Zephyr later

Change `revision:` in `west.yml`, then:

```bash
west update --narrow -o=--depth=1
west packages pip --install
west sdk install -t arm-zephyr-eabi    # only if SDK_VERSION changed
```

Read the [release notes](https://docs.zephyrproject.org/latest/releases/index.html)
"migration guide" first: APIs and devicetree bindings change between versions.
