# SPDX-License-Identifier: MIT
add_executable(darksister_edit main.cpp)
set_target_properties(darksister_edit PROPERTIES OUTPUT_NAME edit)
target_link_libraries(darksister_edit PRIVATE darksister::darksister darksister_warnings)
