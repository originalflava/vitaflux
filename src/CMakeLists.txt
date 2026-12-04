cmake_minimum_required(VERSION 3.15)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "VitaSDK toolchain")
  else()
    message(FATAL_ERROR "Set VITASDK (source vitasdk.sh) first.")
  endif()
endif()

project(vitaflux LANGUAGES C)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

# QuickMenuReborn V2.5 developer package (headers + VitaSDK stub), bundled in ../sdk
set(QMR_SDK "${CMAKE_CURRENT_SOURCE_DIR}/../sdk" CACHE PATH "QuickMenuReborn dev package")
if(NOT EXISTS "${QMR_SDK}/quickmenureborn/qm_reborn.h" OR NOT EXISTS "${QMR_SDK}/lib/libQuickMenuReborn_stub.a")
  message(FATAL_ERROR "QuickMenuReborn V2.5 dev package not found in ${QMR_SDK}")
endif()

# gnu11: GCC 15 defaults to C23, where taiHEN's TAI_CONTINUE macro stops compiling.
add_compile_options(-std=gnu11 -Wall -Wextra -O2 -fno-builtin)
include_directories("${CMAKE_CURRENT_SOURCE_DIR}")

# vita_create_self appends flags in its caller's scope: keep each SELF isolated.
function(vf_create_self out target yml)
  vita_create_self(${out} ${target} CONFIG "${CMAKE_CURRENT_SOURCE_DIR}/${yml}" UNSAFE)
endfunction()

# --- Kernel plugin: ur0:tai/vitaflux.skprx under *KERNEL -----------------------
add_executable(vitaflux_kernel kernel.c)
target_compile_definitions(vitaflux_kernel PRIVATE __VITA_KERNEL__)
# No FPU/NEON in kernel code, ever: one such instruction at boot crashes the Vita.
target_compile_options(vitaflux_kernel PRIVATE -mgeneral-regs-only -fno-tree-vectorize)
set_target_properties(vitaflux_kernel PROPERTIES LINK_FLAGS "-nostdlib -Wl,-q")
target_link_libraries(vitaflux_kernel
  taihenForKernel_stub
  taihenModuleUtils_stub
  SceDisplayForDriver_stub
  SceSysmemForDriver_stub
  SceThreadmgrForDriver_stub
  gcc)
vf_create_self(vitaflux.skprx vitaflux_kernel vitaflux_kernel.yml)
vita_create_stubs(vitaflux_kernel_stubs vitaflux_kernel "${CMAKE_CURRENT_SOURCE_DIR}/vitaflux_kernel.yml" KERNEL)

# The stub's folder differs between VitaSDK versions: copy it to a fixed path.
set(VF_STUB "${CMAKE_BINARY_DIR}/vfstub/libVitaFluxKernel_stub.a")
add_custom_command(OUTPUT "${VF_STUB}"
  COMMAND sh -c "f=$(find . -name libVitaFluxKernel_stub.a -not -path './vfstub/*' | head -n 1); test -n \"$f\" && mkdir -p vfstub && cp \"$f\" vfstub/"
  WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
  DEPENDS vitaflux_kernel_stubs
  VERBATIM)
add_custom_target(vitaflux_kernel_stub_copy DEPENDS "${VF_STUB}")
add_dependencies(vitaflux_kernel_stub_copy vitaflux_kernel_stubs)

# --- Quick Menu plugin: ur0:QuickMenuReborn/vitaflux.suprx --------------------
add_executable(vitaflux vitaflux.c nl_core.c nl_cfgio.c)
target_include_directories(vitaflux PRIVATE "${QMR_SDK}")
set_target_properties(vitaflux PROPERTIES LINK_FLAGS "-nostdlib -Wl,-q")
add_dependencies(vitaflux vitaflux_kernel_stub_copy)
# Strong imports on purpose: without vitaflux.skprx or QuickMenuReborn loaded,
# this module refuses to load instead of calling a null stub.
target_link_libraries(vitaflux
  "${QMR_SDK}/lib/libQuickMenuReborn_stub.a"
  "${VF_STUB}"
  SceLibKernel_stub
  SceKernelThreadMgr_stub
  SceIofilemgr_stub
  SceRtc_stub
  gcc)
vf_create_self(vitaflux.suprx vitaflux vitaflux.yml)

# --- Settings page: ur0:tai/vitaflux_settings.suprx under *NPXS10015 --------
add_executable(vitaflux_settings settings.c nl_core.c nl_cfgio.c nl_layout.c)
set_target_properties(vitaflux_settings PROPERTIES LINK_FLAGS "-nostdlib -Wl,-q")
target_link_libraries(vitaflux_settings
  taihen_stub
  SceLibKernel_stub
  SceIofilemgr_stub
  SceSysmem_stub
  SceKernelThreadMgr_stub
  gcc)
vf_create_self(vitaflux_settings.suprx vitaflux_settings vitaflux_settings.yml)
