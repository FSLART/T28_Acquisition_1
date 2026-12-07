# Setup on Windows (WSL2)

Zephyr's unit tests and tools run on Linux, so on Windows we use **WSL2**: a real Ubuntu
running inside Windows. You build, flash, test and debug inside Ubuntu, with the same
commands as the [Linux guide](linux.md). The ST-LINK is passed from Windows into Ubuntu
with **usbipd-win**.

Needs Windows 10 22H2 or Windows 11, about 10 GB free disk, and admin rights once.

## 1. Install WSL2 with Ubuntu 24.04

Open **PowerShell as Administrator** and run:

```powershell
wsl --install -d Ubuntu-24.04
```

Reboot when asked. After the reboot an Ubuntu window opens: choose a username and
password (this is your Linux password, needed for `sudo`).

Check it is WSL **2** (PowerShell):

```powershell
wsl -l -v
```

`VERSION` must be `2`. If WSL was already installed, update it: `wsl --update`.

## 2. Install VS Code with the WSL extension

1. Install [VS Code](https://code.visualstudio.com/) on Windows.
2. Install the **WSL** extension (`ms-vscode-remote.remote-wsl`).
3. From the Ubuntu terminal, `code .` opens VS Code connected to Ubuntu.

Keep all your files **inside Ubuntu** (`/home/<you>/...`), never in `/mnt/c/...`:
builds on the Windows drive are 5–10× slower.

## 3. Follow the Linux guide inside Ubuntu

Open the **Ubuntu** app (Start menu) and do every step of [linux.md](linux.md),
sections 1 to 5 (packages, workspace, SDK, udev rules, first build and tests).

Unit tests (`west twister -T tests --integration`) work now, no hardware needed.

## 4. Pass the ST-LINK into Ubuntu (usbipd-win)

Install usbipd-win once (PowerShell):

```powershell
winget install --exact dorssel.usbipd-win
```

Plug in the ST-LINK, then in **PowerShell as Administrator**:

```powershell
usbipd list
```

Find the line with `ST-Link` (VID `0483`) and note its `BUSID`, for example `2-3`.
Share it, once per device (admin):

```powershell
usbipd bind --busid 2-3
```

Attach it to Ubuntu (normal PowerShell, every time you plug it in):

```powershell
usbipd attach --wsl --busid 2-3
```

Tip: `usbipd attach --wsl --busid 2-3 --auto-attach` keeps running and re-attaches
whenever you replug.

Check in Ubuntu:

```bash
lsusb | grep -i st-link
```

Do the same for a USB-serial adapter if you use one for the console.

## 5. Flash and open the console

In Ubuntu, exactly as on Linux (see [linux.md](linux.md), section 6):

```bash
west flash
python -m serial.tools.miniterm /dev/ttyACM0 115200
```

## Troubleshooting

| Problem | Fix |
|---|---|
| `usbipd: error: Device is not shared` | Run `usbipd bind --busid <id>` in an **admin** PowerShell. |
| ST-LINK not in `lsusb` after replug | Attach again, or use `--auto-attach`. |
| `LIBUSB_ERROR_ACCESS` / permission denied | udev rules missing: do linux.md section 4, then detach and attach again. |
| `wsl --install` fails / virtualization error | Enable virtualization (VT-x / SVM) in the BIOS. |
| Builds are very slow | Your files are under `/mnt/c`. Move the workspace to `~/`. |
| ST-LINK firmware update in STM32CubeProgrammer | Detach from WSL first (`usbipd detach --busid <id>`): Windows needs the device. |

### Flashing from Windows instead

If usbipd gives trouble, flash the file Ubuntu built with **STM32CubeProgrammer** on
Windows. Open `\\wsl$\Ubuntu-24.04\home\<you>\lart-zephyr\<your-repo>\build\zephyr\zephyr.hex`,
connect with ST-LINK (SWD) and click **Download**.
