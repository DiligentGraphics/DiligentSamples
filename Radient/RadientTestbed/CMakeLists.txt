cmake_minimum_required (VERSION 3.10)

project(RadientTestbed CXX)

add_sample_app(RadientTestbed
    IDE_FOLDER 
        DiligentSamples/Radient
    SOURCES
        src/HierarchyCubesScene.cpp
        src/RadientTestbed.cpp
    INCLUDES
        src/RadientTestScene.hpp
        src/RadientTestbed.hpp
)

target_link_libraries(RadientTestbed
PRIVATE
    Radient
)
