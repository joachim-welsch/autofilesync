# The Xcode project: CMake cannot build C++ modules with the Xcode generator, so
# its targets compile nothing themselves. Each one hands its name to the Ninja
# tree (NinjaBuild.cmake) and lists the sources for the navigator; its scheme
# starts the program Ninja has built, so running and debugging work from Xcode.
set(AFS_NINJA_TREE ${CMAKE_SOURCE_DIR}/build CACHE PATH "Ninja build tree (Debug) the Xcode targets build in")

function(afs_xcode_sources result)
    set(sources "")
    foreach(directory IN LISTS ARGN)
        file(GLOB_RECURSE found CONFIGURE_DEPENDS
            ${directory}/*.cpp ${directory}/*.cppm ${directory}/*.mm ${directory}/*.h
            ${directory}/*.md ${directory}/*.cmake ${directory}/CMakeLists.txt)
        list(APPEND sources ${found})
    endforeach()
    set(${result} ${sources} PARENT_SCOPE)
endfunction()

# afs_xcode_ninja_target(<target> [PROGRAM <path below the Ninja tree>] DIRECTORIES <dir>...)
# Xcode starts its build scripts with its own SDK and a PATH without Homebrew;
# the Ninja tree has to see the environment this project was generated in, or a
# build from Xcode would configure it differently than one from the terminal.
function(afs_xcode_ninja_target target)
    cmake_parse_arguments(ARG "" "PROGRAM" "DIRECTORIES" ${ARGN})
    list(TRANSFORM ARG_DIRECTORIES PREPEND ${CMAKE_SOURCE_DIR}/)
    afs_xcode_sources(sources ${ARG_DIRECTORIES})
    add_custom_target(${target}
        COMMAND ${CMAKE_COMMAND} -E env --unset=SDKROOT --unset=MACOSX_DEPLOYMENT_TARGET "PATH=$ENV{PATH}"
            ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -DTREE=${AFS_NINJA_TREE} -DTARGET=${target}
            -P ${CMAKE_SOURCE_DIR}/cmake/NinjaBuild.cmake
        SOURCES ${sources}
        COMMENT "Ninja builds ${target} in ${AFS_NINJA_TREE}"
        VERBATIM)
    source_group(TREE ${CMAKE_SOURCE_DIR} FILES ${sources})
    # Xcode offers only targets that have a scheme.
    set_target_properties(${target} PROPERTIES XCODE_GENERATE_SCHEME TRUE)
    if(ARG_PROGRAM)
        set_target_properties(${target} PROPERTIES XCODE_SCHEME_EXECUTABLE ${AFS_NINJA_TREE}/${ARG_PROGRAM})
    endif()
endfunction()

afs_xcode_ninja_target(afs_core
    DIRECTORIES AFS_Core/src AFS_Core/include AFS_Core/modules AFS_Core/doc AFS_Core/cmake
        Utilities/src Utilities/modules Utilities/doc Utilities/cmake)
afs_xcode_ninja_target(autofilesync PROGRAM autofilesync.app
    DIRECTORIES AFS_Desktop/src AFS_Desktop/include AFS_Desktop/doc AFS_Desktop/cmake)
afs_xcode_ninja_target(backgroundsync PROGRAM backgroundsync DIRECTORIES backgroundsync)
afs_xcode_ninja_target(Integrationtests PROGRAM Integrationtests
    DIRECTORIES AFS_Core/test/Integrationstests Utilities/test)
afs_xcode_ninja_target(GuiTests PROGRAM GuiTests DIRECTORIES AFS_Desktop/test/GUI-Tests)

# Xcode runs the debug target with the environment Xcode itself was started in,
# so a model path published later via launchctl stays invisible until Xcode is
# restarted. Baking it into the generated scheme keeps debug runs working;
# AUTOFILESYNC_LLAMA_MODEL is read at configure time because the path is
# specific to the developer's machine.
if(DEFINED ENV{AUTOFILESYNC_LLAMA_MODEL})
    set_target_properties(autofilesync PROPERTIES
        XCODE_SCHEME_ENVIRONMENT "AUTOFILESYNC_LLAMA_MODEL=$ENV{AUTOFILESYNC_LLAMA_MODEL}")
endif()
