# SPDX-License-Identifier: MIT
add_executable(darksister_tests test_main.cpp test_util.cpp test_ui.cpp test_raster.cpp)
target_link_libraries(darksister_tests PRIVATE darksister::darksister darksister_warnings)
add_test(NAME darksister_tests COMMAND darksister_tests)
