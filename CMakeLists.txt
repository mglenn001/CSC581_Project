cmake_minimum_required(VERSION 3.10)

project(CSC481GameEngine)

set(CMAKE_CXX_STANDARD 17)

# SDL
find_package(SDL3 REQUIRED)
find_package(SDL3_image REQUIRED)
 
# ZeroMQ
find_package(PkgConfig REQUIRED)
pkg_check_modules(ZMQ REQUIRED libzmq)
 
# cppzmq (the C++ header zmq.hpp)
find_path(CPPZMQ_INCLUDE_DIR zmq.hpp)
 
if(NOT CPPZMQ_INCLUDE_DIR)
    message(FATAL_ERROR "cppzmq not found")
endif()

# Space Invaders standalone single-player game
add_executable(
    space_invaders
    src/space_invaders.cpp
    src/Entity.cpp
    src/Physics.cpp
    src/Input.cpp
    src/Collision.cpp
    src/Scaling.cpp
    src/Timeline.cpp
)

target_include_directories(
    space_invaders
    PRIVATE
    ${CPPZMQ_INCLUDE_DIR}
    ${ZMQ_INCLUDE_DIRS}
)

target_link_directories(
    space_invaders
    PRIVATE
    ${ZMQ_LIBRARY_DIRS}
)

target_link_libraries(
    space_invaders
    PRIVATE
    SDL3::SDL3
    SDL3_image::SDL3_image
)

# Bubble Shooter standalone single-player game
add_executable(
    bubble_shooter
    src/bubble_shooter.cpp
    src/Entity.cpp
    src/Physics.cpp
    src/Input.cpp
    src/Collision.cpp
    src/Scaling.cpp
    src/Timeline.cpp
)

target_include_directories(
    bubble_shooter
    PRIVATE
    ${CPPZMQ_INCLUDE_DIR}
    ${ZMQ_INCLUDE_DIRS}
)

target_link_directories(
    bubble_shooter
    PRIVATE
    ${ZMQ_LIBRARY_DIRS}
)

target_link_libraries(
    bubble_shooter
    PRIVATE
    SDL3::SDL3
    SDL3_image::SDL3_image
)
 
# Bogrunner (platformer) multi-player game
add_executable(
    main
    src/main.cpp
    src/Entity.cpp
    src/Physics.cpp
    src/Input.cpp
    src/Collision.cpp
    src/Scaling.cpp
    src/Timeline.cpp
    src/Networking.cpp
)

target_include_directories(
    main
    PRIVATE
    ${CPPZMQ_INCLUDE_DIR}
    ${ZMQ_INCLUDE_DIRS}
)
 
target_link_directories(
    main
    PRIVATE
    ${ZMQ_LIBRARY_DIRS}
)

target_link_libraries(
    main
    PRIVATE
    SDL3::SDL3
    SDL3_image::SDL3_image
    ${ZMQ_LIBRARIES}
)

# Headless server (no SDL window)
add_executable(
    server
    src/server.cpp
)
 
target_include_directories(
    server
    PRIVATE
    ${CPPZMQ_INCLUDE_DIR}
    ${ZMQ_INCLUDE_DIRS}
)
 
target_link_directories(
    server
    PRIVATE
    ${ZMQ_LIBRARY_DIRS}
)
 
target_link_libraries(
    server
    PRIVATE
    ${ZMQ_LIBRARIES}
)