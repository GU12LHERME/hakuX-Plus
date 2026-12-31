cmake_minimum_required(VERSION 3.20)
project(hle_host_tests C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
get_filename_component(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(NC_DEPS "D:/tools/native-deps" CACHE PATH "native core third-party sources")

add_compile_definitions(HLE_HOST_TEST=1)
include_directories(${REPO_ROOT} ${NC_DEPS}/root ${CMAKE_CURRENT_SOURCE_DIR})
if(NOT MSVC)
  add_compile_options(-Wall -Wextra -Wno-unused-parameter
                      -Wno-unused-function)
  # off for compilers whose warnings nobody here has cleaned up (CI's)
  option(HLE_WERROR "Warnings are errors" ON)
  if(HLE_WERROR)
    add_compile_options(-Werror)
  endif()
endif()

enable_testing()

# Pure modules under test. P1a appends to this list.
set(HLE_PURE_SOURCES
  ${REPO_ROOT}/hw/xbox/hle/core/xbe.c
  ${REPO_ROOT}/hw/xbox/hle/tex/xdk_res.c
  ${REPO_ROOT}/hw/xbox/hle/front/ring.c
  ${REPO_ROOT}/hw/xbox/hle/front/arena.c
  ${REPO_ROOT}/hw/xbox/hle/mem/pageuse.c
  ${REPO_ROOT}/hw/xbox/hle/tex/xg_swizzle.c
  ${REPO_ROOT}/hw/xbox/hle/shader/ff_gen.c
  ${REPO_ROOT}/hw/xbox/hle/shader/ffhw.c
  ${REPO_ROOT}/hw/xbox/hle/shader/vsh.c
  ${REPO_ROOT}/hw/xbox/hle/shader/vsh_z.c
  ${REPO_ROOT}/hw/xbox/hle/shader/zproj.c
  ${REPO_ROOT}/hw/xbox/hle/shader/psh.c
  ${REPO_ROOT}/hw/xbox/hle/pb/pusher.c
  ${REPO_ROOT}/native/core/cheats.c
  ${NC_DEPS}/root/subprojects/nv2a_vsh_cpu/src/nv2a_vsh_disassembler.c
)
add_library(hle_pure STATIC ${HLE_PURE_SOURCES})

function(hle_test name)
  add_executable(${name} ${name}.c)
  target_link_libraries(${name} hle_pure)
  if(UNIX)
    target_link_libraries(${name} m)
  endif()
  add_test(NAME ${name} COMMAND ${name})
endfunction()

hle_test(test_xbe)
hle_test(test_image)
hle_test(test_xdk_res)
hle_test(test_ring)
hle_test(test_arena)
hle_test(test_hint)
hle_test(test_x86alu)
hle_test(test_pageuse)
hle_test(test_pusher)
hle_test(test_xg_swizzle)
hle_test(test_ffgen)
hle_test(test_vsh)
hle_test(test_zproj)
hle_test(test_ffhw)
hle_test(test_psh)
hle_test(test_apu_hrtf)
hle_test(test_apu_downmix)
if(UNIX)
  # the whole APU but its output (out.c: AAudio's)
  find_package(Threads REQUIRED)
  foreach(t test_apu_mix test_apu_idle)
    hle_test(${t})
    target_sources(${t} PRIVATE
      ${REPO_ROOT}/native/dev/apu/apu.c
      ${REPO_ROOT}/native/dev/apu/vp/vp.c
      ${REPO_ROOT}/native/dev/apu/vp/resample.c
      ${REPO_ROOT}/native/dev/apu/dsp/gp_ep.c
      ${REPO_ROOT}/native/dev/apu/dsp/dsp.c
      ${REPO_ROOT}/native/dev/apu/dsp/dsp_cpu.c
      ${REPO_ROOT}/native/dev/apu/dsp/dsp_dma.c
      ${REPO_ROOT}/native/dev/apu/dsp/dsp_jit.c)
    target_compile_definitions(${t} PRIVATE _GNU_SOURCE)
    target_link_libraries(${t} Threads::Threads)
  endforeach()
  # the DSPs' two engines (dsp_jit.c) on the same programs
  hle_test(test_dsp_jit)
  target_sources(test_dsp_jit PRIVATE
    ${REPO_ROOT}/native/dev/apu/dsp/dsp.c
    ${REPO_ROOT}/native/dev/apu/dsp/dsp_cpu.c
    ${REPO_ROOT}/native/dev/apu/dsp/dsp_dma.c
    ${REPO_ROOT}/native/dev/apu/dsp/dsp_jit.c)
  target_compile_definitions(test_dsp_jit PRIVATE _GNU_SOURCE)
  target_link_libraries(test_dsp_jit Threads::Threads)
  if(NC_DSP56300 AND EXISTS "${NC_DSP56300}/host/libdsp56300_emu_ffi.a")
    foreach(t test_dsp_jit test_apu_mix test_apu_idle)
      target_compile_definitions(${t} PRIVATE HAKUX_DSP_JIT=1)
      target_include_directories(${t} PRIVATE "${NC_DSP56300}/include")
      target_link_libraries(${t} "${NC_DSP56300}/host/libdsp56300_emu_ffi.a" dl m)
    endforeach()
  endif()
endif()
hle_test(test_cheats)

# A mod's part of a disc's file
add_executable(test_disc_piece test_disc_piece.c ${REPO_ROOT}/native/core/xdvdfs.c)
target_include_directories(test_disc_piece PRIVATE ${REPO_ROOT})
target_compile_definitions(test_disc_piece PRIVATE _GNU_SOURCE)
add_test(NAME test_disc_piece COMMAND test_disc_piece)
hle_test(test_vkcompat)
# vk/compat_map.h: the Khronos headers alone (SDL3's copy)
target_include_directories(test_vkcompat PRIVATE ${NC_DEPS}/SDL3/src/video/khronos)
target_compile_definitions(test_vkcompat PRIVATE VK_NO_PROTOTYPES)

# The shader generators live in the local tools/ (not versioned).
if(EXISTS ${REPO_ROOT}/tools/hle/scan/hle_vshgen.c)
  add_executable(hle_vshgen ${REPO_ROOT}/tools/hle/scan/hle_vshgen.c)
  target_link_libraries(hle_vshgen hle_pure)
  add_executable(hle_pshgen ${REPO_ROOT}/tools/hle/scan/hle_pshgen.c)
  target_link_libraries(hle_pshgen hle_pure)
endif()
