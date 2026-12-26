idf_component_register(SRCS "hooks.c" REQUIRES bootloader_support esp_rom)
# makes the linker keep our hook
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u bootloader_hooks_include")
