cmake_minimum_required(VERSION 3.20)
project(StageControl LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Multimedia Sql)
find_package(OpenCV REQUIRED COMPONENTS core imgproc imgcodecs videoio objdetect)

add_executable(stage_control
    src/main.cpp
)
target_include_directories(stage_control PRIVATE ${OpenCV_INCLUDE_DIRS})
target_link_libraries(stage_control PRIVATE
    Qt6::Widgets Qt6::Multimedia Qt6::Sql
    ${OpenCV_LIBS}
)
