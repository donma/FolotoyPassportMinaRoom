#include "mina_records.h"
#include "tjpgd.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const unsigned char *data;
    size_t size, pos;
    unsigned pixels;
    unsigned char coverage[240 * 320];
} test_input_t;

static size_t read_input(JDEC *jd, uint8_t *dst, size_t n)
{
    test_input_t *in = jd->device;
    if (n > in->size - in->pos) n = in->size - in->pos;
    if (dst) memcpy(dst, in->data + in->pos, n);
    in->pos += n;
    return n;
}

static int check_mcu(JDEC *jd, void *pixels, JRECT *r)
{
    test_input_t *in = jd->device;
    assert(pixels && r->left <= r->right && r->top <= r->bottom);
    assert(r->right < 240 && r->bottom < 320 && r->bottom - r->top < 16);
    for (unsigned y = r->top; y <= r->bottom; ++y) {
        for (unsigned x = r->left; x <= r->right; ++x) {
            assert(in->coverage[y * 240 + x] == 0);
            in->coverage[y * 240 + x] = 1;
            in->pixels++;
        }
    }
    return 1;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *f = fopen(argv[1], "rb");
    assert(f && fseek(f, 0, SEEK_END) == 0);
    long size = ftell(f);
    assert(size > 0 && size <= 5075000 && fseek(f, 0, SEEK_SET) == 0);
    unsigned char *pack = malloc((size_t)size);
    assert(pack && fread(pack, 1, size, f) == (size_t)size);
    fclose(f);
    static test_input_t in;
    static uint32_t pool[6144 / 4];
    size_t end = 0;
    unsigned total_frames = 0;
    for (unsigned room = 0; room < MINA_ROOMS; ++room) {
        assert(mina_frame_counts[room] > 0 && mina_frame_counts[room] <= MINA_FRAMES);
        for (unsigned frame = 0; frame < mina_frame_counts[room] + 2; ++frame) {
            ++total_frames;
            mina_record_t r = mina_records[room][frame];
            if (frame == 1) {
                assert(r.offset == mina_records[room][0].offset &&
                       r.length == mina_records[room][0].length);
            } else {
                assert(r.offset == end && r.length > 0 && r.length <= (size_t)size - end);
                end += r.length;
            }
            memset(&in, 0, sizeof(in));
            in.data = pack + r.offset;
            in.size = r.length;
            JDEC jd = {0};
            assert(jd_prepare(&jd, read_input, pool, sizeof(pool), &in) == JDR_OK);
            assert(jd.width == 240 && jd.height == 320 && jd.msx <= 2 && jd.msy <= 2);
            assert(jd_decomp(&jd, check_mcu, 0) == JDR_OK);
            assert(in.pixels == 240 * 320);
        }
    }
    assert(end == (size_t)size);
    free(pack);
    printf("PASS: %u rooms, %u frames, %ld bytes\n", MINA_ROOMS,
           total_frames, size);
    return 0;
}
