#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifndef HOST_TEST
#define HOST_TEST
#endif

#include "file_manager.h"
#include "qapp_loader.h"

int main() {
    printf("=== Q-WATCH v2 LAYER 5 HOST UNIT TESTS ===\n\n");

    // 1. QAppLoader /apps/ Sandbox Path Resolution & Traversal Rejection
    printf("[1/4] Testing QAppLoader::resolveSandboxPath() sandbox hardening...\n");
    char buf[128];

    assert(QAppLoader::resolveSandboxPath("save.dat", buf, sizeof(buf)));
    assert(strcmp(buf, "/apps/save.dat") == 0);

    assert(QAppLoader::resolveSandboxPath("/apps/bounce/high.dat", buf, sizeof(buf)));
    assert(strcmp(buf, "/apps/bounce/high.dat") == 0);

    assert(QAppLoader::resolveSandboxPath("///sub//data.bin", buf, sizeof(buf)));
    assert(strcmp(buf, "/apps/sub/data.bin") == 0);

    // Traversal, backslashes, URL-encoded smuggling, control chars, & small buffers rejected
    assert(!QAppLoader::resolveSandboxPath(nullptr, buf, sizeof(buf)));
    assert(!QAppLoader::resolveSandboxPath("", buf, sizeof(buf)));
    assert(!QAppLoader::resolveSandboxPath("/", buf, sizeof(buf)));
    assert(!QAppLoader::resolveSandboxPath("/apps/", buf, sizeof(buf)));
    assert(!QAppLoader::resolveSandboxPath("../config/wifi.json", buf, sizeof(buf)));
    assert(!QAppLoader::resolveSandboxPath("sub/../../secret", buf, sizeof(buf)));
    assert(!QAppLoader::resolveSandboxPath("%2e%2e/config/wifi.json", buf, sizeof(buf)));
    assert(!QAppLoader::resolveSandboxPath("%2E%2E%2Fsecret", buf, sizeof(buf)));
    assert(!QAppLoader::resolveSandboxPath("./save.dat", buf, sizeof(buf)));
    assert(!QAppLoader::resolveSandboxPath("dir\\save.dat", buf, sizeof(buf)));
    assert(!QAppLoader::resolveSandboxPath("save\ndat", buf, sizeof(buf)));
    assert(!QAppLoader::resolveSandboxPath("save.dat", buf, 8)); // too small for "/apps/save.dat"
    printf("  PASS: QApp sandbox normalizes valid relative paths & blocks traversal/smuggling.\n");

    // 2. QAppFileHeader Integer Overflow Guard
    printf("[2/4] Testing QAppLoader::validateFileHeader() wraparound guard...\n");
    QAppFileHeader wrap_hdr;
    memset(&wrap_hdr, 0, sizeof(wrap_hdr));
    wrap_hdr.magic = QAPP_MAGIC;
    wrap_hdr.api_version = QAPP_API_VERSION;
    wrap_hdr.required_caps = QAPP_CAP_DISPLAY;
    wrap_hdr.code_offset = 0xFFFFFF00U;
    wrap_hdr.code_size = 0x200U; // 32-bit addition wraps to 0x100
    wrap_hdr.entry_offset = 0;
    assert(QAppLoader::validateFileHeader(wrap_hdr, 4096) == QAPP_ERR_CORRUPT_HEADER);

    wrap_hdr.code_offset = sizeof(QAppFileHeader);
    wrap_hdr.code_size = 64;
    wrap_hdr.reloc_offset = 0xFFFFFFF0U;
    wrap_hdr.reloc_count = 10; // wraps in uint32 without uint64 check
    assert(QAppLoader::validateFileHeader(wrap_hdr, 4096) == QAPP_ERR_CORRUPT_HEADER);
    printf("  PASS: 32-bit integer wraparound attacks rejected with QAPP_ERR_CORRUPT_HEADER.\n");

    // 3. Deferred Exit Request State Contract
    printf("[3/4] Testing QAppLoader deferred exit flag lifecycle...\n");
    QAppLoader loader;
    assert(!loader.isRunning());
    assert(!loader.isExitRequested());
    loader.requestExit();
    assert(loader.isExitRequested());
    loader.update(0.016f); // drains exit_requested cleanly via unloadApp()
    assert(!loader.isExitRequested());
    assert(!loader.isRunning());
    printf("  PASS: Deferred exit flag clears safely after update()/unloadApp() cycle.\n");

    // 4. FileManager Path Sanitization & Transparent /sd/ Routing
    printf("[4/4] Testing FileManager path safety, normalization & /sd/ routing...\n");
    assert(FileManager::isPathSafeC("/sd/music/theme.wav"));
    assert(FileManager::isPathSafeC("/anim/boot.anim"));
    assert(!FileManager::isPathSafeC(nullptr));
    assert(!FileManager::isPathSafeC(""));
    assert(!FileManager::isPathSafeC("/sd/../config/wifi.json"));
    assert(!FileManager::isPathSafeC("/%2e%2e/secret"));
    assert(!FileManager::isPathSafeC("bad\\slash"));
    assert(!FileManager::isPathSafeC("ctrl\x07" "char"));

    char norm[128];
    assert(FileManager::normalizePathC("  sd/tracks//01.wav ", norm, sizeof(norm)));
    assert(strcmp(norm, "/sd/tracks/01.wav") == 0);
    assert(FileManager::normalizePathC("", norm, sizeof(norm)));
    assert(strcmp(norm, "/") == 0);

    assert(FileManager::isSdPathC("/sd"));
    assert(FileManager::isSdPathC("/sd/"));
    assert(FileManager::isSdPathC("/sd/music/01.wav"));
    assert(!FileManager::isSdPathC("/sdata/file.txt"));
    assert(!FileManager::isSdPathC("/sdcard/file.txt"));
    assert(!FileManager::isSdPathC("/apps/game.qapp"));

    char sd_rel[128];
    assert(FileManager::toSdRelativePathC("/sd", sd_rel, sizeof(sd_rel)));
    assert(strcmp(sd_rel, "/") == 0);
    assert(FileManager::toSdRelativePathC("/sd/", sd_rel, sizeof(sd_rel)));
    assert(strcmp(sd_rel, "/") == 0);
    assert(FileManager::toSdRelativePathC("/sd/music/01.wav", sd_rel, sizeof(sd_rel)));
    assert(strcmp(sd_rel, "/music/01.wav") == 0);
    assert(!FileManager::toSdRelativePathC("/apps/a", sd_rel, sizeof(sd_rel)));
    printf("  PASS: FileManager path safety & /sd/ prefix isolation verified.\n");

    printf("\nALL LAYER 5 HOST TESTS PASSED!\n");
    return 0;
}
