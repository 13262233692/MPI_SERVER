cmake_minimum_required(VERSION 3.15)
project(VTKPostProcessor VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

include_directories(${CMAKE_SOURCE_DIR}/include)

option(BUILD_TESTS "Build tests" OFF)
option(USE_SYSTEM_VTK "Use system VTK" ON)
option(USE_SYSTEM_CROW "Use system Crow" ON)

find_package(Threads REQUIRED)

find_package(VTK QUIET)
if(NOT VTK_FOUND)
    message(WARNING "System VTK not found, will use built-in minimal VTK parser")
    set(USE_SYSTEM_VTK OFF)
endif()

if(USE_SYSTEM_VTK)
    include(${VTK_USE_FILE})
    add_definitions(-DUSE_SYSTEM_VTK)
endif()

set(SOURCES
    src/main.cpp
    src/vtk_parser.cpp
    src/spatial_index.cpp
    src/rest_server.cpp
    src/interpolator.cpp
    src/config.cpp
    src/logger.cpp
)

set(HEADERS
    include/vtk_parser.h
    include/spatial_index.h
    include/rest_server.h
    include/interpolator.h
    include/config.h
    include/logger.h
    include/common.h
)

add_executable(vtk_post_processor ${SOURCES} ${HEADERS})

target_link_libraries(vtk_post_processor PRIVATE Threads::Threads)

if(USE_SYSTEM_VTK)
    target_link_libraries(vtk_post_processor PRIVATE ${VTK_LIBRARIES})
endif()

if(UNIX)
    target_link_libraries(vtk_post_processor PRIVATE dl)
endif()

install(TARGETS vtk_post_processor DESTINATION bin)

if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
