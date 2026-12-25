# to the root binary directory of the project as ${HELLO_BINARY_DIR}.
cmake_minimum_required(VERSION 3.10)
include(../CMakeUtils.cmake)

add_source_group(src ./ SRCS)
add_source_group(engine ./engine ENGINE_SRCS)
add_source_group(engine/resources ./engine/resources ENGINE_RES_SRCS)
add_source_group(editor ./editor EDITOR_SRCS)
add_source_group(binpack ../libs/binpack BINPACK_SRCS)
add_source_group(lua ../libs/lua LUA_SRCS)
add_source_group(horus ../libs/horus_ui/src HORUS_SRCS)

list(REMOVE_ITEM LUA_SRCS ${CMAKE_CURRENT_SOURCE_DIR}/../libs/lua/onelua.c)
list(REMOVE_ITEM LUA_SRCS ${CMAKE_CURRENT_SOURCE_DIR}/../libs/lua/lua.c)
list(REMOVE_ITEM HORUS_SRCS ${CMAKE_CURRENT_SOURCE_DIR}/../libs/horus_ui/src/demo.cpp)

set(HORUS_BACKEND_SRCS
	../libs/horus_ui/backends/opengl_graphics.cpp
	../libs/horus_ui/backends/json_theme_loader.cpp
	../libs/horus_ui/backends/json_docking_state.cpp
	../libs/horus_ui/backends/stdio_fileio.cpp
	../libs/horus_ui/backends/utfcpp.cpp
	../libs/horus_ui/backends/stb_rectpack.cpp
)

add_executable(shmup ${SRCS} ${BINPACK_SRCS} ${ENGINE_SRCS} ${ENGINE_RES_SRCS} ${EDITOR_SRCS} ${HORUS_SRCS} ${HORUS_BACKEND_SRCS} ${LUAINTF_SRCS} ${LUA_SRCS})

target_compile_definitions(shmup PRIVATE HUI_STATIC)

target_include_directories(shmup PUBLIC
	./
	./engine
	../libs/horus_ui/include
	../libs/horus_ui/src
	../libs/horus_ui/backends
	../libs/horus_ui/examples/libs
	../libs/sdl/include
	../libs/sdlmixer/include
	../libs/glew/include
	../libs/jsoncpp/include
	../libs/stb
	../libs/utfcpp/source
	../libs/lua
	../libs/luaintf
	../libs/spdlog/include
	../libs)

target_link_directories(shmup PUBLIC ${CMAKE_BINARY_DIR}/bin)
target_link_directories(shmup PUBLIC ${CMAKE_BINARY_DIR}/bin/${CMAKE_BUILD_TYPE})

if (LINUX)

find_package(GTK REQUIRED)
find_package(PkgConfig)
pkg_check_modules(GTK "gtk+-3.0")
target_link_libraries(shmup ${GTK_LIBRARIES})
add_definitions(${GTK_CFLAGS} ${GTK_CFLAGS_OTHER} -DMAKE_LIB)

target_compile_options(shmup PRIVATE -Werror=return-type)
target_link_libraries(shmup stdc++fs)

if(CMAKE_BUILD_TYPE MATCHES Debug)
	target_link_libraries(shmup libSDL2-2.0d.so libSDL2_mixer-2.0d.so libGLEWd.a libjsoncpp.a libGL.so libspdlogd.so)
else(CMAKE_BUILD_TYPE MATCHES Debug)
	target_link_libraries(shmup libSDL2-2.0.so libSDL2_mixer-2.0.so libGLEW.so libjsoncpp.so libGL.so libspdlog.so)
endif(CMAKE_BUILD_TYPE MATCHES Debug)

endif(LINUX)

if (WIN32)
	target_link_libraries(shmup debug SDL2d optimized SDL2)
	target_link_libraries(shmup debug SDL2_mixerd optimized SDL2_mixer)
	target_link_libraries(shmup debug libGLEW32d optimized libGLEW32)
	target_link_libraries(shmup debug jsoncpp_static optimized jsoncpp_static)
	target_link_libraries(shmup debug spdlogd optimized spdlog)
	set_property(TARGET shmup PROPERTY VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/bin")
endif(WIN32)

set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT shmup)