# A lab app for the Waveshare ESP32-S3-Touch-AMOLED-1.75C (apps/README.md).
cmake_minimum_required(VERSION 3.22)

# The lab's shared components (components/README.md).
set(EXTRA_COMPONENT_DIRS ${CMAKE_CURRENT_LIST_DIR}/../../components)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(_template)
