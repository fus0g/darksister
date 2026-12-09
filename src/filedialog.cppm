// SPDX-License-Identifier: MIT
// darksister.filedialog - the desktop's own file chooser (zenity, or kdialog under KDE) run as a child process, so the program
// shows the dialog the user knows without linking a toolkit. The dialog runs while the program keeps drawing: start() it,
// watch fd() with Window::watch, and call poll() until it reports an answer.
export module darksister.filedialog;
import std;
import darksister.process;

export namespace darksister {

enum class FileDialogKind { OpenFile, OpenFolder, SaveFile };

class FileDialog {
public:
    // Is zenity or kdialog installed?
    static bool available();
    // Opens the dialog; false when no chooser is installed or it could not be started.
    bool start(FileDialogKind kind, const std::string& title, const std::string& startPath = {});
    bool active() const { return proc_ != nullptr; }
    // File descriptor to watch while the dialog is open (-1 when none).
    int fd() const { return proc_ ? proc_->outFd() : -1; }
    // Call when fd() is readable, or regularly: collects the output. Returns true once the dialog is closed; `result` is then the
    // chosen path or empty when it was cancelled.
    bool poll(std::string& result);
    // Cancels a dialog that is still open.
    void cancel();

private:
    std::unique_ptr<Process> proc_;
    std::string out_;
};

}  // namespace darksister
