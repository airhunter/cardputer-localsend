#pragma once

#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>

namespace ls {
using std::string;
using std::string_view;

constexpr size_t maxPath = 220;
constexpr size_t maxDepth = 8;
constexpr uint32_t maxFile = 0x7fffffff;
constexpr size_t maxId = 128;

struct Item {
    string id, name;
    uint32_t size = 0;
    string sha256, token;
};

/// 仅在挂载时清理上次异常退出留下的工作文件。不会遍历或删除收件文件。
bool initScratch();

/// 单个临时文件的所有权随对象生命周期结束。移动到正式位置后，原临时路径自动作废。
class Scratch {
public:
    Scratch() = default;
    Scratch(const Scratch&) = delete;
    Scratch& operator=(const Scratch&) = delete;
    ~Scratch() { reset(); }
    bool open();
    FILE* get() const { return handle; }
    const string& path() const { return filename; }
    bool close();
    void reset();
private:
    FILE* handle = nullptr;
    string filename;
};

/// 多选和待展开目录共用一张顺序表。取消选择只清空该槽，不移动其他条目。
class PathList {
public:
    size_t slots() const { return length; }
    size_t size() const { return marked; }
    bool read(size_t index, string& name) const;
    bool add(const string& name);
    bool erase(size_t index);
    void clear();
private:
    Scratch storage;
    size_t length = 0, marked = 0;
};

/// 清单按固定记录写入卡内。哈希桶数量恒定，冲突链的下一条位置也存放在卡内。
class Manifest {
public:
    size_t size() const { return length; }
    uint64_t total() const { return bytes; }
    bool good() const { return !failed; }
    bool append(const Item& item);
    bool read(size_t index, Item& item) const;
    bool findId(string_view id, size_t& index) const;
    bool checkParents() const;
    bool setToken(size_t index, const string& token);
    bool flush();
    void clear();
private:
    static constexpr size_t buckets = 256;
    struct Index { uint32_t ids[buckets]{}, names[buckets]{}; };
    std::unique_ptr<Index> head;
    Scratch storage;
    size_t length = 0;
    uint64_t bytes = 0;
    mutable bool failed = false;
    bool lookup(string_view key, bool path, size_t& index) const;
};
}  // namespace ls
