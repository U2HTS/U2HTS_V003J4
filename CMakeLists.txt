cmake_minimum_required(VERSION 3.13)

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR riscv)

if(NOT DEFINED TOOLCHAIN_PREFIX)
    foreach(tc riscv64-unknown-elf riscv-none-elf riscv64-elf)
        find_program(_TC_${tc} ${tc}-gcc)
        if(_TC_${tc})
            set(TOOLCHAIN_PREFIX "${tc}-" CACHE STRING "RISC-V GCC toolchain prefix")
            break()
        endif()
    endforeach()
endif()
if(NOT TOOLCHAIN_PREFIX)
    message(FATAL_ERROR "No RISC-V toolchain found (riscv64-unknown-elf / riscv-none-elf / riscv64-elf). Set -DTOOLCHAIN_PREFIX=xxx-")
endif()

set(CMAKE_C_COMPILER   ${TOOLCHAIN_PREFIX}gcc)
set(CMAKE_ASM_COMPILER ${TOOLCHAIN_PREFIX}gcc)

project(U2HTS_V003J4 C ASM)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE MinSizeRel CACHE STRING "" FORCE)
endif()

add_compile_options(
    -march=rv32ec
    -mabi=ilp32e
    -ffunction-sections
    -fdata-sections
    -fmessage-length=0
    -msmall-data-limit=8
    -fno-tree-loop-distribute-patterns
    -Wall
    -I/usr/include/newlib
)

add_link_options(
    -march=rv32ec
    -mabi=ilp32e
    -ffunction-sections
    -fdata-sections
    -I/usr/include/newlib
    -Wl,--gc-sections
    -Wl,--print-memory-usage
    -nostdlib
    -static-libgcc
    -nostartfiles
)

add_compile_definitions(
    CH32V003
)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# u2hts_core cache overrides must come BEFORE add_subdirectory
set(U2HTS_MAX_TPS 5 CACHE STRING "" FORCE)
set(U2HTS_LOG_LEVEL -1 CACHE STRING "" FORCE)
set(U2HTS_ENABLE_COMPACT_REPORT ON CACHE BOOL "" FORCE)
add_subdirectory(u2hts_core)

# Touch controller (default gt9xx; override with -DTOUCH_CONTROLLER=...)
set(TOUCH_CONTROLLER ${CMAKE_CURRENT_LIST_DIR}/u2hts_touch_controllers/gt9xx.c
    CACHE FILEPATH "touch controller source file")

set_source_files_properties(${TOUCH_CONTROLLER} PROPERTIES COMPILE_FLAGS -fno-lto)

add_executable(U2HTS_V003J4
    ${CMAKE_CURRENT_LIST_DIR}/rv003usb/ch32fun/ch32fun/ch32fun.c
    ${CMAKE_CURRENT_LIST_DIR}/u2hts_v003j4.c
    ${CMAKE_CURRENT_LIST_DIR}/rv003usb/rv003usb/rv003usb.S
    ${CMAKE_CURRENT_LIST_DIR}/rv003usb/rv003usb/rv003usb.c
    ${CMAKE_CURRENT_LIST_DIR}/u2hts_v003j4_impl.c
    ${CMAKE_CURRENT_LIST_DIR}/CH32V00x_lib_i2c/lib_i2c.c
    ${TOUCH_CONTROLLER}
)

target_include_directories(U2HTS_V003J4 PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_CURRENT_LIST_DIR}/rv003usb/ch32fun/ch32fun
    ${CMAKE_CURRENT_LIST_DIR}/ch32fun/extralibs
    ${CMAKE_CURRENT_LIST_DIR}/rv003usb/rv003usb
    ${CMAKE_CURRENT_LIST_DIR}/CH32V00x_lib_i2c
)

target_link_libraries(U2HTS_V003J4 PRIVATE
    u2hts_core 
    gcc
)

target_link_options(U2HTS_V003J4 PRIVATE
    -L${CMAKE_CURRENT_LIST_DIR}/ch32fun/misc
    -T ${CMAKE_CURRENT_LIST_DIR}/ch32v003_flash.ld
    -Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.map
)

set(HEX_FILE ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.hex)
set(BIN_FILE ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.bin)
set(LST_FILE ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.lst)

add_custom_command(TARGET ${CMAKE_PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -Oihex $<TARGET_FILE:${CMAKE_PROJECT_NAME}> ${HEX_FILE}
    COMMAND ${CMAKE_OBJCOPY} -Obinary $<TARGET_FILE:${CMAKE_PROJECT_NAME}> ${BIN_FILE}
    COMMAND ${CMAKE_OBJDUMP} --all-headers --demangle --disassemble $<TARGET_FILE:${CMAKE_PROJECT_NAME}> > ${LST_FILE}
    BYPRODUCTS ${HEX_FILE} ${BIN_FILE} ${LST_FILE}
)

set(BL_PATCH_FILE ${CMAKE_CURRENT_LIST_DIR}/bootloader.patch)
set(BL_SRC_DIR ${CMAKE_CURRENT_BINARY_DIR}/bootloader_src)
set(BL_ORIG_FILES
    ${CMAKE_CURRENT_LIST_DIR}/rv003usb/bootloader/bootloader.c
    ${CMAKE_CURRENT_LIST_DIR}/rv003usb/bootloader/usb_config.h
    ${CMAKE_CURRENT_LIST_DIR}/rv003usb/bootloader/ch32v003fun-usb-bootloader.ld
    ${CMAKE_CURRENT_LIST_DIR}/rv003usb/bootloader/funconfig.h
)
set(BL_SRC_FILES
    ${BL_SRC_DIR}/bootloader.c
    ${BL_SRC_DIR}/usb_config.h
    ${BL_SRC_DIR}/ch32v003fun-usb-bootloader.ld
    ${BL_SRC_DIR}/funconfig.h
)

add_custom_command(
    OUTPUT ${BL_SRC_FILES}
    COMMAND ${CMAKE_COMMAND} -E rm -rf ${BL_SRC_DIR}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${BL_SRC_DIR}
    COMMAND ${CMAKE_COMMAND} -E copy ${BL_ORIG_FILES} ${BL_SRC_DIR}
    COMMAND patch -p2 -d ${BL_SRC_DIR} -i ${BL_PATCH_FILE}
    DEPENDS ${BL_PATCH_FILE} ${BL_ORIG_FILES}
    COMMENT "Applying bootloader patch to build-tree copy"
    VERBATIM
)

set_source_files_properties(
    ${BL_SRC_DIR}/usb_config.h
    ${BL_SRC_DIR}/funconfig.h
    ${BL_SRC_DIR}/ch32v003fun-usb-bootloader.ld
    PROPERTIES HEADER_FILE_ONLY TRUE
)

add_executable(bootloader 
    ${BL_SRC_FILES}
    ${CMAKE_CURRENT_LIST_DIR}/rv003usb/rv003usb/rv003usb.S
)

target_include_directories(bootloader PRIVATE 
    ${BL_SRC_DIR}
    ${CMAKE_CURRENT_LIST_DIR}/rv003usb/ch32fun/ch32fun
    ${CMAKE_CURRENT_LIST_DIR}/rv003usb/rv003usb
    ${CMAKE_CURRENT_LIST_DIR}/rv003usb/lib
)

target_compile_definitions(bootloader PRIVATE
    USE_TINY_BOOT
)

target_link_options(bootloader PRIVATE
    -T ${BL_SRC_DIR}/ch32v003fun-usb-bootloader.ld
    -Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/bootloader.map
)

add_custom_command(TARGET bootloader POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -Oihex ${CMAKE_CURRENT_BINARY_DIR}/bootloader ${CMAKE_CURRENT_BINARY_DIR}/bootloader.hex
    COMMAND ${CMAKE_OBJCOPY} -Obinary ${CMAKE_CURRENT_BINARY_DIR}/bootloader ${CMAKE_CURRENT_BINARY_DIR}/bootloader.bin
    COMMAND ${CMAKE_OBJDUMP} --all-headers --demangle --disassemble ${CMAKE_CURRENT_BINARY_DIR}/bootloader > ${CMAKE_CURRENT_BINARY_DIR}/bootloader.lst
    BYPRODUCTS ${CMAKE_CURRENT_BINARY_DIR}/bootloader.hex ${CMAKE_CURRENT_BINARY_DIR}/bootloader.bin ${CMAKE_CURRENT_BINARY_DIR}/bootloader.lst
)