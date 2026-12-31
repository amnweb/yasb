# The folder with Qt's DLLs
set(TEST_PATH "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")

# Each tst_<name>.cpp in these folders is a program of its own, so ctest runs them at the same time
file(GLOB_RECURSE YASB_TESTS CONFIGURE_DEPENDS tst_*.cpp)
foreach(FILE ${YASB_TESTS})
    get_filename_component(TEST ${FILE} NAME_WE)
    get_filename_component(FOLDER ${FILE} DIRECTORY)
    string(REGEX REPLACE "^tst_" "" NAME ${TEST})
    add_executable(${TEST} ${FILE} support/testing.h)
    # Not beside the programs. These use Qt from where it is installed, which has the plugin that needs no screen.
    set_target_properties(${TEST} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
    target_include_directories(${TEST} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(${TEST} PRIVATE yasb_core yasb_test_dependencies)
    target_precompile_headers(${TEST} REUSE_FROM yasb_core)
    # Small files, as there are many tests. Only the debug build has what a debugger needs.
    target_link_options(${TEST} PRIVATE /INCREMENTAL:NO $<$<CONFIG:RelWithDebInfo>:/DEBUG:NONE>)
    # The files beside the test
    target_compile_definitions(${TEST} PRIVATE TEST_DATA="${FOLDER}"
        YASB_REPOSITORY="${PROJECT_SOURCE_DIR}")
    # Without a console, such as in ctest, Qt would write to the debugger only
    set(TEST_ENVIRONMENT "QT_FORCE_STDERR_LOGGING=1")
    if(NAME STREQUAL "widgets")
        # The longest one, as it shows every widget
        foreach(PART RANGE 3)
            add_test(NAME widgets_${PART} COMMAND ${TEST})
            set_tests_properties(widgets_${PART} PROPERTIES TIMEOUT 60 ENVIRONMENT_MODIFICATION "${TEST_PATH}"
                ENVIRONMENT "${TEST_ENVIRONMENT};YASB_TEST_PARTS=4;YASB_TEST_PART=${PART}")
        endforeach()
        continue()
    endif()
    add_test(NAME ${NAME} COMMAND ${TEST})
    set_tests_properties(${NAME} PROPERTIES TIMEOUT 60 ENVIRONMENT "${TEST_ENVIRONMENT}"
        ENVIRONMENT_MODIFICATION "${TEST_PATH}")
endforeach()

# Qt's own check of every QML file. Any warning fails it. It takes the longest, so it starts first.
file(GLOB_RECURSE YASB_QML_FILES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/src/qml/*.qml)
add_test(NAME qmllint COMMAND Qt6::qmllint --ignore-settings --max-warnings 0
    -I ${PROJECT_SOURCE_DIR}/src/qml -I ${PROJECT_SOURCE_DIR}/src/qml_types/contract ${YASB_QML_FILES})
set_tests_properties(qmllint PROPERTIES TIMEOUT 120 COST 100)

# With the heap of the real programs, as one of its tests damages it
target_sources(tst_app PRIVATE ${PROJECT_SOURCE_DIR}/src/assets/yasb.manifest)
target_sources(tst_cli PRIVATE ${PROJECT_SOURCE_DIR}/src/cli/table.cpp)
target_sources(tst_addons_cli PRIVATE ${PROJECT_SOURCE_DIR}/src/cli/table.cpp ${PROJECT_SOURCE_DIR}/src/cli/addons.cpp
    ${PROJECT_SOURCE_DIR}/src/cli/console.cpp)
target_sources(tst_cloud_cli PRIVATE ${PROJECT_SOURCE_DIR}/src/cli/table.cpp ${PROJECT_SOURCE_DIR}/src/cli/cloud.cpp
    ${PROJECT_SOURCE_DIR}/src/cli/console.cpp)
target_sources(tst_update_cli PRIVATE ${PROJECT_SOURCE_DIR}/src/cli/table.cpp ${PROJECT_SOURCE_DIR}/src/cli/update.cpp
    ${PROJECT_SOURCE_DIR}/src/cli/console.cpp)
# It starts copies of itself, which need no console window
set_target_properties(tst_updater PROPERTIES WIN32_EXECUTABLE ON)
target_compile_definitions(tst_contract PRIVATE
    TEST_CONTRACT="${PROJECT_SOURCE_DIR}/src/qml_types/contract/Yasb/plugins.qmltypes")
