#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <unistd.h>
#include "../include/anim_engine.h"

static void create_test_anim(const char* filepath, uint16_t frame_count, uint16_t delay_ms, uint16_t flags) {
    FILE* fp = fopen(filepath, "wb");
    assert(fp != NULL);

    AnimHeader hdr;
    hdr.magic = ANIM_MAGIC;
    hdr.version = ANIM_VERSION;
    hdr.width = ANIM_WIDTH;
    hdr.height = ANIM_HEIGHT;
    hdr.frame_count = frame_count;
    hdr.frame_delay_ms = delay_ms;
    hdr.flags = flags;
    hdr.reserved = 0;

    fwrite(&hdr, 1, sizeof(hdr), fp);

    uint8_t frame_buf[ANIM_FRAME_BYTES];
    for (uint16_t f = 0; f < frame_count; f++) {
        memset(frame_buf, (uint8_t)(f + 1), sizeof(frame_buf));
        fwrite(frame_buf, 1, sizeof(frame_buf), fp);
    }

    fclose(fp);
}

static void create_test_bmp(const char* filepath) {
    FILE* fp = fopen(filepath, "wb");
    assert(fp != NULL);

    // 14-byte BMP file header
    uint8_t file_hdr[14] = {
        'B', 'M',           // Magic
        0x3E, 0x04, 0x00, 0x00, // File size = 14 + 40 + 8 + 1024 = 1086 bytes (0x043E)
        0x00, 0x00, 0x00, 0x00, // Reserved
        0x3E, 0x00, 0x00, 0x00  // Pixel offset = 62 bytes (0x3E)
    };
    fwrite(file_hdr, 1, sizeof(file_hdr), fp);

    // 40-byte BITMAPINFOHEADER
    uint8_t info_hdr[40] = {
        0x28, 0x00, 0x00, 0x00, // Header size = 40
        0x80, 0x00, 0x00, 0x00, // Width = 128
        0x40, 0x00, 0x00, 0x00, // Height = 64 (bottom-up)
        0x01, 0x00,             // Planes = 1
        0x01, 0x00,             // Bit count = 1-bit
        0x00, 0x00, 0x00, 0x00, // Compression = BI_RGB
        0x00, 0x04, 0x00, 0x00, // Image size = 1024
        0x00, 0x00, 0x00, 0x00, // X pixels per meter
        0x00, 0x00, 0x00, 0x00, // Y pixels per meter
        0x02, 0x00, 0x00, 0x00, // Colors used = 2
        0x00, 0x00, 0x00, 0x00  // Colors important
    };
    fwrite(info_hdr, 1, sizeof(info_hdr), fp);

    // 8-byte Palette (Color 0 = Black, Color 1 = White)
    uint8_t palette[8] = {
        0x00, 0x00, 0x00, 0x00,
        0xFF, 0xFF, 0xFF, 0x00
    };
    fwrite(palette, 1, sizeof(palette), fp);

    // 1024 bytes bitmap data (64 rows of 16 bytes each)
    // In bottom-up BMP, row 0 in file is bottom row (y=63)
    // Row 63 in file is top row (y=0)
    // Let's write byte 0x80 to first byte of top row (Row 63 in file)
    // 0x80 has MSB set. Bit reversal -> 0x01 (LSB set)
    uint8_t rows[1024];
    memset(rows, 0, sizeof(rows));
    // Row 63 is at offset 63 * 16 = 1008
    rows[63 * 16] = 0x80;
    // Row 0 in file (y=63 on screen)
    rows[0] = 0x03; // binary 00000011 -> bit reversed 11000000 (0xC0)

    fwrite(rows, 1, sizeof(rows), fp);
    fclose(fp);
}

static void create_test_bmp_24bit(const char* filepath, int width, int height) {
    FILE* fp = fopen(filepath, "wb");
    assert(fp != NULL);

    size_t row_stride = ((size_t)(width * 3 + 3) / 4) * 4;
    uint32_t image_size = (uint32_t)(row_stride * height);
    uint32_t file_size = 14 + 40 + image_size;

    uint8_t file_hdr[14] = {
        'B', 'M',
        (uint8_t)(file_size & 0xFF), (uint8_t)((file_size >> 8) & 0xFF),
        (uint8_t)((file_size >> 16) & 0xFF), (uint8_t)((file_size >> 24) & 0xFF),
        0x00, 0x00, 0x00, 0x00,
        54, 0x00, 0x00, 0x00
    };
    fwrite(file_hdr, 1, sizeof(file_hdr), fp);

    uint8_t info_hdr[40] = {0};
    info_hdr[0] = 40;
    info_hdr[4] = (uint8_t)(width & 0xFF); info_hdr[5] = (uint8_t)((width >> 8) & 0xFF);
    info_hdr[8] = (uint8_t)(height & 0xFF); info_hdr[9] = (uint8_t)((height >> 8) & 0xFF);
    info_hdr[12] = 1;
    info_hdr[14] = 24;
    info_hdr[20] = (uint8_t)(image_size & 0xFF); info_hdr[21] = (uint8_t)((image_size >> 8) & 0xFF);
    fwrite(info_hdr, 1, sizeof(info_hdr), fp);

    uint8_t* row = (uint8_t*)calloc(1, row_stride);
    for (int y = 0; y < height; y++) {
        uint8_t val = (y >= height / 2) ? 0xFF : 0x00;
        for (int x = 0; x < width; x++) {
            row[x * 3] = val;
            row[x * 3 + 1] = val;
            row[x * 3 + 2] = val;
        }
        fwrite(row, 1, row_stride, fp);
    }
    free(row);
    fclose(fp);
}

static void create_test_bmp_32bit(const char* filepath, int width, int height) {
    FILE* fp = fopen(filepath, "wb");
    assert(fp != NULL);

    size_t row_stride = (size_t)width * 4;
    uint32_t image_size = (uint32_t)(row_stride * height);
    uint32_t file_size = 14 + 40 + image_size;

    uint8_t file_hdr[14] = {
        'B', 'M',
        (uint8_t)(file_size & 0xFF), (uint8_t)((file_size >> 8) & 0xFF),
        (uint8_t)((file_size >> 16) & 0xFF), (uint8_t)((file_size >> 24) & 0xFF),
        0x00, 0x00, 0x00, 0x00,
        54, 0x00, 0x00, 0x00
    };
    fwrite(file_hdr, 1, sizeof(file_hdr), fp);

    uint8_t info_hdr[40] = {0};
    info_hdr[0] = 40;
    info_hdr[4] = (uint8_t)(width & 0xFF); info_hdr[5] = (uint8_t)((width >> 8) & 0xFF);
    info_hdr[8] = (uint8_t)(height & 0xFF); info_hdr[9] = (uint8_t)((height >> 8) & 0xFF);
    info_hdr[12] = 1;
    info_hdr[14] = 32;
    info_hdr[20] = (uint8_t)(image_size & 0xFF); info_hdr[21] = (uint8_t)((image_size >> 8) & 0xFF);
    fwrite(info_hdr, 1, sizeof(info_hdr), fp);

    uint8_t* row = (uint8_t*)calloc(1, row_stride);
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            bool is_lit = (y == height - 1 && x == 0);
            row[x * 4] = is_lit ? 0xFF : 0;
            row[x * 4 + 1] = is_lit ? 0xFF : 0;
            row[x * 4 + 2] = is_lit ? 0xFF : 0;
            row[x * 4 + 3] = 0xFF;
        }
        fwrite(row, 1, row_stride, fp);
    }
    free(row);
    fclose(fp);
}

static void create_test_bmp_8bit(const char* filepath, int width, int height) {
    FILE* fp = fopen(filepath, "wb");
    assert(fp != NULL);

    size_t row_stride = ((size_t)(width + 3) / 4) * 4;
    uint32_t image_size = (uint32_t)(row_stride * height);
    uint32_t file_size = 14 + 40 + 1024 + image_size;

    uint8_t file_hdr[14] = {
        'B', 'M',
        (uint8_t)(file_size & 0xFF), (uint8_t)((file_size >> 8) & 0xFF),
        (uint8_t)((file_size >> 16) & 0xFF), (uint8_t)((file_size >> 24) & 0xFF),
        0x00, 0x00, 0x00, 0x00,
        (uint8_t)((54 + 1024) & 0xFF), (uint8_t)(((54 + 1024) >> 8) & 0xFF), 0x00, 0x00
    };
    fwrite(file_hdr, 1, sizeof(file_hdr), fp);

    uint8_t info_hdr[40] = {0};
    info_hdr[0] = 40;
    info_hdr[4] = (uint8_t)(width & 0xFF); info_hdr[5] = (uint8_t)((width >> 8) & 0xFF);
    info_hdr[8] = (uint8_t)(height & 0xFF); info_hdr[9] = (uint8_t)((height >> 8) & 0xFF);
    info_hdr[12] = 1;
    info_hdr[14] = 8;
    info_hdr[20] = (uint8_t)(image_size & 0xFF); info_hdr[21] = (uint8_t)((image_size >> 8) & 0xFF);
    info_hdr[32] = 0; info_hdr[33] = 1;
    fwrite(info_hdr, 1, sizeof(info_hdr), fp);

    uint8_t palette[1024];
    for (int i = 0; i < 256; i++) {
        palette[i * 4] = (uint8_t)i;
        palette[i * 4 + 1] = (uint8_t)i;
        palette[i * 4 + 2] = (uint8_t)i;
        palette[i * 4 + 3] = 0;
    }
    fwrite(palette, 1, sizeof(palette), fp);

    uint8_t* row = (uint8_t*)calloc(1, row_stride);
    for (int y = 0; y < height; y++) {
        uint8_t idx = (y >= height / 2) ? 255 : 0;
        memset(row, idx, width);
        fwrite(row, 1, row_stride, fp);
    }
    free(row);
    fclose(fp);
}

static void create_test_bmp_inverted_palette_1bit(const char* filepath) {
    FILE* fp = fopen(filepath, "wb");
    assert(fp != NULL);

    uint8_t file_hdr[14] = {
        'B', 'M',
        0x3E, 0x04, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00,
        0x3E, 0x00, 0x00, 0x00
    };
    fwrite(file_hdr, 1, sizeof(file_hdr), fp);

    uint8_t info_hdr[40] = {0};
    info_hdr[0] = 40;
    info_hdr[4] = 128; info_hdr[8] = 64;
    info_hdr[12] = 1; info_hdr[14] = 1;
    info_hdr[20] = 0x00; info_hdr[21] = 0x04;
    info_hdr[32] = 2;
    fwrite(info_hdr, 1, sizeof(info_hdr), fp);

    uint8_t palette[8] = {
        0xFF, 0xFF, 0xFF, 0x00,
        0x00, 0x00, 0x00, 0x00
    };
    fwrite(palette, 1, sizeof(palette), fp);

    uint8_t rows[1024];
    memset(rows, 0, sizeof(rows));
    fwrite(rows, 1, sizeof(rows), fp);
    fclose(fp);
}

int main(int argc, char** argv) {
    (void)argc; (void)argv;
    printf("=== Running Animation Engine Unit Tests ===\n");

    // 1. Header Spec Verification
    printf("[1/5] Verifying AnimHeader specification...\n");
    assert(sizeof(AnimHeader) == 16);
    assert(ANIM_MAGIC == 0x4D4E4151);
    assert(ANIM_VERSION == 1);
    assert(ANIM_WIDTH == 128);
    assert(ANIM_HEIGHT == 64);
    assert(ANIM_FRAME_BYTES == 1024);
    printf("  PASS: Header size (16 bytes), magic (QANM), and geometry (128x64) verified.\n");

    // 2. Multi-Frame .anim Playback & State Machine Test
    printf("[2/5] Testing multi-frame .anim playback & controls...\n");
    const char* anim_file = "tests/test_sample.anim";
    create_test_anim(anim_file, 5, 50, ANIM_FLAG_LOOP);

    assert(animEngine.open(anim_file) == true);
    assert(animEngine.isOpen() == true);
    assert(animEngine.isBmpFormat() == false);
    assert(animEngine.getTotalFrames() == 5);
    assert(animEngine.getCurrentFrame() == 0);
    assert(animEngine.getEffectiveDelayMs() == 50);
    assert(animEngine.isLooping() == true);
    assert(animEngine.isPlaying() == true);
    assert(animEngine.isPaused() == false);

    // Verify first frame buffer content (0x01)
    const uint8_t* fb = animEngine.getFrameBuffer();
    assert(fb[0] == 0x01 && fb[1023] == 0x01);

    // Test step forward & backward
    animEngine.stepForward();
    assert(animEngine.getCurrentFrame() == 1);
    assert(animEngine.getFrameBuffer()[0] == 0x02);

    animEngine.stepBackward();
    assert(animEngine.getCurrentFrame() == 0);
    assert(animEngine.getFrameBuffer()[0] == 0x01);

    // Test seek
    assert(animEngine.seekFrame(4) == true);
    assert(animEngine.getCurrentFrame() == 4);
    assert(animEngine.getFrameBuffer()[0] == 0x05);
    assert(animEngine.seekFrame(5) == false); // Out of bounds

    // Test pause / resume / toggle
    animEngine.pause();
    assert(animEngine.isPaused() == true);
    assert(animEngine.isPlaying() == false);

    animEngine.resume();
    assert(animEngine.isPaused() == false);
    assert(animEngine.isPlaying() == true);

    animEngine.togglePlayPause();
    assert(animEngine.isPaused() == true);
    animEngine.togglePlayPause();
    assert(animEngine.isPaused() == false);

    // Test speed multipliers
    animEngine.setSpeedMultiplier(1.0f);
    assert(animEngine.getEffectiveDelayMs() == 50);

    animEngine.cycleSpeed(); // 1.0 -> 1.5
    assert(animEngine.getSpeedMultiplier() == 1.5f);
    assert(animEngine.getEffectiveDelayMs() == (uint16_t)(50.0f / 1.5f));

    animEngine.cycleSpeed(); // 1.5 -> 2.0
    assert(animEngine.getSpeedMultiplier() == 2.0f);
    assert(animEngine.getEffectiveDelayMs() == 25);

    animEngine.cycleSpeed(); // 2.0 -> 0.5
    assert(animEngine.getSpeedMultiplier() == 0.5f);
    assert(animEngine.getEffectiveDelayMs() == 100);

    animEngine.cycleSpeed(); // 0.5 -> 1.0
    assert(animEngine.getSpeedMultiplier() == 1.0f);

    animEngine.close();
    assert(animEngine.isOpen() == false);
    unlink(anim_file);
    printf("  PASS: Multi-frame .anim playback, step, seek, and speed scaling verified.\n");

    // 3. 1-Bit Windows BMP Parser & Bit Reversal Test
    printf("[3/5] Testing 1-bit BMP parser & MSB-to-LSB bit conversion...\n");
    const char* bmp_file = "tests/test_sample.bmp";
    create_test_bmp(bmp_file);

    assert(animEngine.open(bmp_file) == true);
    assert(animEngine.isOpen() == true);
    assert(animEngine.isBmpFormat() == true);
    assert(animEngine.getTotalFrames() == 1);
    assert(animEngine.getCurrentFrame() == 0);

    // Row 0 in display (row 63 in file) had 0x80 -> should be 0x01 in XBM
    const uint8_t* bmp_fb = animEngine.getFrameBuffer();
    assert(bmp_fb[0] == 0x01);

    // Row 63 in display (row 0 in file) had 0x03 -> bit reversed to 0xC0
    assert(bmp_fb[63 * 16] == 0xC0);

    animEngine.close();
    unlink(bmp_file);

    // 3b. Multi-Format BMP Photos Test (24-bit, 32-bit, 8-bit, and Inverted Palettes)
    const char* bmp24_file = "tests/test_24bit.bmp";
    create_test_bmp_24bit(bmp24_file, 128, 64);
    assert(animEngine.open(bmp24_file) == true);
    assert(animEngine.isBmpFormat() == true);
    bmp_fb = animEngine.getFrameBuffer();
    assert(bmp_fb[0] == 0xFF);
    assert(bmp_fb[63 * 16] == 0x00);
    animEngine.close();
    unlink(bmp24_file);

    const char* bmp32_file = "tests/test_32bit.bmp";
    create_test_bmp_32bit(bmp32_file, 128, 64);
    assert(animEngine.open(bmp32_file) == true);
    assert(animEngine.isBmpFormat() == true);
    bmp_fb = animEngine.getFrameBuffer();
    assert((bmp_fb[0] & 0x01) != 0);
    animEngine.close();
    unlink(bmp32_file);

    const char* bmp8_file = "tests/test_8bit.bmp";
    create_test_bmp_8bit(bmp8_file, 128, 64);
    assert(animEngine.open(bmp8_file) == true);
    assert(animEngine.isBmpFormat() == true);
    bmp_fb = animEngine.getFrameBuffer();
    assert(bmp_fb[0] == 0xFF);
    assert(bmp_fb[63 * 16] == 0x00);
    animEngine.close();
    unlink(bmp8_file);

    const char* bmp_inv_file = "tests/test_inv.bmp";
    create_test_bmp_inverted_palette_1bit(bmp_inv_file);
    assert(animEngine.open(bmp_inv_file) == true);
    assert(animEngine.isBmpFormat() == true);
    bmp_fb = animEngine.getFrameBuffer();
    assert(bmp_fb[0] == 0xFF);
    animEngine.close();
    unlink(bmp_inv_file);

    printf("  PASS: 1-bit BMP scanline parsing and MSB-to-LSB bit reversal verified.\n");

    // 4. Boot Animation Configuration Test
    printf("[4/5] Testing boot animation setup...\n");
    create_test_anim(anim_file, 3, 40, ANIM_FLAG_LOOP);
    assert(animEngine.setAsBootAnimation(anim_file) == true);
    assert(access("boot.anim", F_OK) == 0);
    unlink("boot.anim");
    unlink(anim_file);

    create_test_bmp(bmp_file);
    assert(animEngine.setAsBootAnimation(bmp_file) == true);
    assert(access("boot.bmp", F_OK) == 0);
    unlink("boot.bmp");
    unlink(bmp_file);
    printf("  PASS: setAsBootAnimation file copying and format routing verified.\n");

    // 5. Fault Injection & Malformed File Handling
    printf("[5/5] Testing fault injection & error handling...\n");
    // Non-existent file
    assert(animEngine.open("tests/nonexistent_file_xyz.anim") == false);

    // Invalid magic
    FILE* bad_fp = fopen("tests/bad_magic.anim", "wb");
    AnimHeader bad_hdr;
    bad_hdr.magic = 0xDEADBEEF;
    bad_hdr.version = 1;
    bad_hdr.width = 128;
    bad_hdr.height = 64;
    bad_hdr.frame_count = 1;
    bad_hdr.frame_delay_ms = 50;
    bad_hdr.flags = 0;
    bad_hdr.reserved = 0;
    fwrite(&bad_hdr, 1, sizeof(bad_hdr), bad_fp);
    fclose(bad_fp);
    assert(animEngine.open("tests/bad_magic.anim") == false);
    unlink("tests/bad_magic.anim");

    // Invalid dimensions
    bad_fp = fopen("tests/bad_dim.anim", "wb");
    bad_hdr.magic = ANIM_MAGIC;
    bad_hdr.width = 64; // Invalid
    bad_hdr.height = 32;
    fwrite(&bad_hdr, 1, sizeof(bad_hdr), bad_fp);
    fclose(bad_fp);
    assert(animEngine.open("tests/bad_dim.anim") == false);
    unlink("tests/bad_dim.anim");

    // Zero frames
    bad_fp = fopen("tests/zero_frame.anim", "wb");
    bad_hdr.width = 128;
    bad_hdr.height = 64;
    bad_hdr.frame_count = 0;
    fwrite(&bad_hdr, 1, sizeof(bad_hdr), bad_fp);
    fclose(bad_fp);
    assert(animEngine.open("tests/zero_frame.anim") == false);
    unlink("tests/zero_frame.anim");

    // Truncated file
    bad_fp = fopen("tests/trunc.anim", "wb");
    bad_hdr.frame_count = 1;
    fwrite(&bad_hdr, 1, sizeof(bad_hdr), bad_fp);
    uint8_t partial[100] = {0};
    fwrite(partial, 1, sizeof(partial), bad_fp); // Only 100 bytes instead of 1024
    fclose(bad_fp);
    assert(animEngine.open("tests/trunc.anim") == false);
    unlink("tests/trunc.anim");

    printf("  PASS: Corrupt magic, bad dimensions, zero frames, and truncation rejected safely.\n");

    // 6. Dual-Mode Native Color IPS Animations (QANC v2: RGB332 & 4-bit Indexed)
    printf("[6/6] Testing QANC v2 color .anim decoding (RGB332 & INDEXED4)...\n");
    assert(AnimEngine::rgb332ToRgb565(0x00) == 0x0000);
    assert(AnimEngine::rgb332ToRgb565(0xFF) == 0xFFFF);
    assert((AnimEngine::rgb332ToRgb565(0xE0) & 0xF800) == 0xF800);
    assert((AnimEngine::rgb332ToRgb565(0x1C) & 0x07E0) == 0x07E0);
    assert((AnimEngine::rgb332ToRgb565(0x03) & 0x001F) == 0x001F);

    // 6a. RGB332 120x68 multi-frame (2 frames) + seek + invert
    {
        const char* rgb332_path = "tests/test_color_rgb332_120x68.anim";
        const uint16_t w = 120, h = 68;
        const size_t px_count = (size_t)w * h;
        AnimHeader hdr;
        memset(&hdr, 0, sizeof(hdr));
        hdr.magic = ANIM_COLOR_MAGIC;
        hdr.version = ANIM_VERSION_COLOR;
        hdr.width = (uint8_t)w;
        hdr.height = (uint8_t)h;
        hdr.frame_count = 2;
        hdr.frame_delay_ms = 40;
        hdr.flags = ANIM_FLAG_LOOP;
        hdr.reserved = ANIM_FMT_RGB332;

        uint8_t* f0 = (uint8_t*)malloc(px_count);
        uint8_t* f1 = (uint8_t*)malloc(px_count);
        assert(f0 && f1);
        memset(f0, 0xE0, px_count); // pure red
        memset(f1, 0x1C, px_count); // pure green
        f0[0] = 0xFF;
        f1[px_count - 1] = 0x03;

        FILE* fp = fopen(rgb332_path, "wb");
        assert(fp != NULL);
        assert(fwrite(&hdr, sizeof(hdr), 1, fp) == 1);
        assert(fwrite(f0, 1, px_count, fp) == px_count);
        assert(fwrite(f1, 1, px_count, fp) == px_count);
        fclose(fp);

        AnimEngine eng;
        assert(eng.open(rgb332_path));
        assert(eng.isColorFormat());
        assert(eng.getPixelFormat() == ANIM_FMT_RGB332);
        assert(eng.getColorWidth() == 120);
        assert(eng.getColorHeight() == 68);
        assert(eng.getColorFrameStride() == px_count);
        assert(eng.getTotalFrames() == 2);
        assert(eng.getColorFrameBuffer() != NULL);
        assert(eng.getColorRawBuffer() != NULL);
        assert(eng.getColorFrameBuffer()[0] == 0xFFFF);
        assert(eng.getColorFrameBuffer()[1] == AnimEngine::rgb332ToRgb565(0xE0));

        assert(eng.seekFrame(1));
        assert(eng.getCurrentFrame() == 1);
        assert(eng.getColorFrameBuffer()[0] == AnimEngine::rgb332ToRgb565(0x1C));
        assert(eng.getColorFrameBuffer()[px_count - 1] == AnimEngine::rgb332ToRgb565(0x03));
        eng.close();
        assert(!eng.isColorFormat());
        assert(eng.getColorFrameBuffer() == NULL);

        // With ANIM_FLAG_INVERT enabled, white (0xFFFF) becomes black (0x0000)
        hdr.flags |= ANIM_FLAG_INVERT;
        fp = fopen(rgb332_path, "wb");
        assert(fp != NULL);
        assert(fwrite(&hdr, sizeof(hdr), 1, fp) == 1);
        assert(fwrite(f0, 1, px_count, fp) == px_count);
        assert(fwrite(f1, 1, px_count, fp) == px_count);
        fclose(fp);

        assert(eng.open(rgb332_path));
        assert(eng.getColorFrameBuffer()[0] == 0x0000);
        eng.close();

        free(f0);
        free(f1);
        remove(rgb332_path);
    }

    // 6b. Native 240x135 RGB332 frame
    {
        const char* rgb332_hd_path = "tests/test_color_rgb332_240x135.anim";
        const uint16_t w = 240, h = 135;
        const size_t px_count = (size_t)w * h;
        AnimHeader hdr;
        memset(&hdr, 0, sizeof(hdr));
        hdr.magic = ANIM_COLOR_MAGIC;
        hdr.version = ANIM_VERSION_COLOR;
        hdr.width = (uint8_t)w;
        hdr.height = (uint8_t)h;
        hdr.frame_count = 1;
        hdr.frame_delay_ms = 33;
        hdr.flags = 0;
        hdr.reserved = ANIM_FMT_RGB332;

        uint8_t* frame = (uint8_t*)malloc(px_count);
        assert(frame != NULL);
        for (size_t i = 0; i < px_count; ++i) {
            frame[i] = (uint8_t)(i & 0xFF);
        }

        FILE* fp = fopen(rgb332_hd_path, "wb");
        assert(fp != NULL);
        assert(fwrite(&hdr, sizeof(hdr), 1, fp) == 1);
        assert(fwrite(frame, 1, px_count, fp) == px_count);
        fclose(fp);

        AnimEngine eng;
        assert(eng.open(rgb332_hd_path));
        assert(eng.isColorFormat());
        assert(eng.getColorWidth() == 240);
        assert(eng.getColorHeight() == 135);
        assert(eng.getColorFrameStride() == 32400);
        assert(eng.getColorFrameBuffer()[1234] == AnimEngine::rgb332ToRgb565(frame[1234]));
        eng.close();

        free(frame);
        remove(rgb332_hd_path);
    }

    // 6c. 4-bit 16-color indexed palette frames (120x68 multi-frame + odd pixel count 239x135)
    {
        const char* idx4_path = "tests/test_color_idx4_120x68.anim";
        const uint16_t w = 120, h = 68;
        const size_t px_count = (size_t)w * h;
        const size_t nibble_bytes = (px_count + 1) / 2;
        const size_t stride = 32 + nibble_bytes;
        AnimHeader hdr;
        memset(&hdr, 0, sizeof(hdr));
        hdr.magic = ANIM_COLOR_MAGIC;
        hdr.version = ANIM_VERSION_COLOR;
        hdr.width = (uint8_t)w;
        hdr.height = (uint8_t)h;
        hdr.frame_count = 2;
        hdr.frame_delay_ms = 50;
        hdr.flags = ANIM_FLAG_LOOP;
        hdr.reserved = ANIM_FMT_INDEXED4;

        uint8_t* f0 = (uint8_t*)calloc(1, stride);
        uint8_t* f1 = (uint8_t*)calloc(1, stride);
        assert(f0 && f1);

        // Frame 0 palette: entry 0 = 0x1234, entry 1 = 0xABCD, entry 15 = 0xF800
        uint16_t pal0[16] = { 0x1234, 0xABCD, 0x07E0, 0x001F };
        pal0[15] = 0xF800;
        memcpy(f0, pal0, 32);
        // Byte 0 of nibbles: even pixel 0 -> idx 15 (0xF800), odd pixel 1 -> idx 1 (0xABCD)
        f0[32] = 0xF1;
        // Byte 1: even pixel 2 -> idx 2 (0x07E0), odd pixel 3 -> idx 3 (0x001F)
        f0[33] = 0x23;

        // Frame 1 palette: distinct colors
        uint16_t pal1[16] = { 0xFFFF, 0x0000, 0x55AA };
        memcpy(f1, pal1, 32);
        f1[32] = 0x02; // even pixel 0 -> 0xFFFF, odd pixel 1 -> 0x55AA

        FILE* fp = fopen(idx4_path, "wb");
        assert(fp != NULL);
        assert(fwrite(&hdr, sizeof(hdr), 1, fp) == 1);
        assert(fwrite(f0, 1, stride, fp) == stride);
        assert(fwrite(f1, 1, stride, fp) == stride);
        fclose(fp);

        AnimEngine eng;
        assert(eng.open(idx4_path));
        assert(eng.isColorFormat());
        assert(eng.getPixelFormat() == ANIM_FMT_INDEXED4);
        assert(eng.getColorFrameStride() == stride);
        assert(eng.getColorFrameBuffer()[0] == 0xF800);
        assert(eng.getColorFrameBuffer()[1] == 0xABCD);
        assert(eng.getColorFrameBuffer()[2] == 0x07E0);
        assert(eng.getColorFrameBuffer()[3] == 0x001F);

        assert(eng.seekFrame(1));
        assert(eng.getColorFrameBuffer()[0] == 0xFFFF);
        assert(eng.getColorFrameBuffer()[1] == 0x55AA);
        eng.close();
        free(f0);
        free(f1);
        remove(idx4_path);

        // Odd pixel count (239x135 -> 32265 pixels -> 16133 packed nibble bytes)
        const char* idx4_odd_path = "tests/test_color_idx4_239x135.anim";
        const size_t odd_px = 239u * 135u;
        const size_t odd_stride = 32 + (odd_px + 1) / 2;
        hdr.width = 239;
        hdr.height = 135;
        hdr.frame_count = 1;
        uint8_t* fodd = (uint8_t*)calloc(1, odd_stride);
        assert(fodd != NULL);
        uint16_t odd_pal[16] = { 0x0000, 0x07E0 };
        memcpy(fodd, odd_pal, 32);
        fodd[odd_stride - 1] = 0x10; // last even pixel (index odd_px - 1) -> idx 1 (0x07E0)
        fp = fopen(idx4_odd_path, "wb");
        assert(fp != NULL);
        assert(fwrite(&hdr, sizeof(hdr), 1, fp) == 1);
        assert(fwrite(fodd, 1, odd_stride, fp) == odd_stride);
        fclose(fp);

        assert(eng.open(idx4_odd_path));
        assert(eng.getColorFrameStride() == odd_stride);
        assert(eng.getColorFrameBuffer()[odd_px - 1] == 0x07E0);
        eng.close();
        free(fodd);
        remove(idx4_odd_path);
    }

    // 6d. Fault injection on QANC v2 color headers & truncated payloads
    {
        const char* bad_color_path = "tests/test_color_bad.anim";
        AnimEngine eng;
        AnimHeader bad;
        memset(&bad, 0, sizeof(bad));
        bad.magic = ANIM_COLOR_MAGIC;
        bad.version = ANIM_VERSION_COLOR;
        bad.width = 120;
        bad.height = 68;
        bad.frame_count = 1;
        bad.reserved = 99; // invalid pixel format
        FILE* fp = fopen(bad_color_path, "wb");
        assert(fp != NULL);
        fwrite(&bad, sizeof(bad), 1, fp);
        fclose(fp);
        assert(!eng.open(bad_color_path));

        // Oversized width (> 240)
        bad.reserved = ANIM_FMT_RGB332;
        bad.width = 241;
        fp = fopen(bad_color_path, "wb");
        fwrite(&bad, sizeof(bad), 1, fp);
        fclose(fp);
        assert(!eng.open(bad_color_path));

        // Wrong version for color magic
        bad.width = 120;
        bad.version = 1;
        fp = fopen(bad_color_path, "wb");
        fwrite(&bad, sizeof(bad), 1, fp);
        fclose(fp);
        assert(!eng.open(bad_color_path));

        // Truncated RGB332 frame payload
        bad.version = ANIM_VERSION_COLOR;
        fp = fopen(bad_color_path, "wb");
        fwrite(&bad, sizeof(bad), 1, fp);
        uint8_t partial[100] = {0};
        fwrite(partial, 1, sizeof(partial), fp);
        fclose(fp);
        assert(!eng.open(bad_color_path));

        remove(bad_color_path);
    }
    printf("  PASS: QANC v2 RGB332 & 4-bit indexed color decoding, seeking, and fault checks passed.\n");

    printf("\nALL ANIMATION ENGINE TESTS PASSED!\n");
    return 0;
}
