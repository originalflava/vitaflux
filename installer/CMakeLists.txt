cmake_minimum_required(VERSION 3.15)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "VitaSDK toolchain")
  else()
    message(FATAL_ERROR "Set VITASDK (source vitasdk.sh) first.")
  endif()
endif()

project(vitaflux_installer LANGUAGES C)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

# The three plugins built by ../src (scripts/build.sh puts them in ../out).
set(PAYLOAD "${CMAKE_CURRENT_SOURCE_DIR}/../out" CACHE PATH "built vitaflux plugins")
foreach(f vitaflux.skprx vitaflux.suprx vitaflux_settings.suprx)
  if(NOT EXISTS "${PAYLOAD}/${f}")
    message(FATAL_ERROR "missing ${PAYLOAD}/${f}: build the plugins first")
  endif()
endforeach()
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../VERSION" VF_VERSION)
string(STRIP "${VF_VERSION}" VF_VERSION)

add_compile_options(-std=gnu11 -Wall -Wextra -O2)
add_executable(vitaflux_installer main.c tai_cfg.c debugscreen/debugScreen.c)
target_compile_definitions(vitaflux_installer PRIVATE VF_VERSION="${VF_VERSION}")
target_link_libraries(vitaflux_installer SceDisplay_stub SceCtrl_stub ScePower_stub)

vita_create_self(eboot.bin vitaflux_installer UNSAFE)
vita_create_vpk(vitaflux_installer.vpk VFLX00001 eboot.bin
  VERSION 01.00
  NAME "vitaflux installer"
  FILE "${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/icon0.png" sce_sys/icon0.png
  FILE "${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/livearea/contents/bg.png" sce_sys/livearea/contents/bg.png
  FILE "${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/livearea/contents/startup.png" sce_sys/livearea/contents/startup.png
  FILE "${CMAKE_CURRENT_SOURCE_DIR}/sce_sys/livearea/contents/template.xml" sce_sys/livearea/contents/template.xml
  FILE "${PAYLOAD}/vitaflux.skprx" payload/vitaflux.skprx
  FILE "${PAYLOAD}/vitaflux.suprx" payload/vitaflux.suprx
  FILE "${PAYLOAD}/vitaflux_settings.suprx" payload/vitaflux_settings.suprx
)
