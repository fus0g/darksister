# SPDX-License-Identifier: MIT
add_executable(darksister_hello main.cpp)
set_target_properties(darksister_hello PROPERTIES OUTPUT_NAME hello)
target_link_libraries(darksister_hello PRIVATE darksister::darksister darksister_warnings)
