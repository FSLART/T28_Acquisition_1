# One subfolder per module, built only when the app enables its CONFIG_LART_* option.
zephyr_include_directories(include)

add_subdirectory_ifdef(CONFIG_LART_BRAKE brake)
add_subdirectory_ifdef(CONFIG_LART_DBC dbc)
