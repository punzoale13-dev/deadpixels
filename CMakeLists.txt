cmake_minimum_required(VERSION 3.16)
project(DeadPixels CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# raylib: usa quella di sistema se c'e', altrimenti la scarica (serve internet solo al primo build)
find_package(raylib 5.0 QUIET)
if(NOT raylib_FOUND)
  include(FetchContent)
  set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(raylib GIT_REPOSITORY https://github.com/raysan5/raylib.git GIT_TAG 5.5 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(raylib)
endif()

add_executable(deadpixels src/main.cpp src/net.cpp)
target_link_libraries(deadpixels PRIVATE raylib)
if(WIN32)
  target_link_libraries(deadpixels PRIVATE ws2_32 winhttp)
endif()

# Server relay per le stanze online (codice breve, niente port forwarding):
# va eseguito su una macchina con IP pubblico, es. un piccolo VPS.
add_executable(deadpixels-relay src/relay.cpp)
if(WIN32)
  target_link_libraries(deadpixels-relay PRIVATE ws2_32)
endif()
