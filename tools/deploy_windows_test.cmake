# Several tests share an output directory and can link in parallel.
get_filename_component(output_dir "${test_exe}" DIRECTORY)
file(LOCK "${output_dir}/qt-test-deploy.lock" GUARD PROCESS TIMEOUT 120)
get_filename_component(qt_bin "${windeployqt}" DIRECTORY)
set(ENV{PATH} "${qt_bin};$ENV{PATH}")
execute_process(
    COMMAND "${windeployqt}" "${deploy_mode}" --no-compiler-runtime
        --add-plugin-types multimedia "${test_exe}"
    COMMAND_ERROR_IS_FATAL ANY
)
file(MAKE_DIRECTORY "${output_dir}/platforms")
file(COPY_FILE "${offscreen_plugin}" "${output_dir}/platforms/${offscreen_name}" ONLY_IF_DIFFERENT)
file(COPY_FILE "${qt_test_dll}" "${output_dir}/${qt_test_name}" ONLY_IF_DIFFERENT)
# Resolve plugins from the test directory even when the SDK is installed.
file(WRITE "${output_dir}/qt.conf" "[Paths]\nPrefix=.\nPlugins=.\n")
