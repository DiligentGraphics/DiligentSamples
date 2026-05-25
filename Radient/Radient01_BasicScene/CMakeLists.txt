cmake_minimum_required (VERSION 3.10)

project(Radient01_BasicScene CXX)

add_sample_app(Radient01_BasicScene
    IDE_FOLDER 
        DiligentSamples/Radient
    SOURCES
        src/Radient01_BasicScene.cpp
    INCLUDES
        src/Radient01_BasicScene.hpp
    ASSETS
        assets/Box/BoxTextured.gltf
        assets/Box/BoxTextured0.bin
        assets/Box/CesiumLogoFlat.png
)

target_link_libraries(Radient01_BasicScene
PRIVATE
    Radient
)
