/* Parts of a disc's file replaced by a mod's (native/core/xdvdfs.c, pieces). */
#include "native/core/xdvdfs.h"

#include <assert.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void nc_log(const char *tag, const char *fmt, ...)
{
    (void)tag;
    (void)fmt;
}

#define SEC 2048u
#define FILE_SIZE 10000u

static uint8_t file_byte(uint32_t i)
{
    return (uint8_t)(i * 7 + (i >> 8));
}

static void host_file(const char *path, uint8_t fill, unsigned n)
{
    FILE *f = fopen(path, "wb");
    assert(f);
    for (unsigned i = 0; i < n; i++) {
        fputc(fill, f);
    }
    fclose(f);
}

int main(void)
{
    char iso[] = "/tmp/piece_iso_XXXXXX", a[] = "/tmp/piece_a_XXXXXX", b[] = "/tmp/piece_b_XXXXXX";
    const int fd = mkstemp(iso);
    close(mkstemp(a));
    close(mkstemp(b));
    assert(fd >= 0);
    uint8_t *img = calloc(1, 64 * SEC);
    memcpy(img + 32 * SEC, "MICROSOFT*XBOX*MEDIA", 20);
    memcpy(img + 32 * SEC + 0x7EC, "MICROSOFT*XBOX*MEDIA", 20);
    const uint32_t root[2] = {40, SEC}, ent[2] = {41, FILE_SIZE};
    memcpy(img + 32 * SEC + 20, root, 8);
    memset(img + 40 * SEC, 0xFF, SEC);
    memset(img + 40 * SEC, 0, 4);
    memcpy(img + 40 * SEC + 4, ent, 8);
    img[40 * SEC + 12] = 0;
    img[40 * SEC + 13] = 7;
    memcpy(img + 40 * SEC + 14, "big.pak", 7);
    for (uint32_t i = 0; i < FILE_SIZE; i++) {
        img[41 * SEC + i] = file_byte(i);
    }
    assert(write(fd, img, 64 * SEC) == (ssize_t)(64 * SEC));
    free(img);

    NcDisc d = {0};
    NcDiscFile f;
    static uint8_t buf[20000];
    assert(nc_disc_open(&d, fd));
    host_file(a, 0xAA, 3000);
    host_file(b, 0xBB, 500);
    nc_disc_overlay_seal(&d);
    assert(!nc_disc_overlay_piece(&d, "none.pak", 0, a));
    assert(!nc_disc_overlay_piece(&d, "big.pak", 0, "/tmp/piece_none"));
    assert(nc_disc_overlay_piece(&d, "\\BIG.pak", 4000, a));
    assert(nc_disc_find(&d, "big.pak", &f) && f.size == FILE_SIZE);
    for (unsigned via = 0; via < 2; via++) {
        bool (*rd)(const NcDisc *, const NcDiscFile *, uint64_t, void *, size_t) =
            via ? nc_disc_read_file : nc_disc_read;
        for (uint32_t off = 0; off < FILE_SIZE; off += 777) {
            const uint32_t n = FILE_SIZE - off < 2500 ? FILE_SIZE - off : 2500;
            assert(rd(&d, &f, off, buf, n));
            for (uint32_t i = 0; i < n; i++) {
                const uint32_t at = off + i;
                assert(buf[i] == (at >= 4000 && at < 7000 ? 0xAA : file_byte(at)));
            }
        }
        assert(!rd(&d, &f, FILE_SIZE - 10, buf, 11));
    }
    /* one past the end: longer, zeros between; a later one over an earlier */
    assert(nc_disc_overlay_piece(&d, "big.pak", 12000, b));
    assert(nc_disc_overlay_piece(&d, "big.pak", 6900, b));
    assert(nc_disc_find(&d, "big.pak", &f) && f.size == 12500);
    assert(nc_disc_read_file(&d, &f, 0, buf, 12500));
    for (uint32_t i = 0; i < 12500; i++) {
        const uint8_t want = i >= 12000 || (i >= 6900 && i < 7400) ? 0xBB
                             : i >= 4000 && i < 7000               ? 0xAA
                             : i < FILE_SIZE                       ? file_byte(i)
                                                                   : 0;
        assert(buf[i] == want);
    }
    /* the disc's own stays what it was */
    assert(nc_disc_find_orig(&d, "big.pak", &f) && f.size == FILE_SIZE);
    assert(nc_disc_read_orig(&d, &f, 4000, buf, 100) && buf[0] == file_byte(4000));
    unlink(iso);
    unlink(a);
    unlink(b);
    puts("ok");
    return 0;
}
