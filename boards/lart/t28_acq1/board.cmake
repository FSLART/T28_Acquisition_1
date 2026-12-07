# Flash/debug tools for `west flash` / `west debug`. The first one included is the default;
# pick another with `west flash -r stm32cubeprogrammer`.
# sw reset: our SWD connectors often do not wire NRST.
board_runner_args(stm32cubeprogrammer "--port=swd" "--reset-mode=sw")

include(${ZEPHYR_BASE}/boards/common/openocd-stm32.board.cmake)
include(${ZEPHYR_BASE}/boards/common/stm32cubeprogrammer.board.cmake)
