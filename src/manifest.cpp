#include "manifest.h"
#include "protocol.h"

#include <cerrno>
#include <climits>
#include <cstddef>
#include <cstring>
#include <new>
#ifdef ARDUINO
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace ls {
namespace {
#ifdef ARDUINO
constexpr char workDir[] = "/sd/LocalSend/.ls-work";
// 只回收本应用创建的 lsXXXXXXXX.tmp，不清空整个目录。
bool owned(string_view name) {
    return name.size() == 14 && name.starts_with("ls") && name.ends_with(".tmp") &&
           name.substr(2,8).find_first_not_of("0123456789ABCDEF") == string_view::npos;
}
#endif

// 记录仅用于本次启动。索引以 1 为起点，0 为链尾；变长字符串完整保留结束符。
struct Row {
    uint32_t size, nextId, nextName;
    char id[maxId+1], name[maxPath+1], sha[65], token[maxId+1];
};
struct PathRow { char name[maxPath+1]; };

template<typename T>
bool seekRow(FILE* fp, size_t index, size_t offset = 0) {
    if (!fp || index > (LONG_MAX - sizeof(T))/sizeof(T)) return false;
    return fseek(fp, long(index*sizeof(T)+offset), SEEK_SET) == 0;
}

unsigned char fold(unsigned char c) {
    return c >= 'A' && c <= 'Z' ? c+32 : c;
}

size_t bucket(string_view key, bool path, size_t count) {
    uint32_t h = 2166136261u;
    for (unsigned char c : key) h = (h ^ (path ? fold(c) : c)) * 16777619u;
    return h % count;
}

bool equalName(string_view a, string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i=0; i<a.size(); ++i) if (fold(a[i]) != fold(b[i])) return false;
    return true;
}
}  // namespace

bool initScratch() {
#ifdef ARDUINO
    if (mkdir(workDir, 0700) && errno != EEXIST) return false;
    DIR* dir = opendir(workDir);
    if (!dir) return false;
    bool ok = true;
    while (true) {
        errno = 0;
        const auto* e = readdir(dir);
        if (!e) { if (errno) ok = false; break; }
        if (owned(e->d_name) && unlink((string(workDir)+"/"+e->d_name).c_str())) ok = false;
    }
    if (closedir(dir)) ok = false;
    return ok;
#else
    return true;
#endif
}

bool Scratch::open() {
    if (handle) return true;
#ifdef ARDUINO
    static unsigned seq = 0;
    char path[64];
    snprintf(path, sizeof(path), "%s/ls%08X.tmp", workDir, ++seq);
    int fd = ::open(path, O_RDWR | O_CREAT | O_EXCL, 0600);
    if (fd < 0) return false;
    handle = fdopen(fd, "w+b");
    if (!handle) { ::close(fd); unlink(path); return false; }
    filename = path;
#else
    handle = tmpfile();
#endif
    return handle != nullptr;
}

bool Scratch::close() {
    auto* file = handle;
    handle = nullptr;
    return !file || fclose(file) == 0;
}

void Scratch::reset() {
    close();
    if (!filename.empty()) std::remove(filename.c_str());
    filename.clear();
}

void PathList::clear() {
    storage.reset();
    length = marked = 0;
}

bool PathList::add(const string& name) {
    if (name.empty() || name.size() > maxPath || !storage.open()) return false;
    PathRow row{};
    memcpy(row.name, name.data(), name.size());
    FILE* fp = storage.get();
    if (!seekRow<PathRow>(fp,length) || fwrite(&row,sizeof(row),1,fp)!=1) return false;
    ++length;
    ++marked;
    return true;
}

bool PathList::read(size_t index, string& name) const {
    FILE* fp = storage.get();
    PathRow row;
    if (index >= length || !seekRow<PathRow>(fp,index) || fread(&row,sizeof(row),1,fp)!=1 ||
        row.name[maxPath]) return false;
    name = row.name;
    return true;
}

bool PathList::erase(size_t index) {
    string old;
    if (!read(index,old) || old.empty() || !seekRow<PathRow>(storage.get(),index) ||
        fputc(0,storage.get()) == EOF) return false;
    if (!--marked) clear();
    return true;
}

void Manifest::clear() {
    storage.reset();
    head.reset();
    length = 0;
    bytes = 0;
    failed = false;
}

bool Manifest::flush() {
    if (storage.get() && (fflush(storage.get()) || ferror(storage.get()))) failed = true;
    return !failed;
}

bool Manifest::lookup(string_view key, bool path, size_t& index) const {
    if (!head || failed) return false;
    auto position = bucket(key,path,buckets);
    uint32_t cursor = path ? head->names[position] : head->ids[position];
    FILE* fp = storage.get();
    // 每个链指针都必须指向更早的记录，卡上数据异常也不会形成无限循环。
    while (cursor) {
        Row row;
        if (cursor > length || !seekRow<Row>(fp,cursor-1) || fread(&row,sizeof(row),1,fp)!=1 ||
            row.name[maxPath] || row.id[maxId]) { failed = true; return false; }
        if (path ? equalName(key,row.name) : key == row.id) { index = cursor-1; return true; }
        auto next = path ? row.nextName : row.nextId;
        if (next >= cursor) { failed = true; return false; }
        cursor = next;
    }
    return false;
}

bool Manifest::findId(string_view id, size_t& index) const { return lookup(id,false,index); }

bool Manifest::append(const Item& item) {
    if (failed || item.id.empty() || item.id.size() > maxId || !validPath(item.name) ||
        item.size > maxFile || (!item.sha256.empty() && !isHash(item.sha256)) ||
        item.token.size() > maxId) return false;
    if (!head) head.reset(new(std::nothrow) Index{});
    if (!head || !storage.open()) { failed = true; return false; }
    size_t unused;
    if (lookup(item.id,false,unused) || lookup(item.name,true,unused) || failed) return false;
    auto& idHead = head->ids[bucket(item.id,false,buckets)];
    auto& pathHead = head->names[bucket(item.name,true,buckets)];
    Row row{};
    row.size = item.size;
    row.nextId = idHead;
    row.nextName = pathHead;
    memcpy(row.id,item.id.data(),item.id.size());
    memcpy(row.name,item.name.data(),item.name.size());
    memcpy(row.sha,item.sha256.data(),item.sha256.size());
    memcpy(row.token,item.token.data(),item.token.size());
    FILE* fp = storage.get();
    if (!seekRow<Row>(fp,length) || fwrite(&row,sizeof(row),1,fp)!=1) { failed = true; return false; }
    idHead = pathHead = ++length;
    bytes += item.size;
    return true;
}

bool Manifest::read(size_t index, Item& item) const {
    Row row;
    FILE* fp = storage.get();
    if (failed || index >= length || !seekRow<Row>(fp,index) || fread(&row,sizeof(row),1,fp)!=1 ||
        row.id[maxId] || row.name[maxPath] || row.sha[64] || row.token[maxId] ||
        !row.id[0] || !validPath(row.name) || row.size > maxFile) { failed = true; return false; }
    item = {row.id, row.name, row.size, row.sha, row.token};
    return true;
}

bool Manifest::checkParents() const {
    // 整份清单写完再查父路径，先出现 a/b 后出现 a 也会被拒绝。
    Item file;
    for (size_t i=0; i<length; ++i) {
        if (!read(i,file)) return false;
        string_view path(file.name);
        for (size_t slash = path.find('/'); slash != string_view::npos; slash=path.find('/',slash+1)) {
            size_t unused;
            if (lookup(path.substr(0,slash),true,unused) || failed) return false;
        }
    }
    return true;
}

bool Manifest::setToken(size_t index, const string& token) {
    FILE* fp = storage.get();
    char value[maxId+1]{};
    if (index >= length || token.size() > maxId || failed) return false;
    memcpy(value,token.data(),token.size());
    if (!seekRow<Row>(fp,index,offsetof(Row,token)) || fwrite(value,sizeof(value),1,fp)!=1)
        failed = true;
    return !failed;
}
}  // namespace ls
