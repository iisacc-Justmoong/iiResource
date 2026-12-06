cmake_minimum_required(VERSION 3.24)
project(iiResource VERSION 0.1.0 LANGUAGES CXX)
include(./cmake/ModuleImports.cmake)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(CTest)
option(IIRESOURCE_BUILD_TESTS "Build iiResource contract tests" ${PROJECT_IS_TOP_LEVEL})
find_package(iiSDKCore CONFIG REQUIRED COMPONENTS Contracts)

add_library(iiResource STATIC src/iiResource/Resource.cpp src/iiResource/Resource.h
    src/iiResource/ResourceOperations.cpp src/iiResource/ResourceOperations.h)
add_library(iiResource::iiResource ALIAS iiResource)
target_link_libraries(iiResource PRIVATE iiSDKCore::Contracts)
target_compile_features(iiResource PUBLIC cxx_std_23)
target_include_directories(iiResource PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>" "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")
set_target_properties(iiResource PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)

add_library(iiResourceC SHARED src/iiResource/ResourceC.cpp src/iiResource/ResourceC.h
    src/iiResource/ResourceOperationsC.cpp src/iiResource/ResourceOperationsC.h)
add_library(iiResource::C ALIAS iiResourceC)
target_link_libraries(iiResourceC PRIVATE iiResource)
target_include_directories(iiResourceC PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>" "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")
set_target_properties(iiResourceC PROPERTIES EXPORT_NAME C WINDOWS_EXPORT_ALL_SYMBOLS ON CXX_EXTENSIONS OFF)

if(BUILD_TESTING AND IIRESOURCE_BUILD_TESTS)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    find_package(Threads REQUIRED)
    add_executable(iiResourceTests tests/resource.cpp)
    target_link_libraries(iiResourceTests PRIVATE iiResource)
    add_test(NAME iiResource.contract COMMAND iiResourceTests)
    add_executable(iiResourceOperationsTests tests/operations.cpp)
    target_link_libraries(iiResourceOperationsTests PRIVATE iiResource Threads::Threads)
    add_test(NAME iiResource.operations COMMAND iiResourceOperationsTests)
    add_executable(iiResourceSelectedPurgeTests tests/selected_purge.cpp)
    target_link_libraries(iiResourceSelectedPurgeTests PRIVATE iiResource)
    add_test(NAME iiResource.selected_purge COMMAND iiResourceSelectedPurgeTests)
    add_executable(iiResourceSelectedPurgeCTests tests/selected_purge_c.cpp)
    target_link_libraries(iiResourceSelectedPurgeCTests PRIVATE iiResource::C)
    add_test(NAME iiResource.selected_purge_c COMMAND iiResourceSelectedPurgeCTests)
    add_test(NAME iiResource.selected_purge_python COMMAND "${CMAKE_COMMAND}" -E env "PYTHONPATH=${CMAKE_CURRENT_SOURCE_DIR}/src/python"
        "IIRESOURCE_LIBRARY=$<TARGET_FILE:iiResourceC>" "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/selected_purge_python.py")
    add_executable(iiResourceOperationsCTests tests/operations_c.cpp)
    target_link_libraries(iiResourceOperationsCTests PRIVATE iiResource::C)
    add_test(NAME iiResource.operations_c COMMAND iiResourceOperationsCTests)
    add_test(NAME iiResource.python COMMAND "${CMAKE_COMMAND}" -E env "PYTHONPATH=${CMAKE_CURRENT_SOURCE_DIR}/src/python"
        "IIRESOURCE_LIBRARY=$<TARGET_FILE:iiResourceC>" "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/python_api.py")
    add_test(NAME iiResource.operations_python COMMAND "${CMAKE_COMMAND}" -E env "PYTHONPATH=${CMAKE_CURRENT_SOURCE_DIR}/src/python"
        "IIRESOURCE_LIBRARY=$<TARGET_FILE:iiResourceC>" "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/operations_python.py")
    add_test(NAME iiResource.installed_consumer COMMAND "${CMAKE_COMMAND}"
        "-DROOT=${CMAKE_CURRENT_SOURCE_DIR}" "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}"
        "-DPYTHON=${Python3_EXECUTABLE}" "-DCONFIG=$<CONFIG>" "-DLIBDIR=${CMAKE_INSTALL_LIBDIR}"
        "-DCORE_DIR=${iiSDKCore_DIR}"
        "-DSUFFIX=${CMAKE_EXECUTABLE_SUFFIX}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/installed_consumer.cmake")
    set_tests_properties(iiResource.installed_consumer PROPERTIES TIMEOUT 600)
endif()

install(TARGETS iiResource iiResourceC EXPORT iiResourceTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES src/iiResource/Resource.h src/iiResource/ResourceC.h src/iiResource/ResourceOperations.h
    src/iiResource/ResourceOperationsC.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/iiResource)
install(FILES src/python/iiresource.py DESTINATION ${CMAKE_INSTALL_LIBDIR}/python)
install(EXPORT iiResourceTargets NAMESPACE iiResource:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/iiResource)
configure_package_config_file(cmake/iiResourceConfig.cmake.in "${CMAKE_CURRENT_BINARY_DIR}/iiResourceConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/iiResource)
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/iiResourceConfigVersion.cmake"
    VERSION ${PROJECT_VERSION} COMPATIBILITY SameMajorVersion)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/iiResourceConfig.cmake" "${CMAKE_CURRENT_BINARY_DIR}/iiResourceConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/iiResource)
