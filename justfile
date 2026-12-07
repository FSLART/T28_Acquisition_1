# Shortcuts for the usual west commands. `just` lists them.
# Works with the repo anywhere: Zephyr comes from the workspace in LART_WORKSPACE.
# ZEPHYR_MODULES names exactly what to build with, so whatever repo the workspace was
# created from (e.g. the template, with its own lib/) is left out.

board := "t28_acq1"
workspace := env_var_or_default("LART_WORKSPACE", env_var("HOME") / "lart-zephyr")
hal := workspace / "modules" / "hal"
modules := "ZEPHYR_MODULES=" + hal / "cmsis" + ";" + hal / "cmsis_6" + ";" + hal / "stm32" + ";" + justfile_directory()

export ZEPHYR_BASE := workspace / "zephyr"
export PATH := workspace / ".venv" / "bin" + ":" + env_var("PATH")

# List recipes
default:
    @just --list

# Build the firmware (`just build -p always` for a pristine rebuild)
build *args:
    west build -b {{board}} app {{args}} -- "-D{{modules}}"

# Flash with ST-LINK (`just flash -r stm32cubeprogrammer` for CubeProgrammer)
flash *args:
    west flash {{args}}

# Debug with GDB
debug:
    west debug

# Serial console, Ctrl+] exits
monitor port="/dev/ttyUSB0":
    python -m serial.tools.miniterm {{port}} 115200

# Unit tests on your PC (native_sim)
test:
    west twister -T tests --integration -x="{{modules}}"

# Build-check the app with twister, like CI
check:
    west twister -T app --integration --board-root "{{justfile_directory()}}/boards" -x="{{modules}}"

# Everything CI runs
ci: test check

# Kconfig menu for the current build
menuconfig:
    west build -t menuconfig

# Delete build and twister output
clean:
    rm -rf build twister-out*
