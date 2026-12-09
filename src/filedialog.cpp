// SPDX-License-Identifier: MIT
// filedialog - implementation of module darksister.filedialog.
module darksister.filedialog;
import std;
import darksister.process;

namespace darksister {

bool FileDialog::available() { return findExecutable("zenity") || findExecutable("kdialog"); }

bool FileDialog::start(FileDialogKind kind, const std::string& title, const std::string& startPath) {
    if (proc_) return false;
    ProcessOptions o;
    o.mergeStderr = false;
    if (findExecutable("zenity")) {
        o.argv = {"zenity", "--file-selection", "--title=" + title};
        if (kind == FileDialogKind::OpenFolder) o.argv.push_back("--directory");
        if (kind == FileDialogKind::SaveFile) { o.argv.push_back("--save"); o.argv.push_back("--confirm-overwrite"); }
        if (!startPath.empty()) o.argv.push_back("--filename=" + startPath);
    } else if (findExecutable("kdialog")) {
        const char* verb = kind == FileDialogKind::OpenFolder ? "--getexistingdirectory" : kind == FileDialogKind::SaveFile ? "--getsavefilename" : "--getopenfilename";
        o.argv = {"kdialog", "--title", title, verb, startPath.empty() ? std::string(".") : startPath};
    } else return false;
    auto p = std::make_unique<Process>();
    if (!p->start(o)) return false;
    proc_ = std::move(p);
    out_.clear();
    return true;
}

bool FileDialog::poll(std::string& result) {
    if (!proc_) return false;
    std::string chunk;
    long n;
    while ((n = proc_->read(chunk)) > 0) { out_ += chunk; chunk.clear(); }
    if (n < 0) return false;   // nothing more yet
    // end of output: the dialog is closed
    const auto code = proc_->tryWait();
    if (!code) return false;
    result = *code == 0 ? out_ : std::string();
    while (!result.empty() && (result.back() == '\n' || result.back() == '\r')) result.pop_back();
    proc_.reset();
    return true;
}

void FileDialog::cancel() {
    if (proc_) { proc_->terminate(true); proc_.reset(); }
}

}  // namespace darksister
