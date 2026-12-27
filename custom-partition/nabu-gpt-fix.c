/* nabu-gpt-fix: expand GPT entry array from its current count to 64 entries
 * and write the 11 GiB start + <userdata_bytes> Android userdata +
 * <system_bytes> hakios_system + remainder hakios_data layout.
 *
 * Usage: nabu-gpt-fix <disk> [userdata_bytes] [system_bytes]
 *        (defaults: 60 GiB userdata, 4980736000 bytes hakios_system)
 * The caller passes the exact Android userdata and hakios_system sizes in
 * bytes; the start is fixed at 11 GiB and hakios_data takes the rest of
 * last_usable. All values are 4096 B aligned.
 *
 * Trust the primary GPT header that the device already exposes; do not impose
 * strict geometry checks. The backup header/array are derived from the primary.
 * 4096 B logical sectors, 64 x 128 B entries.
 */
#define _LARGEFILE64_SOURCE
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SEC 4096
#define WINDOW (6 * SEC)
#define COUNT 64
#define ESIZE 128
#define TABLE (COUNT * ESIZE)
#define GIB (1ULL << 30)

typedef struct __attribute__((packed)) {
    uint8_t sig[8];
    uint32_t rev, size, crc, reserved;
    uint64_t current, backup, first, last_usable;
    uint8_t guid[16];
    uint64_t entry_lba;
    uint32_t count, entry_size, array_crc;
} Header;

typedef struct __attribute__((packed)) {
    uint8_t type[16], guid[16];
    uint64_t start, end, attrs;
    uint16_t name[36];
} Entry;

_Static_assert(sizeof(Header) == 92, "header size");
_Static_assert(sizeof(Entry) == 128, "entry size");

static const uint8_t USER_TYPE[16] = {
    0xAF, 0x3D, 0xC6, 0x0F, 0x83, 0x84, 0x72, 0x47,
    0x8E, 0x79, 0x3D, 0x69, 0xD8, 0x47, 0x7D, 0xE4
};

static uint32_t crc_table[256];
static void crc_init(void) {
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320U ^ (c >> 1)) : (c >> 1);
        crc_table[i] = c;
    }
}
static uint32_t crc32(const void *buf, size_t len) {
    const uint8_t *p = buf;
    uint32_t c = 0xFFFFFFFFU;
    for (size_t i = 0; i < len; i++) c = crc_table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFU;
}
static void hdr_crc(Header *h) {
    h->crc = 0;
    h->crc = crc32(h, h->size);
}
static void set_name(Entry *e, const char *name) {
    memset(e->name, 0, sizeof(e->name));
    for (int i = 0; name[i] && i < 36; i++) e->name[i] = (uint8_t)name[i];
}
static void rand_guid(uint8_t g[16]) {
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd >= 0) {
        ssize_t n = read(fd, g, 16);
        close(fd);
        if (n == 16) { g[6] = (uint8_t)((g[6] & 0x0F) | 0x40); g[8] = (uint8_t)((g[8] & 0x3F) | 0x80); return; }
    }
    for (int i = 0; i < 16; i++) g[i] = (uint8_t)(rand() & 0xFF);
    g[6] = (uint8_t)((g[6] & 0x0F) | 0x40);
    g[8] = (uint8_t)((g[8] & 0x3F) | 0x80);
}

int main(int argc, char **argv) {
    crc_init();
    if (argc < 2 || argc > 4) { fprintf(stderr, "usage: nabu-gpt-fix <disk> [userdata_bytes] [system_bytes]\n"); return 64; }
    const char *disk = argv[1];
    uint64_t ud_size_b = (argc >= 3) ? strtoull(argv[2], NULL, 10) : 60 * GIB;
    uint64_t sys_size_b = (argc >= 4) ? strtoull(argv[3], NULL, 10) : 4980736000ULL;
    if (ud_size_b == 0 || ud_size_b % SEC || sys_size_b == 0 || sys_size_b % SEC) {
        fprintf(stderr, "ABORT: userdata and hakios_system sizes must be positive multiples of 4096 bytes\n"); return 1;
    }
    int fd = open(disk, O_RDWR);
    if (fd < 0) { perror("open"); return 1; }
    off64_t bytes = lseek64(fd, 0, SEEK_END);
    if (bytes < 0 || bytes % SEC) { fprintf(stderr, "bad disk size\n"); return 1; }
    uint64_t sectors = (uint64_t)bytes / SEC;
    uint64_t last = sectors - 1;

    uint8_t primary[WINDOW], backup[WINDOW];
    if (pread(fd, primary, WINDOW, 0) != WINDOW) { perror("pread primary"); return 1; }
    Header ph;
    memcpy(&ph, primary + SEC, sizeof(ph));
    if (memcmp(ph.sig, "EFI PART", 8)) {
        fprintf(stderr, "ABORT: no GPT signature at LBA 1\n"); return 1;
    }
    if (ph.size < sizeof(Header) || ph.size > SEC) {
        fprintf(stderr, "ABORT: unsupported GPT header size %u\n", ph.size); return 1;
    }
    if (ph.count < 1 || ph.count > COUNT || ph.entry_size != ESIZE) {
        fprintf(stderr, "ABORT: unexpected entry count %u / size %u\n", ph.count, ph.entry_size); return 1;
    }
    uint32_t old_count = ph.count;
    size_t old_table = (size_t)old_count * ESIZE;
    /* Keep the device's own first_usable_lba and last_usable (Samsung nabu uses
     * first=6, last_usable=last-5, not the generic 4 / last-3). */
    uint64_t last_usable = ph.last_usable;
    printf("PRIMARY: rev=%08X size=%u crc=%08X current=%llu backup=%llu "
           "first=%llu last_usable=%llu entry_lba=%llu count=%u array_crc=%08X\n",
           ph.rev, ph.size, ph.crc, (unsigned long long)ph.current,
           (unsigned long long)ph.backup, (unsigned long long)ph.first,
           (unsigned long long)ph.last_usable, (unsigned long long)ph.entry_lba,
           old_count, ph.array_crc);

    Entry entries[COUNT];
    memset(entries, 0, sizeof(entries));
    if (crc32(primary + 2 * SEC, old_table) == ph.array_crc) {
        memcpy(entries, primary + 2 * SEC, old_table);
        printf("Entry array source: primary (%u entries, CRC OK)\n", old_count);
    } else {
        /* Try backup entry array using the primary's declared backup LBA. */
        uint64_t blba = (ph.backup > 6 && ph.backup <= last) ? ph.backup : last;
        uint64_t bstart = blba - 5;
        if (pread(fd, backup, WINDOW, (off64_t)bstart * SEC) != WINDOW) {
            perror("pread backup"); return 1;
        }
        Header bh;
        memcpy(&bh, backup + 5 * SEC, sizeof(bh));
        if (crc32(backup + 3 * SEC, old_table) == ph.array_crc) {
            memcpy(entries, backup + 3 * SEC, old_table);
            printf("Entry array source: backup (%u entries, CRC OK)\n", old_count);
        } else {
            fprintf(stderr, "ABORT: entry array CRC mismatch on both copies\n"); return 1;
        }
    }
    printf("disk %s: %llu B, %llu sectors, last_usable=%llu, entries=%u -> 64\n",
           disk, (unsigned long long)bytes, (unsigned long long)sectors,
           (unsigned long long)last_usable, old_count);

    uint64_t blba = (ph.backup > 6 && ph.backup <= last) ? ph.backup : last;
    /* 64-entry backup array occupies blba-2 and blba-1; never let usable data reach it. */
    if (blba - 2 <= last_usable) last_usable = blba - 3;

    uint64_t ud_start = 11 * GIB / SEC;
    uint64_t ud_size = ud_size_b / SEC;
    uint64_t sys_start = ud_start + ud_size;
    uint64_t sys_size = sys_size_b / SEC;
    uint64_t data_start = sys_start + sys_size;
    if (data_start >= last_usable) { fprintf(stderr, "disk too small for userdata + hakios_system\n"); return 1; }
    printf("Android userdata size: %llu B (%llu GiB)\n",
           (unsigned long long)ud_size_b, (unsigned long long)(ud_size_b / GIB));

    /* Safety: partitions 1..30 must not cross the 11 GiB start. */
    static const uint8_t zero[16] = {0};
    for (unsigned i = 0; i < old_count; i++) {
        const Entry *e = &entries[i];
        if (!memcmp(e->type, zero, 16)) continue;
        char name[37] = {0};
        for (int k = 0; k < 36; k++) name[k] = (char)e->name[k];
        if (i + 1 <= 30 && e->end >= ud_start) {
            fprintf(stderr, "ABORT: entry %u (%s) ends at %llu >= 11 GiB\n",
                    i + 1, name, (unsigned long long)e->end);
            return 1;
        }
        if ((i + 1 == 31 || i + 1 == 32 || i + 1 == 33) &&
            strcmp(name, "userdata") && strcmp(name, "hakios_system") && strcmp(name, "hakios_data")) {
            fprintf(stderr, "ABORT: entry %u is %s, not a HakiOS-managed partition\n", i + 1, name);
            return 1;
        }
    }

    uint8_t ud_guid[16];
    int have_ud_guid = 0;
    if (old_count >= 31) memcpy(ud_guid, entries[30].guid, 16), have_ud_guid = 1;

    struct { int num; const char *name; uint64_t start, end; } rows[3] = {
        {31, "userdata",      ud_start,   sys_start - 1},
        {32, "hakios_system", sys_start,  data_start - 1},
        {33, "hakios_data",   data_start, last_usable}
    };
    for (int i = 0; i < 3; i++) {
        Entry *e = &entries[rows[i].num - 1];
        memset(e, 0, sizeof(*e));
        memcpy(e->type, USER_TYPE, 16);
        if (i == 0 && have_ud_guid) memcpy(e->guid, ud_guid, 16); else rand_guid(e->guid);
        e->start = rows[i].start;
        e->end = rows[i].end;
        e->attrs = 0;
        set_name(e, rows[i].name);
        printf("%2d %-14s %12llu .. %12llu  (start %llu B, %.2f GiB)\n",
               rows[i].num, rows[i].name, (unsigned long long)rows[i].start,
               (unsigned long long)rows[i].end,
               (unsigned long long)(rows[i].start * SEC),
               (double)((rows[i].end - rows[i].start + 1) * SEC) / (double)GIB);
    }

    /* Derive both headers from the primary header; keep its disk GUID,
     * first_usable_lba and last_usable. */
    uint32_t array_crc = crc32(entries, TABLE);
    Header bh = ph;
    ph.count = bh.count = COUNT;
    ph.entry_size = bh.entry_size = ESIZE;
    ph.last_usable = bh.last_usable = last_usable;
    ph.array_crc = bh.array_crc = array_crc;
    ph.current = 1; ph.backup = blba; ph.entry_lba = 2;
    bh.current = blba; bh.backup = 1; bh.entry_lba = blba - 2;
    hdr_crc(&ph); hdr_crc(&bh);

    /* Write only the array and header sectors, backup first, then primary.
     * This never touches the device's first_usable_lba or last_usable sector. */
    if (pwrite(fd, entries, TABLE, (off64_t)(blba - 2) * SEC) != TABLE ||
        pwrite(fd, &bh, sizeof(bh), (off64_t)blba * SEC) != sizeof(bh) ||
        pwrite(fd, entries, TABLE, 2 * SEC) != TABLE ||
        pwrite(fd, &ph, sizeof(ph), SEC) != sizeof(ph)) {
        perror("pwrite"); return 1;
    }
    fsync(fd);
    close(fd);
    printf("GPT expanded to 64 entries and written; backup GPT written first.\n");
    return 0;
}
