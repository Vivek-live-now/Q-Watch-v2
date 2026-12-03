#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "anim_engine.h"
#include "qlink.h"
#include "wireless_recon.h"

static void build_anim_header(uint8_t* out, uint32_t magic, uint16_t version,
                              uint8_t w, uint8_t h, uint16_t frames,
                              uint16_t delay_ms, uint16_t flags, uint16_t fmt) {
    memset(out, 0, 16);
    out[0] = (uint8_t)(magic & 0xFF);
    out[1] = (uint8_t)((magic >> 8) & 0xFF);
    out[2] = (uint8_t)((magic >> 16) & 0xFF);
    out[3] = (uint8_t)((magic >> 24) & 0xFF);
    out[4] = (uint8_t)(version & 0xFF);
    out[5] = (uint8_t)((version >> 8) & 0xFF);
    out[6] = w;
    out[7] = h;
    out[8] = (uint8_t)(frames & 0xFF);
    out[9] = (uint8_t)((frames >> 8) & 0xFF);
    out[10] = (uint8_t)(delay_ms & 0xFF);
    out[11] = (uint8_t)((delay_ms >> 8) & 0xFF);
    out[12] = (uint8_t)(flags & 0xFF);
    out[13] = (uint8_t)((flags >> 8) & 0xFF);
    out[14] = (uint8_t)(fmt & 0xFF);
    out[15] = (uint8_t)((fmt >> 8) & 0xFF);
}

int main() {
    printf("=== Q-WATCH v2 LAYER 6 HOST UNIT TESTS ===\n\n");

    QLinkEngine engine;
    uint16_t out_frames = 0, out_delay = 0;
    String err;

    // 1. Legacy QANM v1 validation
    printf("[1/4] Testing QLinkEngine::validateAnimHeader() for legacy QANM v1...\n");
    {
        size_t sz = 16 + 2 * 1024;
        uint8_t* buf = (uint8_t*)calloc(1, sz);
        assert(buf != nullptr);
        build_anim_header(buf, ANIM_MAGIC, ANIM_VERSION, 128, 64, 2, 0, ANIM_FLAG_LOOP, ANIM_FMT_1BIT);
        assert(engine.validateAnimHeader(buf, sz, out_frames, out_delay, &err));
        assert(out_frames == 2);
        assert(out_delay == 50); // default fallback when header delay == 0
        free(buf);
    }
    printf("  PASS: QANM v1 (128x64, 2 frames) validated cleanly.\n");

    // 2. Native Color QANC v2 RGB332 validation (120x68 & 240x135)
    printf("[2/4] Testing QLinkEngine::validateAnimHeader() for QANC v2 RGB332...\n");
    {
        size_t sz_120 = 16 + (size_t)2 * (120 * 68);
        uint8_t* buf = (uint8_t*)calloc(1, sz_120);
        assert(buf != nullptr);
        build_anim_header(buf, ANIM_COLOR_MAGIC, ANIM_VERSION_COLOR, 120, 68, 2, 40, ANIM_FLAG_LOOP, ANIM_FMT_RGB332);
        assert(engine.validateAnimHeader(buf, sz_120, out_frames, out_delay, &err));
        assert(out_frames == 2);
        assert(out_delay == 40);

        // Header-only validation mode (16-byte header + total file length)
        assert(engine.validateAnimHeader(buf, sz_120 + 64, out_frames, out_delay, &err, true));
        assert(!engine.validateAnimHeader(buf, sz_120 - 1, out_frames, out_delay, &err, true));
        free(buf);

        uint8_t hd_hdr[16];
        build_anim_header(hd_hdr, ANIM_COLOR_MAGIC, ANIM_VERSION_COLOR, 240, 135, 1, 33, 0, ANIM_FMT_RGB332);
        assert(engine.validateAnimHeader(hd_hdr, 16 + 240 * 135, out_frames, out_delay, &err, true));
    }
    printf("  PASS: QANC v2 RGB332 (120x68 & 240x135) validated cleanly.\n");

    // 3. Native Color QANC v2 INDEXED4 validation & fault rejection
    printf("[3/4] Testing QANC v2 INDEXED4 validation & fault rejection...\n");
    {
        size_t stride_120 = 32 + ((120u * 68u + 1u) / 2u);
        size_t sz_idx = 16 + 3 * stride_120;
        uint8_t hdr[16];
        build_anim_header(hdr, ANIM_COLOR_MAGIC, ANIM_VERSION_COLOR, 120, 68, 3, 50, ANIM_FLAG_LOOP, ANIM_FMT_INDEXED4);
        assert(engine.validateAnimHeader(hdr, sz_idx, out_frames, out_delay, &err, true));
        assert(out_frames == 3 && out_delay == 50);

        // Odd pixel geometry (239x135 -> 32265 px -> 16133 nibble bytes)
        size_t stride_odd = 32 + ((239u * 135u + 1u) / 2u);
        build_anim_header(hdr, ANIM_COLOR_MAGIC, ANIM_VERSION_COLOR, 239, 135, 1, 25, 0, ANIM_FMT_INDEXED4);
        assert(engine.validateAnimHeader(hdr, 16 + stride_odd, out_frames, out_delay, &err, true));

        // Faults: wrong version, oversized dimensions, invalid pixel format, zero frames
        build_anim_header(hdr, ANIM_COLOR_MAGIC, 1, 120, 68, 1, 50, 0, ANIM_FMT_INDEXED4);
        assert(!engine.validateAnimHeader(hdr, 16 + stride_120, out_frames, out_delay, &err, true));

        build_anim_header(hdr, ANIM_COLOR_MAGIC, ANIM_VERSION_COLOR, 241, 135, 1, 50, 0, ANIM_FMT_INDEXED4);
        assert(!engine.validateAnimHeader(hdr, 16 + stride_120, out_frames, out_delay, &err, true));

        build_anim_header(hdr, ANIM_COLOR_MAGIC, ANIM_VERSION_COLOR, 120, 68, 1, 50, 0, 99);
        assert(!engine.validateAnimHeader(hdr, 16 + stride_120, out_frames, out_delay, &err, true));

        build_anim_header(hdr, ANIM_COLOR_MAGIC, ANIM_VERSION_COLOR, 120, 68, 0, 50, 0, ANIM_FMT_INDEXED4);
        assert(!engine.validateAnimHeader(hdr, 16, out_frames, out_delay, &err, true));
    }
    printf("  PASS: QANC v2 INDEXED4 geometries & corrupt header rejections verified.\n");

    // 4. WirelessRecon Lifecycle & QLink Compact Telemetry Coherence
    printf("[4/4] Testing WirelessRecon scan/monitor transitions & QLink telemetry...\n");
    {
        WirelessRecon recon;
        recon.begin();
        recon.startBleScan();
        assert(recon.isBleScanning());
        recon.testInjectBleTarget("QLink-Phone", "AA:BB:CC:DD:EE:FF", -48);
        recon.stopBleScan();
        assert(!recon.isBleScanning());
        assert(recon.getBleTargetCount() == 1);

        recon.startDeauthMonitor(6);
        assert(recon.isDeauthMonitorActive());
        recon.stopDeauthMonitor();
        assert(!recon.isDeauthMonitorActive());

        recon.startPacketMonitor(11);
        assert(recon.isPacketMonitorActive());
        recon.stopPacketMonitor();
        assert(!recon.isPacketMonitorActive());

        QLinkCompactTelemetry telem;
        engine.fillCompactTelemetry(telem);
        assert(telem.magic == QLINK_MAGIC);
    }
    printf("  PASS: WirelessRecon & QLink compact telemetry state transitions verified.\n");

    printf("\nALL LAYER 6 HOST TESTS PASSED!\n");
    return 0;
}
