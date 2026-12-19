# Script behind the targets of the Xcode project (XcodeNinja.cmake):
#   cmake -DSOURCE_DIR=<repository> -DTREE=<Ninja tree> -DTARGET=<target> -P NinjaBuild.cmake
# Builds one target in the Ninja tree. The tree is configured first when it does
# not exist yet or was configured without the tests, which the targets
# Integrationtests and GuiTests need.
set(tests_configured "")
if(EXISTS ${TREE}/CMakeCache.txt)
    file(STRINGS ${TREE}/CMakeCache.txt tests_configured REGEX "^AFS_BUILD_TESTS:BOOL=ON$")
endif()
if(NOT tests_configured)
    execute_process(
        COMMAND ${CMAKE_COMMAND} -S ${SOURCE_DIR} -B ${TREE} -G Ninja -DCMAKE_BUILD_TYPE=Debug -DAFS_BUILD_TESTS=ON
        COMMAND_ERROR_IS_FATAL ANY)
endif()
execute_process(COMMAND ${CMAKE_COMMAND} --build ${TREE} --target ${TARGET} COMMAND_ERROR_IS_FATAL ANY)
