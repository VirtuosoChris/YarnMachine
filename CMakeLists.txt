cmake_minimum_required(VERSION 3.18)
project(YarnMachine)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Allow that we might have already built our dependency elsewhere, eg. a depends monolith lib in a game engine
if(NOT TARGET spb-protoc)
    add_subdirectory(depends/simple-protobuf)
endif()

add_library(YarnMachineLib
    yarn_vm.h
    yarn_vm.cpp
    yarn_vm_serializable_state.h
    yarn_instructions.cpp
    yarn_line_database.h
    yarn_line_database.cpp
    yarn_markup.h
    yarn_markup.cpp
    yarn_dialogue_runner.h
    yarn_dialogue_runner.cpp
    yarn_saliency.cpp
	yarn_spinner.proto
)

spb_protobuf_generate(TARGET YarnMachineLib)

# workaround for an unreachable code warning-as-error in the dependency
if(MSVC)
    target_compile_options(spb-protoc PRIVATE /WX-)
endif()

target_include_directories(YarnMachineLib
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
		${CMAKE_CURRENT_SOURCE_DIR}/depends
		${CMAKE_CURRENT_BINARY_DIR}	# generated pb header goes here
)

option(YARN_SERIALIZATION_JSON "Build with JSON Serialization Functionality?" ON)
option(BUILD_TEST "Build Test Program" ON)

if(YARN_SERIALIZATION_JSON)
    target_compile_definitions(YarnMachineLib PUBLIC YARN_SERIALIZATION_JSON)
endif()

if(BUILD_TEST)
    add_executable(YarnTest demo.cpp)
    target_link_libraries(YarnTest YarnMachineLib)

    if(CMAKE_GENERATOR MATCHES "Visual Studio")
        set_property(TARGET YarnTest PROPERTY VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()
endif()
