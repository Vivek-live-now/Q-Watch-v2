#include "file_manager.h"
#include <stdio.h>
#include <string.h>

static int fm_hex_nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool FileManager::isPathSafeC(const char* path) {
    if (!path || path[0] == '\0') return false;

    char decoded[256];
    size_t dlen = 0;
    for (size_t i = 0; path[i] != '\0'; ++i) {
        if (dlen + 1 >= sizeof(decoded)) return false;
        unsigned char c = (unsigned char)path[i];
        if (c == '%' && path[i + 1] != '\0' && path[i + 2] != '\0') {
            int v1 = fm_hex_nibble(path[i + 1]);
            int v2 = fm_hex_nibble(path[i + 2]);
            if (v1 >= 0 && v2 >= 0) {
                c = (unsigned char)((v1 << 4) | v2);
                i += 2;
            }
        } else if (c == '+') {
            c = ' ';
        }
        if (c == '\0' || c == '\\' || c < 32 || c == 127) {
            return false;
        }
        decoded[dlen++] = (char)c;
    }
    decoded[dlen] = '\0';
    if (dlen == 0) return false;
    if (strstr(decoded, "..") != nullptr) return false;
    return true;
}

bool FileManager::normalizePathC(const char* path, char* out_buf, size_t out_size) {
    if (!out_buf || out_size < 2) return false;
    if (!path || path[0] == '\0') {
        strcpy(out_buf, "/");
        return true;
    }
    // Trim surrounding whitespace
    const char* s = path;
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
    size_t slen = strlen(s);
    while (slen > 0 && (s[slen - 1] == ' ' || s[slen - 1] == '\t' || s[slen - 1] == '\r' || s[slen - 1] == '\n')) {
        slen--;
    }
    if (slen == 0) {
        strcpy(out_buf, "/");
        return true;
    }

    size_t idx = 0;
    out_buf[idx++] = '/';
    for (size_t i = 0; i < slen; ++i) {
        char ch = (s[i] == '\\') ? '/' : s[i];
        if (ch == '/' && (idx == 0 || out_buf[idx - 1] == '/')) {
            continue;
        }
        if (idx + 1 >= out_size) return false;
        out_buf[idx++] = ch;
    }
    out_buf[idx] = '\0';
    return true;
}

bool FileManager::isSdPathC(const char* norm_path) {
    if (!norm_path) return false;
    return (strcmp(norm_path, "/sd") == 0) || (strncmp(norm_path, "/sd/", 4) == 0);
}

bool FileManager::toSdRelativePathC(const char* norm_path, char* out_buf, size_t out_size) {
    if (!norm_path || !out_buf || out_size < 2) return false;
    if (!isSdPathC(norm_path)) return false;
    if (norm_path[3] == '\0' || (norm_path[3] == '/' && norm_path[4] == '\0')) {
        strcpy(out_buf, "/");
        return true;
    }
    const char* sub = norm_path + 3; // starts with '/'
    if (strlen(sub) >= out_size) return false;
    strcpy(out_buf, sub);
    return true;
}

#if defined(ARDUINO) && !defined(HOST_TEST)
#include "hw_config.h"
#include <SPI.h>

#if defined(HSPI)
static SPIClass s_sd_spi(HSPI);
#else
static SPIClass s_sd_spi(1);
#endif

FileManager fileManager;

FileManager::FileManager() : sd_mounted(false) {
}

void FileManager::ensureParentDirFs(fs::FS& targetFs, const String& fsPath) {
    int lastSlash = fsPath.lastIndexOf('/');
    if (lastSlash <= 0) return;
    String dir = fsPath.substring(0, lastSlash);
    int idx = 1;
    while (idx < (int)dir.length()) {
        int nextSlash = dir.indexOf('/', idx);
        String sub = (nextSlash == -1) ? dir : dir.substring(0, nextSlash);
        targetFs.mkdir(sub);
        if (nextSlash == -1) break;
        idx = nextSlash + 1;
    }
    targetFs.mkdir(dir);
}

void FileManager::ensureParentDir(const String& path) {
    fs::FS* targetFs = nullptr;
    String fsPath;
    if (fileManager.resolveTarget(path, targetFs, fsPath) && targetFs) {
        ensureParentDirFs(*targetFs, fsPath);
    } else if (isPathSafe(path)) {
        ensureParentDirFs(LittleFS, normalizePath(path));
    }
}

bool FileManager::mountSd() {
    if (sd_mounted) return true;
    // Hat2-Bus MicroSD SPI is opt-in only; never probed on unattended boot
    s_sd_spi.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
    if (!SD.begin(SD_CS, s_sd_spi, 20000000)) {
        SD.end();
        s_sd_spi.end();
        sd_mounted = false;
        return false;
    }
    sd_mounted = true;
    return true;
}

void FileManager::unmountSd() {
    if (!sd_mounted) return;
    SD.end();
    s_sd_spi.end();
    sd_mounted = false;
}

size_t FileManager::sdFreeSpace() {
    if (!sd_mounted) return 0;
    uint64_t total = SD.totalBytes();
    uint64_t used = SD.usedBytes();
    if (total <= used) return 0;
    uint64_t free_b = total - used;
    return (free_b > SIZE_MAX) ? SIZE_MAX : (size_t)free_b;
}

size_t FileManager::sdTotalSpace() {
    if (!sd_mounted) return 0;
    uint64_t total = SD.totalBytes();
    return (total > SIZE_MAX) ? SIZE_MAX : (size_t)total;
}

bool FileManager::resolveTarget(const String& rawPath, fs::FS*& outFs, String& outFsPath) const {
    if (!isPathSafe(rawPath)) return false;
    String norm = normalizePath(rawPath);
    if (isSdPathC(norm.c_str())) {
        if (!sd_mounted) return false;
        char rel[256];
        if (!toSdRelativePathC(norm.c_str(), rel, sizeof(rel))) return false;
        outFs = &SD;
        outFsPath = String(rel);
        return true;
    }
    outFs = &LittleFS;
    outFsPath = norm;
    return true;
}

bool FileManager::begin() {
    // Attempt mount without formatting first; if failed (unformatted partition), format and mount
    if (!LittleFS.begin(false)) {
        Serial.println("LittleFS Mount Failed. Formatting partition...");
        if (!LittleFS.begin(true)) {
            Serial.println("LittleFS Mount Failed after format");
            return false;
        }
        Serial.println("LittleFS Formatted & Mounted successfully");
    } else {
        Serial.println("LittleFS Mounted successfully");
    }

    // Ensure standard directories exist
    LittleFS.mkdir("/config");
    LittleFS.mkdir("/apps");
    LittleFS.mkdir("/anim");
    LittleFS.mkdir("/boot");
    LittleFS.mkdir("/ir");
    LittleFS.mkdir("/mochi");
    LittleFS.mkdir("/sounds");
    LittleFS.mkdir("/photos");
    LittleFS.mkdir("/images");

    // Automatically recover and relocate any files previously saved with URL-encoded names (e.g. /%2Fphotos%2Fphoto.bmp -> /photos/photo.bmp)
    File rootDir = LittleFS.open("/");
    if (rootDir && rootDir.isDirectory()) {
        File f = rootDir.openNextFile();
        while (f) {
            String fname = f.name();
            bool isDir = f.isDirectory();
            f.close();
            if (!isDir && (fname.indexOf("%2F") >= 0 || fname.indexOf("%2f") >= 0)) {
                String fullOld = fname.startsWith("/") ? fname : ("/" + fname);
                String fullNew = normalizePath(fullOld);
                if (fullNew != fullOld && isPathSafe(fullNew)) {
                    ensureParentDir(fullNew);
                    if (LittleFS.exists(fullNew)) {
                        LittleFS.remove(fullNew);
                    }
                    LittleFS.rename(fullOld, fullNew);
                }
            }
            f = rootDir.openNextFile();
        }
        rootDir.close();
    }
    return true;
}

bool FileManager::format() {
    return LittleFS.format();
}

void FileManager::end() {
    unmountSd();
    LittleFS.end();
}

String FileManager::urlDecode(const String& str) {
    if (str.indexOf('%') == -1 && str.indexOf('+') == -1) return str;
    String decoded = "";
    decoded.reserve(str.length());
    for (size_t i = 0; i < str.length(); i++) {
        char c = str.charAt(i);
        if (c == '%' && i + 2 < str.length()) {
            int v1 = fm_hex_nibble(str.charAt(i + 1));
            int v2 = fm_hex_nibble(str.charAt(i + 2));
            if (v1 >= 0 && v2 >= 0) {
                decoded += (char)((v1 << 4) | v2);
                i += 2;
                continue;
            }
        } else if (c == '+') {
            decoded += ' ';
            continue;
        }
        decoded += c;
    }
    return decoded;
}

bool FileManager::isPathSafe(const String& path) {
    return isPathSafeC(path.c_str());
}

String FileManager::normalizePath(const String& path) {
    if (path.length() == 0) return "/";
    String p = path;
    p.trim();
    if (p.length() == 0) return "/";
    p.replace("\\", "/");
    while (p.indexOf("//") != -1) {
        p.replace("//", "/");
    }
    if (p.charAt(0) != '/') {
        p = "/" + p;
    }
    return p;
}

bool FileManager::isSdPath(const String& path) {
    return isSdPathC(normalizePath(path).c_str());
}

String FileManager::toSdRelativePath(const String& path) {
    char buf[256];
    if (toSdRelativePathC(normalizePath(path).c_str(), buf, sizeof(buf))) {
        return String(buf);
    }
    return "/";
}

bool FileManager::exists(const String& path) {
    fs::FS* targetFs = nullptr;
    String fsPath;
    if (!resolveTarget(path, targetFs, fsPath) || !targetFs) return false;
    if (targetFs == &SD && fsPath == "/") return sd_mounted;
    return targetFs->exists(fsPath);
}

bool FileManager::create(const String& path) {
    fs::FS* targetFs = nullptr;
    String fsPath;
    if (!resolveTarget(path, targetFs, fsPath) || !targetFs) return false;
    if (targetFs == &SD && fsPath == "/") return false;
    if (targetFs->exists(fsPath)) return true; // Already exists
    ensureParentDirFs(*targetFs, fsPath);
    File file = targetFs->open(fsPath, FILE_WRITE);
    if (!file) return false;
    file.close();
    return true;
}

bool FileManager::remove(const String& path) {
    fs::FS* targetFs = nullptr;
    String fsPath;
    if (!resolveTarget(path, targetFs, fsPath) || !targetFs) return false;
    if (targetFs == &SD && fsPath == "/") return false;
    return targetFs->remove(fsPath);
}

bool FileManager::rename(const String& pathFrom, const String& pathTo) {
    fs::FS* fsFrom = nullptr;
    fs::FS* fsTo = nullptr;
    String pFrom, pTo;
    if (!resolveTarget(pathFrom, fsFrom, pFrom) || !resolveTarget(pathTo, fsTo, pTo)) return false;
    if (!fsFrom || fsFrom != fsTo) return false;
    return fsFrom->rename(pFrom, pTo);
}

bool FileManager::rmdir(const String& path) {
    fs::FS* targetFs = nullptr;
    String fsPath;
    if (!resolveTarget(path, targetFs, fsPath) || !targetFs) return false;
    if (targetFs == &SD && fsPath == "/") return false;
    return targetFs->rmdir(fsPath);
}

File FileManager::openFile(const String& path, const char* mode) {
    fs::FS* targetFs = nullptr;
    String fsPath;
    if (!resolveTarget(path, targetFs, fsPath) || !targetFs) return File();
    if (mode && (mode[0] == 'w' || mode[0] == 'a')) {
        ensureParentDirFs(*targetFs, fsPath);
    }
    return targetFs->open(fsPath, mode ? mode : FILE_READ);
}

String FileManager::read(const String& path) {
    File file = openFile(path, FILE_READ);
    if (!file) return String();

    String content = file.readString();
    file.close();
    return content;
}

size_t FileManager::read(const String& path, uint8_t* buffer, size_t maxSize) {
    if (!buffer || maxSize == 0) return 0;

    File file = openFile(path, FILE_READ);
    if (!file) return 0;

    size_t bytesRead = file.read(buffer, maxSize);
    file.close();
    return bytesRead;
}

size_t FileManager::readSeek(const String& path, size_t offset, uint8_t* buffer, size_t length) {
    if (!buffer || length == 0) return 0;

    File file = openFile(path, FILE_READ);
    if (!file) return 0;

    if (offset > 0 && !file.seek(offset, SeekSet)) {
        file.close();
        return 0;
    }

    size_t bytesRead = file.read(buffer, length);
    file.close();
    return bytesRead;
}

bool FileManager::write(const String& path, const String& data) {
    File file = openFile(path, FILE_WRITE);
    if (!file) return false;

    size_t bytesWritten = file.print(data);
    file.close();
    return bytesWritten == data.length();
}

bool FileManager::write(const String& path, const uint8_t* data, size_t size) {
    if (!data || size == 0) return create(path); // Create empty file if no data

    File file = openFile(path, FILE_WRITE);
    if (!file) return false;

    size_t bytesWritten = file.write(data, size);
    file.close();
    return bytesWritten == size;
}

bool FileManager::append(const String& path, const String& data) {
    File file = openFile(path, FILE_APPEND);
    if (!file) return false;

    size_t bytesWritten = file.print(data);
    file.close();
    return bytesWritten == data.length();
}

bool FileManager::append(const String& path, const uint8_t* data, size_t size) {
    if (!data || size == 0) return true;

    File file = openFile(path, FILE_APPEND);
    if (!file) return false;

    size_t bytesWritten = file.write(data, size);
    file.close();
    return bytesWritten == size;
}

bool FileManager::mkdir(const String& path) {
    fs::FS* targetFs = nullptr;
    String fsPath;
    if (!resolveTarget(path, targetFs, fsPath) || !targetFs) return false;
    if (targetFs->exists(fsPath)) return true;
    ensureParentDirFs(*targetFs, fsPath);
    return targetFs->mkdir(fsPath);
}

size_t FileManager::listDir(const String& path, FileInfo* results, size_t maxResults) {
    if (!results || maxResults == 0) return 0;

    fs::FS* targetFs = nullptr;
    String fsPath;
    if (!resolveTarget(path, targetFs, fsPath) || !targetFs) return 0;

    size_t count = 0;
    if (targetFs == &LittleFS && fsPath == "/" && sd_mounted && count < maxResults) {
        results[count].name = "sd";
        results[count].size = 0;
        results[count].isDir = true;
        count++;
    }

    File root = targetFs->open(fsPath);
    if (!root || !root.isDirectory()) {
        if (root) root.close();
        return count;
    }

    File file = root.openNextFile();

    while (file && count < maxResults) {
        String fname = String(file.name());
        int lastSlash = fname.lastIndexOf('/');
        if (lastSlash >= 0) {
            fname = fname.substring(lastSlash + 1);
        }
        results[count].name = fname;
        results[count].size = file.size();
        results[count].isDir = file.isDirectory();

        count++;
        file.close();
        file = root.openNextFile();
    }
    if (file) file.close();
    root.close();

    return count;
}

size_t FileManager::freeSpace() {
    return LittleFS.totalBytes() - LittleFS.usedBytes();
}

size_t FileManager::totalSpace() {
    return LittleFS.totalBytes();
}

size_t FileManager::fileSize(const String& path) {
    fs::FS* targetFs = nullptr;
    String fsPath;
    if (!resolveTarget(path, targetFs, fsPath) || !targetFs) return 0;
    if (!targetFs->exists(fsPath)) return 0;
    File f = targetFs->open(fsPath, "r");
    if (!f) return 0;
    size_t s = f.size();
    f.close();
    return s;
}
#endif // defined(ARDUINO) && !defined(HOST_TEST)
