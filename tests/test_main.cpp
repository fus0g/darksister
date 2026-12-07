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

int main() {
    runUtilTests();
    runUiTests();
    runRasterTests();
    runBidiTests();
    runShapeTests();
    runPathTests();
    runX11Tests();
    runComposeTests();
    if (failures == 0) std::println("all tests passed");
    return failures == 0 ? 0 : 1;
}
