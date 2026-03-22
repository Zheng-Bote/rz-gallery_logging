# SPDX-FileComment: Centralized Event Logging Service for rz-gallery.
# SPDX-FileType: SOURCE
# SPDX-FileContributor: ZHENG Robert
# SPDX-FileCopyrightText: 2026 ZHENG Robert
# SPDX-License-Identifier: Apache-2.0
#
# @.cursor/rules/file-header.mdc backend/services/logging/CMakeLists.txt
# @brief Build configuration for the rz-gallery Logging Service.
# @version 1.2.0
# @date 2026-03-22
#
# @author ZHENG Robert (robert@hase-zheng.net)
# @copyright Copyright (c) 2026 ZHENG Robert
#
# @license Apache-2.0

cmake_minimum_required(VERSION 3.28)
project(log_svc LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

# Crow
set(CROW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CROW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
  Crow
  GIT_REPOSITORY https://github.com/CrowCpp/Crow.git
  GIT_TAG v1.2.0
)
FetchContent_MakeAvailable(Crow)

find_package(PostgreSQL REQUIRED)
find_package(Threads REQUIRED)

# libpqxx
FetchContent_Declare(
  libpqxx
  GIT_REPOSITORY https://github.com/jtv/libpqxx.git
  GIT_TAG 7.9.2
)
FetchContent_MakeAvailable(libpqxx)

# Asio for common/logging
FetchContent_Declare(
  asio
  GIT_REPOSITORY https://github.com/chriskohlhoff/asio.git
  GIT_TAG asio-1-30-2
)
FetchContent_GetProperties(asio)
if(NOT asio_POPULATED)
  FetchContent_Populate(asio)
endif()
set(ASIO_INCLUDE_DIR "${asio_SOURCE_DIR}/asio/include" CACHE PATH "Asio headers" FORCE)

# Common Submodule
add_subdirectory(../../libs/common libs/common)

add_executable(log_svc main.cpp)
target_link_libraries(log_svc PRIVATE Crow::Crow libpqxx common)
target_include_directories(log_svc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
