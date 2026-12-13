// SPDX-License-Identifier: MIT
// Test runner: executes every group and reports the failure count.
import std;

int failures = 0;

void runUtilTests();
void runUiTests();
void runRasterTests();
void runBidiTests();
void runShapeTests();
void runPathTests();
void runX11Tests();
void runComposeTests();
void runLayoutTests();
void runDamageTests();
void runTerminalTests();
void runTextTests();
void runMarkdownTests();
void runWidgetTests();
void runDialogTests();
void runControlsTests();
void runPanelTests();
void runSplitTests();
void runFileTreeTests();
void runCodeViewTests();
void runTexTests();
void runSpellTests();
void runLspTests();
void runGitTests();
void runUpdateTests();
void runPdfMarksTests();

int main() {
    runUtilTests();
    runUiTests();
    runRasterTests();
    runBidiTests();
    runShapeTests();
    runPathTests();
    runX11Tests();
    runComposeTests();
    runLayoutTests();
    runDamageTests();
    runTerminalTests();
    runTextTests();
    runMarkdownTests();
    runWidgetTests();
    runDialogTests();
    runControlsTests();
    runPanelTests();
    runSplitTests();
    runFileTreeTests();
    runCodeViewTests();
    runTexTests();
    runSpellTests();
    runLspTests();
    runGitTests();
    runUpdateTests();
    runPdfMarksTests();
    if (failures == 0) std::println("all tests passed");
    return failures == 0 ? 0 : 1;
}
