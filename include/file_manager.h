#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#if defined(ARDUINO) && !defined(HOST_TEST)
#include <Arduino.h>
#include <FS.h>
#include <LittleFS.h>
#include <SD.h>

struct FileInfo {
    String name;
    size_t size;
    bool isDir;
};

class FileManager {
public:
    FileManager();

    // Core (LittleFS boot mount; Hat2 MicroSD stays opt-in via mountSd())
    bool begin();
    bool format();
    void end();

    // Optional Hat2-Bus MicroSD card (dedicated HSPI: SCK=5, MISO=6, MOSI=7, CS=4)
    bool mountSd();
    void unmountSd();
    bool isSdMounted() const { return sd_mounted; }
    size_t sdFreeSpace();
    size_t sdTotalSpace();

    // File operations (transparently routes "/sd/..." to SD when mounted)
    bool exists(const String& path);
    bool create(const String& path);
    bool remove(const String& path);
    bool rename(const String& pathFrom, const String& pathTo);
    bool rmdir(const String& path);
    File openFile(const String& path, const char* mode = FILE_READ);

    // Read operations
    String read(const String& path);
    size_t read(const String& path, uint8_t* buffer, size_t maxSize);
    size_t readSeek(const String& path, size_t offset, uint8_t* buffer, size_t length);

    // Write operations
    bool write(const String& path, const String& data);
    bool write(const String& path, const uint8_t* data, size_t size);

    // Append operations
    bool append(const String& path, const String& data);
    bool append(const String& path, const uint8_t* data, size_t size);

    // Directory operations
    bool mkdir(const String& path);
    size_t listDir(const String& path, FileInfo* results, size_t maxResults);

    // Storage info
    size_t freeSpace();
    size_t totalSpace();
    size_t fileSize(const String& path);

    // Path sanitization, normalization & /sd/ routing
    static String urlDecode(const String& path);
    static String normalizePath(const String& path);
    static bool isPathSafe(const String& path);
    static bool isSdPath(const String& path);
    static String toSdRelativePath(const String& path);
    static void ensureParentDir(const String& path);

    // Pure C-string helpers (also testable under HOST_TEST)
    static bool isPathSafeC(const char* path);
    static bool normalizePathC(const char* path, char* out_buf, size_t out_size);
    static bool isSdPathC(const char* norm_path);
    static bool toSdRelativePathC(const char* norm_path, char* out_buf, size_t out_size);

private:
    bool sd_mounted;
    bool resolveTarget(const String& rawPath, fs::FS*& outFs, String& outFsPath) const;
    static void ensureParentDirFs(fs::FS& targetFs, const String& fsPath);
};

extern FileManager fileManager;

#else

class FileManager {
public:
    static bool isPathSafeC(const char* path);
    static bool normalizePathC(const char* path, char* out_buf, size_t out_size);
    static bool isSdPathC(const char* norm_path);
    static bool toSdRelativePathC(const char* norm_path, char* out_buf, size_t out_size);
};

#endif // defined(ARDUINO) && !defined(HOST_TEST)
