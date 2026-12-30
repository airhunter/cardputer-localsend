#include "storage.h"
#include "i18n.h"
#include <SD.h>
#include <algorithm>
#include <cerrno>
#include <dirent.h>
#include <memory>
#include <sys/stat.h>

namespace ls {
string collectFiles(const string& base, PathList& names, Batch& batch, bool (*cancel)()) {
    // 下一级目录追加到卡上的队尾，不递归持有文件句柄，也不在 RAM 中积累目录。
    auto visit = [&](const string& relative, bool& folder) -> const char* {
        if (cancel && cancel()) return txt::SendCancelled();
        auto depth = std::count(relative.begin(),relative.end(),'/');
        if (relative.size() > maxPath || depth > int(maxDepth)) return txt::PathLimit();
        if (!validPath(relative)) return txt::BadName();
        struct stat st{};
        if (stat((mountPoint+base+relative).c_str(), &st)) return txt::ReadFailed();
        folder = S_ISDIR(st.st_mode);
        if (folder) return depth >= int(maxDepth) ? txt::PathLimit() : nullptr;
        if (!S_ISREG(st.st_mode) || st.st_size < 0 || uint64_t(st.st_size) > maxFile) return txt::ReadFailed();
        if (!batch.files.append({std::to_string(batch.files.size()+1),relative,uint32_t(st.st_size),{}, {}}))
            return batch.files.good() ? txt::BadName() : txt::TempError();
        return nullptr;
    };
    for (size_t i=0; i<names.slots(); ++i) {
        string name;
        if (!names.read(i,name)) return txt::TempError();
        if (name.empty()) continue;
        bool folder = false;
        if (const char* error = visit(name,folder)) return error;
        if (!folder) continue;
        string prefix = name + "/";
        std::unique_ptr<DIR, decltype(&closedir)> dir(opendir((mountPoint+base+prefix).c_str()),closedir);
        if (!dir) return txt::ReadingFolder();
        while (true) {
            errno = 0;
            auto* entry = readdir(dir.get());
            if (!entry) {
                if (errno) return txt::ReadingFolder();
                break;
            }
            string child = entry->d_name;
            if (child.empty() || child.front() == '.' || child == "System Volume Information") continue;
            auto relative = prefix + child;
            if (const char* error = visit(relative,folder)) return error;
            if (folder && !names.add(relative)) return txt::TempError();
        }
    }
    names.clear();
    if (!batch.files.flush()) return txt::TempError();
    return batch.files.size() ? string{} : txt::NoFiles();
}

string destination(const string& relative) {
    if (!validPath(relative)) return {};
    const string path = inbox + relative;
    size_t start = sizeof(inbox)-1;
    while (true) {
        const auto slash = path.find('/', start);
        if (slash == string::npos) break;
        string parent = path.substr(0, slash);
        if (!SD.exists(parent.c_str()) && !SD.mkdir(parent.c_str())) return {};
        File dir = SD.open(parent.c_str());
        if (!dir || !dir.isDirectory()) return {};
        start = slash + 1;
    }
    if (!SD.exists(path.c_str())) return path;
    // 只在最后一个路径分量插入序号，保留目录名和扩展名。
    size_t dot = path.rfind('.');
    if (dot == string::npos || dot < start) dot = path.size();
    for (int i = 2; i <= 999; ++i) {
        string candidate = path.substr(0, dot)+" ("+std::to_string(i)+")"+path.substr(dot);
        if (!SD.exists(candidate.c_str())) return candidate;
    }
    return {};
}
}  // namespace ls
