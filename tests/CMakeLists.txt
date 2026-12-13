# SPDX-License-Identifier: MIT
add_executable(darksister_tests test_main.cpp test_util.cpp test_ui.cpp test_raster.cpp test_bidi.cpp test_shape.cpp test_path.cpp test_x11.cpp test_compose.cpp test_layout.cpp test_damage.cpp test_terminal.cpp test_text.cpp test_markdown.cpp test_widgets.cpp test_dialog.cpp test_controls.cpp test_panels.cpp test_splits.cpp test_filetree.cpp test_codeview.cpp test_tex.cpp test_spell.cpp test_git.cpp test_update.cpp test_pdfmarks.cpp test_lsp.cpp)
target_compile_definitions(darksister_tests PRIVATE DARKSISTER_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
target_link_libraries(darksister_tests PRIVATE darksister::darksister darksister_warnings)
add_test(NAME darksister_tests COMMAND darksister_tests)
