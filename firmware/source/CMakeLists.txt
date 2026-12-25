cmake_minimum_required(VERSION 3.16)

# This allows building development and production configs side by side,
# without having them influence each other.
set(SDKCONFIG "${CMAKE_BINARY_DIR}/sdkconfig")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Force Ninja to use response files so command lines stay under the Windows limit
set(CMAKE_NINJA_FORCE_RESPONSE_FILE ON CACHE INTERNAL "")

project(TonexController)
