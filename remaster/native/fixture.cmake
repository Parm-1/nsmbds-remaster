# Synthetic DS video fixture using only the pinned external graphics modules.
add_executable(native-fixture
    "${CMAKE_CURRENT_LIST_DIR}/worker.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/fixture.cpp"
    "${VD_CORE}/hw/gfx2d.cpp"
    "${VD_CORE}/hw/gfx3d.cpp"
    "${VD_CORE}/hw/wide.cpp"
    "${VD_CORE}/ext/host/classic_feed.cpp")
target_compile_features(native-fixture PRIVATE cxx_std_17)
target_compile_options(native-fixture PRIVATE -m32 -msse4.2 -pthread)
target_link_options(native-fixture PRIVATE -m32 -pthread)
target_include_directories(native-fixture PRIVATE "${VD_CORE}" "${VD_CORE}/hw" "${VD_CORE}/platform")
