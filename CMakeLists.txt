cmake_minimum_required(VERSION 3.28)

include(${CMAKE_CURRENT_LIST_DIR}/tools/rp6502.cmake)

project(RP6502_Driver C CXX ASM)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_executable(RP6502_Driver)
rp6502_align(RP6502_Driver "XRAM_(?!KEYBOARD|GAMEPAD|PCM|SONG|SKY$|ROAD$|PICS|HUD|FONT|TALL|FAR|ORB$|LOW|SFX_DATA|H$).*")

rp6502_asset(RP6502_Driver help src/help.txt)

# The pictures, from tools/gen_art.py. They're committed: a build needs only Python's standard library.
rp6502_asset(RP6502_Driver XRAM(XRAM_SKY) images/sky.bin)
rp6502_asset(RP6502_Driver XRAM(XRAM_ROAD) images/road.bin)
rp6502_asset(RP6502_Driver XRAM(XRAM_PICS) images/pics.bin)
rp6502_asset(RP6502_Driver XRAM(XRAM_HUD) images/hud.bin)
rp6502_asset(RP6502_Driver XRAM(XRAM_FONT) images/font.bin)
rp6502_asset(RP6502_Driver logo.bin images/logo.bin)
rp6502_asset(RP6502_Driver banners.bin images/banners.bin)
foreach(n RANGE 1 6)
    rp6502_asset(RP6502_Driver stage${n}.bin images/stage${n}.bin)
endforeach()

# Music for the OPL2: VGMs from tools/gen_music.py, packed for src/music.c.
foreach(song Title Coast Mesa Pass Moor Night City Over)
    set(out ${CMAKE_CURRENT_BINARY_DIR}/${song}.opl)
    add_custom_command(
        OUTPUT ${out}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/mkopl.py ${CMAKE_CURRENT_SOURCE_DIR}/music/${song}.vgm ${out}
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/mkopl.py ${CMAKE_CURRENT_SOURCE_DIR}/music/${song}.vgm
        VERBATIM
    )
    rp6502_asset(RP6502_Driver ${song}.opl ${out})
endforeach()

# Sound effects, from tools/gen_sfx.py: streams for the PSG, and samples.
rp6502_asset(RP6502_Driver XRAM(XRAM_SFX_DATA) music/sfx.bin)
# In the order of src/gen/sfx_ids.h
set(pcm crash thud gravel gravel_end scrub scrub_end squeal squeal_end)
list(TRANSFORM pcm PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/music/pcm/)
list(TRANSFORM pcm APPEND .wav)
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/pcm.bin
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/mkpcm.py ${CMAKE_CURRENT_BINARY_DIR}/pcm.bin ${pcm}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/mkpcm.py ${pcm}
    VERBATIM
)
rp6502_asset(RP6502_Driver pcm.bin ${CMAKE_CURRENT_BINARY_DIR}/pcm.bin)

rp6502_executable(RP6502_Driver DATA default RESET default)
# db: without one, the web player keeps no high scores.
rp6502_web(RP6502_Driver CONFIG [[
    title: '6502 Driver',
    db: 'RP6502_Driver',
]])

target_include_directories(RP6502_Driver PRIVATE src)
# For size: -O2 inlines more than fits. src/core.s has 20 bytes of zero page that the compiler must leave alone.
target_compile_options(RP6502_Driver PRIVATE $<$<COMPILE_LANGUAGE:C>:-Oz -fno-unroll-loops -Wall -Wextra>)
target_link_options(RP6502_Driver PRIVATE -Oz -mreserve-zp=20 -Wl,-mllvm,-inline-threshold=0)

target_sources(RP6502_Driver PRIVATE
    src/main.c
    src/core.s
    src/road.c
    src/things.c
    src/gfx.c
    src/track.c
    src/game.c
    src/two.c
    src/hud.c
    src/input.c
    src/save.c
    src/music.c
    src/opl.c
    src/sfx.c
    src/engine.c
    src/gen/assets.c
)
