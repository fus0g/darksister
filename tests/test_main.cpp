// SPDX-License-Identifier: MIT
// Test runner: executes every group and reports the failure count.
import std;

int failures = 0;

void runUtilTests();
void runUiTests();

int main() {
    runUtilTests();
    runUiTests();
    if (failures == 0) std::println("all tests passed");
    return failures == 0 ? 0 : 1;
}
