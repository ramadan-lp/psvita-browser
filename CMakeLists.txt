cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
  else()
    message(FATAL_ERROR "Please define VITASDK to point to your SDK path!")
  endif()
endif()

project(vita_browser LANGUAGES C CXX)
include("${VITASDK}/share/vita.cmake" REQUIRED)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(VITA_APP_NAME "VitaBrowser")
set(VITA_TITLEID  "VBRW00001")
set(VITA_VERSION  "01.00")

find_package(SDL2 REQUIRED)
find_package(CURL REQUIRED)

# SDL2_ttf and freetype via pkg-config or direct libraries in VitaSDK
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2_TTF REQUIRED SDL2_ttf)

add_executable(${PROJECT_NAME}
  src/main.cpp
  src/net.cpp
  src/html.cpp
  src/browser_ui.cpp
)

target_include_directories(${PROJECT_NAME} PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${SDL2_INCLUDE_DIRS}
  ${SDL2_TTF_INCLUDE_DIRS}
  ${CURL_INCLUDE_DIRS}
)

target_compile_options(${PROJECT_NAME} PRIVATE -pthread)
target_link_options(${PROJECT_NAME} PRIVATE -pthread)
target_link_libraries(${PROJECT_NAME}
  ${SDL2_TTF_LIBRARIES}
  ${SDL2_LIBRARIES}
  ${CURL_LIBRARIES}
  SceNet_stub
  SceNetCtl_stub
  SceSysmodule_stub
  SceCtrl_stub
  SceTouch_stub
  SceDisplay_stub
  SceGxm_stub
  SceCommonDialog_stub
  SceIme_stub
  SceAppUtil_stub
  ScePower_stub
  m
  pthread
)

vita_create_self(${PROJECT_NAME}.self ${PROJECT_NAME})

vita_create_vpk(${PROJECT_NAME}.vpk ${VITA_TITLEID} ${PROJECT_NAME}.self
  VERSION ${VITA_VERSION}
  NAME ${VITA_APP_NAME}
  FILE assets/cacert.pem data/cacert.pem
  FILE assets/font.ttf data/font.ttf
)
