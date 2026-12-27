# PS4 / OpenOrbis dependency wiring.
#
# Included from the top-level CMakeLists when building with the OpenOrbis
# toolchain (os/ps4/toolchain is a thin wrapper over ${OPENORBIS}/cmake/ps4.cmake,
# which sets PS4=TRUE). Keeps all PS4 knowledge out of the shared build graph.

if(NOT DEFINED ENV{OPENORBIS})
    message(FATAL_ERROR
        "OPENORBIS env var not set. Run 'source \$OPENORBIS/ps4vars.sh' before configuring.")
endif()
set(OPENORBIS "$ENV{OPENORBIS}")

# --- SDL2 (portlibs) --------------------------------------------------------
# sdl2-config emits the link line including Sce modules.
find_program(SDL2_CONFIG
    NAMES sdl2-config
    HINTS "${OPENORBIS}/usr/bin"
    NO_CMAKE_FIND_ROOT_PATH)
if(NOT SDL2_CONFIG)
    message(FATAL_ERROR "sdl2-config not found in ${OPENORBIS}/usr/bin — install ps4-openorbis-portlibs")
endif()

execute_process(COMMAND "${SDL2_CONFIG}" --cflags
    OUTPUT_VARIABLE _sdl2_cflags OUTPUT_STRIP_TRAILING_WHITESPACE)
execute_process(COMMAND "${SDL2_CONFIG}" --libs
    OUTPUT_VARIABLE _sdl2_libs OUTPUT_STRIP_TRAILING_WHITESPACE)

# sdl2-config --cflags is "-I<dir> -D...": extract the include dirs.
string(REGEX MATCHALL "-I[^ ]+" _sdl2_incs "${_sdl2_cflags}")
foreach(_i ${_sdl2_incs})
    string(SUBSTRING "${_i}" 2 -1 _i)
    list(APPEND SDL2_INCLUDE_DIRS "${_i}")
endforeach()
list(APPEND SDL2_INCLUDE_DIRS "${OPENORBIS}/usr/include/SDL2")

# --libs is the raw link line; hand it to the linker verbatim.
separate_arguments(SDL2_LIBRARIES UNIX_COMMAND "${_sdl2_libs}")
set(SDL2_MAIN_LIBRARIES "")

# Drop the Sony Piglet import library: the PS4 port renders directly via native
# sceVideoOut and satisfies SDL2's unused GLES/EGL references with ps4_gl_stubs.c.
list(REMOVE_ITEM SDL2_LIBRARIES "-lScePigletv2VSH")

# --- zlib (portlibs) --------------------------------------------------------
set(ZLIB_INCLUDE_DIRS "${OPENORBIS}/usr/include")
set(ZLIB_LIBRARIES "-lz")

# --- libjbc + Sce system modules -------------------------------------------
# libjbc.a is installed into ${OPENORBIS}/usr/lib by os/ps4/build_libjbc.sh.
set(PS4_SYSTEM_LIBRARIES
    -ljbc
    -lSceLibcInternal
    -lkernel
    -lSceComposite
    -lSceSystemService
    -lSceUserService
    -lScePad
    -lSceAudioOut
    -lSceVideoOut
    -lSceSysmodule
    -lSceIme
    -lSceImeDialog
    -lSceCommonDialog
)

# NOTE: this file is pulled in with include(), which shares the caller's
# directory scope, so plain set() above already exposes these variables to the
# rest of CMakeLists — no PARENT_SCOPE needed.

# --- PS4 sources, symbol wraps, patched link script -------------------------
# Target properties / linker flags below are order-independent, so they live
# here (in the overlay) instead of inline in the top-level CMakeLists — that
# keeps the CMakeLists PS4 hook down to a bare include().
target_sources(${EXECUTABLE_NAME} PUBLIC
    "src/platform/ps4/ps4.h"
    "src/platform/ps4/ps4.cc"
    "src/platform/ps4/ps4_boot_menu.h"
    "src/platform/ps4/ps4_boot_menu.cc"
    "src/platform/ps4/ps4_gamepad.h"
    "src/platform/ps4/ps4_gamepad.cc"
    "src/platform/ps4/ps4_ime.h"
    "src/platform/ps4/ps4_ime.cc"
    "src/platform/ps4/ps4_video.h"
    "src/platform/ps4/ps4_video.cc"
    "src/platform/ps4/ps4_gl_stubs.c"
)
target_include_directories(${EXECUTABLE_NAME} PRIVATE "src" "${OPENORBIS}/usr/include")
target_link_directories(${EXECUTABLE_NAME} PRIVATE "${OPENORBIS}/usr/lib")
target_link_libraries(${EXECUTABLE_NAME} ${PS4_SYSTEM_LIBRARIES})
target_compile_options(${EXECUTABLE_NAME} PRIVATE "-include" "${CMAKE_SOURCE_DIR}/src/platform/ps4/ps4_fix_math.h")

# Redirect the C++ runtime's global-destructor registration to the no-op
# __wrap___cxa_atexit in ps4.cc — libSceLibcInternal's atexit machinery
# faults during static init on this target. ld.lld is invoked directly here,
# so pass the raw linker flag.
target_link_options(${EXECUTABLE_NAME} PRIVATE "LINKER:--wrap=__cxa_atexit")

# Redirect exit()/_exit() to __wrap_exit/__wrap__exit in ps4.cc. When main()
# returns (e.g. "Exit Game"), the CRT calls exit() -> ... -> libkernel _exit,
# whose raw process-exit syscall is SIGSYS-blocked (observed on device).
# The wrappers instead ask LNC to close the app and return to the PS4 dashboard
# via sceSystemServiceLoadExec("exit", ...).
target_link_options(${EXECUTABLE_NAME} PRIVATE "LINKER:--wrap=exit")
target_link_options(${EXECUTABLE_NAME} PRIVATE "LINKER:--wrap=_exit")

# Redirect the whole malloc family to our own mspace (ps4.cc). oo-libc's
# malloc reserves 2.5 GiB and maps it with the System flexible-memory variant,
# which fails on this target and then null-derefs; a right-sized NON-system
# mapping works. Every allocator symbol references below becomes __wrap_*.
foreach(_ps4_alloc malloc free calloc realloc memalign posix_memalign)
    target_link_options(${EXECUTABLE_NAME} PRIVATE "LINKER:--wrap=${_ps4_alloc}")
endforeach()
