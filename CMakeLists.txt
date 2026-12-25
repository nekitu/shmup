cmake_minimum_required(VERSION 3.10)
project(shmup)

set(CMAKE_CXX_FLAGS  "${CMAKE_CXX_FLAGS}")
add_definitions(-DSDL_MAIN_HANDLED -DOpenGL_GL_PREFERENCE=GLVND)

if(WIN32)
      link_libraries("shlwapi"  "Ws2_32" "Wininet" "dbghelp"
      "user32" "gdi32" "ole32" "oleaut32"  "uuid" "opengl32")
endif(WIN32)

if(LINUX)
      link_libraries("X11"
      "Xi" "dl" "pthread" "Xext" "GL" "GLU")
endif(LINUX)

if(APPLE)
      link_libraries("dl" "ForceFeedback.framework" "CoreVideo.framework" "Cocoa.framework"
      "IOKit.framework" "Carbon.framework" "CoreAudio.framework" "AudioToolbox.framework" "OpenGL.framework")
endif(APPLE)

set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_DEBUG ${CMAKE_BINARY_DIR}/../bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_DEBUG ${CMAKE_BINARY_DIR}/../bin)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG ${CMAKE_BINARY_DIR}/../bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_RELEASE ${CMAKE_BINARY_DIR}/../bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_RELEASE ${CMAKE_BINARY_DIR}/../bin)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CMAKE_BINARY_DIR}/../bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_RELWITHDEBINFO ${CMAKE_BINARY_DIR}/../bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_RELWITHDEBINFO ${CMAKE_BINARY_DIR}/../bin)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO ${CMAKE_BINARY_DIR}/../bin)

if(WIN32)
      set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /std:c++17")
else(WIN32)
      set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}-fPIC -std=c++17")
      set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -fPIC")
endif(WIN32)

link_directories(${CMAKE_BINARY_DIR}/lib ${CMAKE_BINARY_DIR}/../bin)

# bundled third-party projects may still declare minimums below what modern
# CMake supports, so raise the policy floor just for them
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
add_subdirectory(libs)
unset(CMAKE_POLICY_VERSION_MINIMUM)

add_subdirectory(src)