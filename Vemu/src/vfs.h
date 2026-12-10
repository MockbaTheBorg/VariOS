// The unit's drives on the PC. Names match without regard to case, as on FAT. A drive is either
//  - a card image (a file): with the image itself as overlay it is written directly, as the unit writes its card; with
//    anything else as overlay the changes stay in memory and are dropped; or
//  - a base folder plus an overlay folder that takes every change (with the base itself as overlay it is written
//    directly).
#pragma once

#include <cstdint>
#include <cstdio>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace vemu {

class Drive {
public:
    // vol: the image's vsfat volume (each image drive its own)
    bool open(const std::string &base, const std::string &overlay, std::string &error, int vol = 0);
    // relative paths with '/' separators, no leading slash; "" = the root
    FILE *openFile(const std::string &rel, bool create);    // 0 = absent, or no parent folder
    bool exists(const std::string &rel) const;
    bool isDir(const std::string &rel) const;
    std::vector<std::string> list(const std::string &rel) const;
    bool remove(const std::string &rel);                    // file or empty folder
    bool makeDir(const std::string &rel);

private:
    std::string base_, overlay_;
    int vol_ = 0;
    std::string img(const std::string &rel) const;          // the path in the image, with its volume
    std::shared_ptr<struct CardImage> image_;               // set: the drive is a card image
    std::string readPath(const std::string &rel) const;     // host path to read, "" = absent
    std::string writePath(const std::string &rel);          // host path in the overlay, parents made; "" = no parent
    std::set<std::string> removed_;                         // lower-case paths hidden from the base
    bool hidden(const std::string &rel) const;
    void saveRemoved() const;
    void unhide(const std::string &rel);
};

class Vfs {
public:
    Drive drive[2];                                         // A: internal flash, B: PC card
    ~Vfs();

    // Firmware results: >= 0 success, < 0 error. fd: 0..15.
    int open(const std::string &path);
    int create(const std::string &path);
    int read(int fd, void *buf, int n);
    int write(int fd, const void *buf, int n);
    int seek(int fd, int offset, int whence);
    int close(int fd);
    int openDir(const std::string &path);                   // handle >= 1, 0 = no such folder
    const char *readDir(int handle);                        // 0 = end
    void closeDir(int handle);
    int remove(const std::string &path);
    int makeDir(const std::string &path);
    int removeDir(const std::string &path);

private:
    struct Dir { bool used = false; std::vector<std::string> names; size_t next = 0; };
    FILE *files_[16] = {};
    Dir dirs_[16];
    Drive *split(const std::string &path, std::string &rel);
    int take(FILE *f);
};

} // namespace vemu
