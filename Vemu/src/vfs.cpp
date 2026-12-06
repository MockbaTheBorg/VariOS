#include "vfs.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace vemu {

static std::string lower(std::string s)
{
    for (char &c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

static std::vector<std::string> parts(const std::string &rel)
{
    std::vector<std::string> out;
    std::string p;
    for (char c : rel + "/") {
        if (c != '/') { p += c; continue; }
        if (!p.empty() && p != "." && p != "..") out.push_back(p);     // ".." never leaves the drive
        p.clear();
    }
    return out;
}

// root/rel with each component matched without regard to case; "" if it does not exist
static std::string find(const std::string &root, const std::string &rel)
{
    if (root.empty()) return "";
    fs::path at = root;
    std::error_code ec;
    if (!fs::is_directory(at, ec)) return "";
    for (const std::string &part : parts(rel)) {
        if (fs::exists(at / part, ec)) { at /= part; continue; }
        const std::string want = lower(part);
        bool found = false;
        for (fs::directory_iterator it(at, ec), end; !ec && it != end; it.increment(ec))
            if (lower(it->path().filename().string()) == want) { at = it->path(); found = true; break; }
        if (!found) return "";
    }
    return at.string();
}

static std::string key(const std::string &rel)
{
    std::string k;
    for (const std::string &p : parts(rel)) k += (k.empty() ? "" : "/") + lower(p);
    return k;
}

void Drive::open(const std::string &base, const std::string &overlay)
{
    base_ = base;
    overlay_ = overlay;
    removed_.clear();
    if (overlay_.empty()) return;
    std::error_code ec;
    fs::create_directories(overlay_, ec);
    std::ifstream in(overlay_ + "/.vemu-removed");
    for (std::string line; std::getline(in, line);) removed_.insert(line);
}

void Drive::saveRemoved() const
{
    std::ofstream out(overlay_ + "/.vemu-removed", std::ios::trunc);
    for (const std::string &r : removed_) out << r << "\n";
}

bool Drive::hidden(const std::string &rel) const
{
    std::string k;
    for (const std::string &p : parts(rel)) {
        k += (k.empty() ? "" : "/") + lower(p);
        if (removed_.count(k)) return true;
    }
    return false;
}

void Drive::unhide(const std::string &rel)
{
    if (removed_.erase(key(rel))) saveRemoved();
}

std::string Drive::readPath(const std::string &rel) const
{
    std::string p = find(overlay_, rel);
    if (!p.empty()) return p;
    return hidden(rel) ? "" : find(base_, rel);
}

bool Drive::isDir(const std::string &rel) const
{
    std::error_code ec;
    std::string p = readPath(rel);
    return !p.empty() && fs::is_directory(p, ec);
}

std::string Drive::writePath(const std::string &rel)
{
    auto p = parts(rel);
    if (overlay_.empty() || p.empty()) return "";
    const std::string name = p.back();
    std::string parent;
    for (size_t i = 0; i + 1 < p.size(); i++) parent += (i ? "/" : "") + p[i];
    if (!isDir(parent)) return "";
    std::error_code ec;
    fs::path dir = overlay_;
    for (size_t i = 0; i + 1 < p.size(); i++) {
        std::string existing = find(dir.string(), p[i]);
        if (existing.empty()) { dir /= p[i]; fs::create_directory(dir, ec); }
        else dir = existing;
    }
    std::string existing = find(dir.string(), name);
    unhide(rel);
    return existing.empty() ? (dir / name).string() : existing;
}

std::vector<std::string> Drive::list(const std::string &rel) const
{
    std::vector<std::string> out;
    std::set<std::string> seen;
    auto add = [&](const std::string &root, bool isBase) {
        std::string dir = find(root, rel);
        if (dir.empty()) return;
        std::error_code ec;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            std::string n = it->path().filename().string();
            if (n.empty() || n[0] == '.') continue;
            if (isBase && hidden(rel + "/" + n)) continue;
            if (seen.insert(lower(n)).second) out.push_back(n);
        }
    };
    add(overlay_, false);
    if (!hidden(rel)) add(base_, true);
    std::sort(out.begin(), out.end(), [](const std::string &a, const std::string &b) { return lower(a) < lower(b); });
    return out;
}

bool Drive::remove(const std::string &rel)
{
    if (readPath(rel).empty() || key(rel).empty() || overlay_.empty()) return false;
    if (isDir(rel) && !list(rel).empty()) return false;
    std::error_code ec;
    std::string mine = find(overlay_, rel);
    if (!mine.empty() && !fs::remove(mine, ec)) return false;      // never more than the one file or empty folder
    if (!find(base_, rel).empty()) { removed_.insert(key(rel)); saveRemoved(); }
    return true;
}

bool Drive::makeDir(const std::string &rel)
{
    std::string p = writePath(rel);
    std::error_code ec;
    return !p.empty() && fs::create_directory(p, ec);
}

// ---------- the firmware's calls ----------

Drive *Vfs::split(const std::string &path, std::string &rel)
{
    if (path.size() < 2 || path[1] != ':') return nullptr;
    const int d = std::toupper((unsigned char)path[0]) - 'A';
    if (d < 0 || d > 1) return nullptr;
    rel = path.substr(2);
    std::replace(rel.begin(), rel.end(), '\\', '/');
    while (!rel.empty() && rel.front() == '/') rel.erase(rel.begin());
    while (!rel.empty() && rel.back() == '/') rel.pop_back();
    return &drive[d];
}

int Vfs::take(FILE *f)
{
    if (!f) return -1;
    for (int i = 0; i < 16; i++) if (!files_[i]) { files_[i] = f; return i; }
    std::fclose(f);
    return -2;
}

int Vfs::open(const std::string &path)
{
    std::string rel;
    Drive *d = split(path, rel);
    if (!d || rel.empty() || d->isDir(rel)) return -1;
    std::string p = d->readPath(rel);
    return p.empty() ? -1 : take(std::fopen(p.c_str(), "rb"));
}

int Vfs::create(const std::string &path)
{
    std::string rel;
    Drive *d = split(path, rel);
    if (!d || rel.empty() || d->isDir(rel)) return -1;
    std::string p = d->writePath(rel);
    return p.empty() ? -1 : take(std::fopen(p.c_str(), "w+b"));
}

#define FD_OK(fd) ((fd) >= 0 && (fd) < 16 && files_[fd])

int Vfs::read(int fd, void *buf, int n) { return FD_OK(fd) && n >= 0 ? (int)std::fread(buf, 1, (size_t)n, files_[fd]) : -1; }
int Vfs::write(int fd, const void *buf, int n) { return FD_OK(fd) && n >= 0 ? (int)std::fwrite(buf, 1, (size_t)n, files_[fd]) : -1; }

int Vfs::seek(int fd, int offset, int whence)
{
    if (!FD_OK(fd) || whence < 0 || whence > 2) return -1;
    const int w[3] = { SEEK_SET, SEEK_CUR, SEEK_END };
    if (std::fseek(files_[fd], offset, w[whence])) return -1;
    return (int)std::ftell(files_[fd]);
}

int Vfs::close(int fd)
{
    if (!FD_OK(fd)) return -1;
    int r = std::fclose(files_[fd]);
    files_[fd] = nullptr;
    return r ? -1 : 0;
}

int Vfs::openDir(const std::string &path)
{
    std::string rel;
    Drive *d = split(path, rel);
    if (!d || !d->isDir(rel)) return 0;
    for (int i = 0; i < 16; i++)
        if (!dirs_[i].used) { dirs_[i] = Dir{ true, d->list(rel), 0 }; return i + 1; }
    return 0;
}

const char *Vfs::readDir(int h)
{
    if (h < 1 || h > 16 || !dirs_[h - 1].used) return nullptr;
    Dir &d = dirs_[h - 1];
    return d.next < d.names.size() ? d.names[d.next++].c_str() : nullptr;
}

void Vfs::closeDir(int h) { if (h >= 1 && h <= 16) dirs_[h - 1] = Dir{}; }

int Vfs::remove(const std::string &path)
{
    std::string rel;
    Drive *d = split(path, rel);
    return d && !d->isDir(rel) && d->remove(rel) ? 1 : -1;
}

// results of the firmware's mkdir / rmdir (sdk/fs.h): 1 done, -66 exists, -60 no parent, -57 not empty
int Vfs::makeDir(const std::string &path)
{
    std::string rel;
    Drive *d = split(path, rel);
    if (!d) return -60;
    if (!d->readPath(rel).empty()) return -66;
    return d->makeDir(rel) ? 1 : -60;
}

int Vfs::removeDir(const std::string &path)
{
    std::string rel;
    Drive *d = split(path, rel);
    return d && d->isDir(rel) && d->remove(rel) ? 1 : -57;
}

} // namespace vemu
