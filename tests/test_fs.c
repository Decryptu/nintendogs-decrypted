#include "narc.h"
#include "nds_rom.h"
#include "nitro_compress.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond)                                                                      \
    do {                                                                                 \
        if (!(cond)) {                                                                   \
            fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #cond);             \
            return 1;                                                                    \
        }                                                                                \
    } while (0)

static void wr16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

/* Build a minimal synthetic .nds image in memory with:
 * - Game code "ADGE", valid header CRC16
 * - 1 ARM9 overlay entry (overlay_id=0, ram_addr=0x0215A0A0, file_id=0)
 * - Root dir (0xF000): file "hello.txt" (id=1), subdir "Audio" (0xF001)
 * - Subdir "Audio" (0xF001): file "sound_data.sdat" (id=2)
 */
static int test_nds_rom_and_nitrofs(void) {
    uint8_t rom_buf[2048];
    memset(rom_buf, 0, sizeof(rom_buf));

    memcpy(rom_buf + 0x000, "NINTENDOGS", 10);
    memcpy(rom_buf + 0x00C, "ADGE", 4);
    memcpy(rom_buf + 0x010, "01", 2);
    wr32(rom_buf + 0x020, 0x0200); /* arm9_rom_offset */
    wr32(rom_buf + 0x024, 0x02000800);
    wr32(rom_buf + 0x028, 0x02000000);
    wr32(rom_buf + 0x02C, 0x100);

    const uint32_t ov_off = 0x0300;
    const uint32_t fnt_off = 0x0340;
    const uint32_t fat_off = 0x03C0;
    const uint32_t data_off = 0x0400;

    wr32(rom_buf + 0x040, fnt_off);
    wr32(rom_buf + 0x044, 0x80);
    wr32(rom_buf + 0x048, fat_off);
    wr32(rom_buf + 0x04C, 3 * 8); /* 3 FAT entries: ov0, hello.txt, sound_data.sdat */
    wr32(rom_buf + 0x050, ov_off);
    wr32(rom_buf + 0x054, 32); /* 1 overlay entry */
    wr32(rom_buf + 0x080, sizeof(rom_buf));
    wr32(rom_buf + 0x084, 0x200);

    uint16_t crc = nds_crc16(rom_buf, 0x15E);
    wr16(rom_buf + 0x15E, crc);

    /* Overlay 0 entry */
    wr32(rom_buf + ov_off + 0, 0);
    wr32(rom_buf + ov_off + 4, 0x0215A0A0);
    wr32(rom_buf + ov_off + 8, 16);
    wr32(rom_buf + ov_off + 12, 4);
    wr32(rom_buf + ov_off + 24, 0); /* file_id = 0 */

    /* FNT: 2 directories (0xF000 root, 0xF001 Audio) */
    uint8_t *fnt = rom_buf + fnt_off;
    /* Main table: 2 * 8 = 16 bytes */
    wr32(fnt + 0, 16); /* root subtable offset */
    wr16(fnt + 4, 1);  /* first file_id = 1 (id 0 is overlay) */
    wr16(fnt + 6, 2);  /* total dirs = 2 */

    wr32(fnt + 8, 40);     /* Audio subtable offset */
    wr16(fnt + 12, 2);     /* first file_id = 2 */
    wr16(fnt + 14, 0xF000); /* parent = root */

    /* Root subtable at offset 16 */
    size_t p = 16;
    fnt[p++] = 9; /* file len 9: "hello.txt" */
    memcpy(fnt + p, "hello.txt", 9);
    p += 9;
    fnt[p++] = (uint8_t)(0x80u | 5u); /* dir len 5: "Audio" */
    memcpy(fnt + p, "Audio", 5);
    p += 5;
    wr16(fnt + p, 0xF001);
    p += 2;
    fnt[p++] = 0; /* end */

    /* Audio subtable at offset 40 */
    p = 40;
    fnt[p++] = 15; /* file len 15: "sound_data.sdat" */
    memcpy(fnt + p, "sound_data.sdat", 15);
    p += 15;
    fnt[p++] = 0; /* end */

    /* File payloads */
    const char *ov_payload = "OVERLAY0_BYTES!!";
    const char *hello_payload = "Hello NitroFS!";
    const char *sdat_payload = "SDAT_TEST";

    memcpy(rom_buf + data_off + 0, ov_payload, 16);
    memcpy(rom_buf + data_off + 32, hello_payload, 14);
    memcpy(rom_buf + data_off + 64, sdat_payload, 9);

    /* FAT entries */
    wr32(rom_buf + fat_off + 0, data_off + 0);
    wr32(rom_buf + fat_off + 4, data_off + 16);
    wr32(rom_buf + fat_off + 8, data_off + 32);
    wr32(rom_buf + fat_off + 12, data_off + 46);
    wr32(rom_buf + fat_off + 16, data_off + 64);
    wr32(rom_buf + fat_off + 20, data_off + 73);

    NdsRom *rom = nds_rom_open_memory(rom_buf, sizeof(rom_buf), true);
    CHECK(rom != NULL);
    CHECK(nds_rom_verify_header_crc(rom));
    CHECK(strcmp(nds_rom_header(rom)->game_code, "ADGE") == 0);
    CHECK(nds_rom_file_count(rom) == 3);
    CHECK(nds_rom_arm9_overlay_count(rom) == 1);

    NdsOverlayEntry ov;
    CHECK(nds_rom_get_arm9_overlay(rom, 0, &ov));
    CHECK(ov.overlay_id == 0 && ov.ram_addr == 0x0215A0A0 && ov.file_id == 0);

    /* Case-insensitive path lookup */
    NdsFileInfo fi;
    CHECK(nds_rom_find_file(rom, "/HELLO.TXT", &fi));
    CHECK(fi.file_id == 1 && fi.size == 14);

    char out_buf[32] = {0};
    CHECK(nds_rom_read_file(rom, fi.file_id, out_buf, sizeof(out_buf)) == 14);
    CHECK(memcmp(out_buf, hello_payload, 14) == 0);

    /* Range read */
    char sub_buf[16] = {0};
    CHECK(nds_rom_read_file_range(rom, fi.file_id, 6, sub_buf, 7) == 7);
    CHECK(memcmp(sub_buf, "NitroFS", 7) == 0);

    /* Nested path lookup */
    CHECK(nds_rom_find_file(rom, "/Audio/sound_data.sdat", &fi));
    CHECK(fi.file_id == 2 && fi.size == 9);
    memset(out_buf, 0, sizeof(out_buf));
    CHECK(nds_rom_read_file(rom, fi.file_id, out_buf, sizeof(out_buf)) == 9);
    CHECK(memcmp(out_buf, sdat_payload, 9) == 0);

    /* Directory listing */
    NdsDirEntry entries[4];
    CHECK(nds_rom_find_dir(rom, "/audio") == 0xF001);
    CHECK(nds_rom_list_dir(rom, 0xF000, entries, 4) == 2);
    CHECK(!entries[0].is_directory && strcmp(entries[0].name, "hello.txt") == 0);
    CHECK(entries[1].is_directory && strcmp(entries[1].name, "Audio") == 0 && entries[1].id == 0xF001);

    /* Missing file returns false */
    CHECK(!nds_rom_find_file(rom, "/Audio/does_not_exist.bin", &fi));

    nds_rom_close(rom);
    return 0;
}

static int test_narc_reader(void) {
    /* Minimal NARC with 2 files + FNTB names ("a.bin", "b.bin") */
    uint8_t buf[256];
    memset(buf, 0, sizeof(buf));

    /* Header (16 bytes) */
    memcpy(buf + 0, "NARC", 4);
    wr16(buf + 4, 0xFEFF);
    wr16(buf + 6, 0x0100);
    wr32(buf + 8, 128);
    wr16(buf + 12, 16);
    wr16(buf + 14, 3);

    /* BTAF chunk at 16 (size 28: 8 hdr + 4 count + 2*8 entries) */
    size_t pos = 16;
    memcpy(buf + pos, "BTAF", 4);
    wr32(buf + pos + 4, 28);
    wr32(buf + pos + 8, 2);
    wr32(buf + pos + 12, 0);
    wr32(buf + pos + 16, 4);
    wr32(buf + pos + 20, 4);
    wr32(buf + pos + 24, 9);
    pos += 28;

    /* BTNF chunk at 44 (size 32: 8 hdr + 8 dir entry + 13 subtable + pad) */
    memcpy(buf + pos, "BTNF", 4);
    wr32(buf + pos + 4, 32);
    uint8_t *fnt = buf + pos + 8;
    wr32(fnt + 0, 8);
    wr16(fnt + 4, 0);
    wr16(fnt + 6, 1);
    fnt[8] = 5;
    memcpy(fnt + 9, "a.bin", 5);
    fnt[14] = 5;
    memcpy(fnt + 15, "b.bin", 5);
    fnt[20] = 0;
    pos += 32;

    /* GMIF chunk at 76 (size 20: 8 hdr + 9 bytes data + pad) */
    memcpy(buf + pos, "GMIF", 4);
    wr32(buf + pos + 4, 20);
    memcpy(buf + pos + 8, "AAAA", 4);
    memcpy(buf + pos + 12, "BBBBB", 5);

    NarcArchive narc;
    CHECK(narc_open(&narc, buf, sizeof(buf)));
    CHECK(narc.file_count == 2);

    NarcFileView v;
    CHECK(narc_get_file_by_id(&narc, 0, &v));
    CHECK(v.size == 4 && memcmp(v.data, "AAAA", 4) == 0);

    CHECK(narc_find_file(&narc, "/B.BIN", &v));
    CHECK(v.file_id == 1 && v.size == 5 && memcmp(v.data, "BBBBB", 5) == 0);
    return 0;
}

static int test_decompression(void) {
    /* 1. LZ77: decompress "ABCABCABC" (9 bytes):
     *    flags = 0b00010000 (3 literals 'A','B','C', then 1 match disp=3 (encoded 2), len=6 (encoded 3))
     *    pair: b0 = (3 << 4) | 0 = 0x30, b1 = 0x02
     */
    uint8_t lz_src[] = {
        0x10, 0x09, 0x00, 0x00, /* header: LZ77, size 9 */
        0x10,                   /* flags: bit 4 set (4th token is match) */
        'A', 'B', 'C',
        0x30, 0x02              /* len=3+3=6, disp=2+1=3 */
    };
    uint8_t out[32] = {0};
    CHECK(nitro_uncomp_get_size(lz_src, sizeof(lz_src)) == 9);
    CHECK(nitro_uncomp_auto(lz_src, sizeof(lz_src), out, sizeof(out)) == 9);
    CHECK(memcmp(out, "ABCABCABC", 9) == 0);

    /* 2. RLE: decompress "XYZZZZZ" (7 bytes):
     *    uncompressed run of 2 (flag 0x01): 'X', 'Y'
     *    compressed run of 5 (flag 0x80 | 2 = 0x82): 'Z'
     */
    uint8_t rle_src[] = {
        0x30, 0x07, 0x00, 0x00, /* header: RLE, size 7 */
        0x01, 'X', 'Y',
        0x82, 'Z'
    };
    memset(out, 0, sizeof(out));
    CHECK(nitro_uncomp_auto(rle_src, sizeof(rle_src), out, sizeof(out)) == 7);
    CHECK(memcmp(out, "XYZZZZZ", 7) == 0);

    /* 3. Huffman 8-bit: 2-symbol tree ('A' on 0, 'B' on 1) -> decompress "ABBA" (4 bytes):
     *    tree_size_byte = 1 -> tree_size = 4 bytes at offset 4..7:
     *      [4] = 1 (tree size)
     *      [5] = root node: both children are leaves (0x80 | 0x40 = 0xC0), offset=0 -> next = 0 + 2 = 2
     *      [6] = padding
     *      [7] = left leaf 'A' (tree_base + 2 = 5 + 2 = 7)
     *      [8] = right leaf 'B' (tree_base + 3 = 5 + 3 = 8)
     *    Wait: tree_size = (src[4] + 1) * 2 = (2 + 1) * 2 = 6 bytes -> data starts at 4 + 6 = 10
     */
    uint8_t huff_src[] = {
        0x28, 0x04, 0x00, 0x00, /* header: Huff8, size 4 */
        0x02,                   /* tree size = (2+1)*2 = 6 bytes (offsets 4..9) */
        0xC0, 0x00, 'A', 'B', 0x00,
        0x00, 0x00, 0x00, 0x60  /* 32-bit LE word 0x60000000 -> top bits 0,1,1,0 = A,B,B,A */
    };
    memset(out, 0, sizeof(out));
    CHECK(nitro_uncomp_auto(huff_src, sizeof(huff_src), out, sizeof(out)) == 4);
    CHECK(memcmp(out, "ABBA", 4) == 0);

    return 0;
}

int main(void) {
    if (test_nds_rom_and_nitrofs() != 0) {
        return 1;
    }
    if (test_narc_reader() != 0) {
        return 1;
    }
    if (test_decompression() != 0) {
        return 1;
    }
    printf("All M1.2 FS tests passed!\n");
    return 0;
}
