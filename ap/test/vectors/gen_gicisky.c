/* Writes the Gicisky 2.9" BWRY test vectors (README.md here): what esl_gicisky.c packs
 * from a set of pictures, and every write and wait of one transfer. Another
 * implementation of the protocol (Home Assistant's, in Python) checks itself against the
 * file, so it sends the same bytes as the AP.
 *
 *   gen_gicisky OUT.json
 *
 * The pictures are described, not stored: the file says how to make each input
 * (README.md, "Inputs"), with its SHA-256, and holds the packed framebuffer. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esl_gicisky.h"
#include "sha256.h"

#define PLANE (ESL_GICISKY_WIDTH * ESL_GICISKY_COL_BYTES) /* 4736 */
#define SEND_SEED 5u

/* ---- inputs ------------------------------------------------------------------------ */

/* x = x * 1103515245 + 12345 (mod 2^32), the byte is bits 16-23 of the new x */
static void lcg_fill(uint8_t *buf, size_t len, uint32_t seed)
{
    uint32_t x = seed;
    for (size_t i = 0; i < len; i++) {
        x = x * 1103515245u + 12345u;
        buf[i] = (uint8_t)(x >> 16);
    }
}

/* Sets the pixels x0..x0+w-1, y0..y0+h-1 in one plane (column by column, 16 bytes a
   column, the top pixel in the most significant bit) */
static void plane_rect(uint8_t *plane, unsigned x0, unsigned y0, unsigned w, unsigned h)
{
    for (unsigned x = x0; x < x0 + w; x++)
        for (unsigned y = y0; y < y0 + h; y++)
            plane[x * ESL_GICISKY_COL_BYTES + (y >> 3)] |= (uint8_t)(1u << (7u - (y & 7u)));
}

typedef struct {
    const char *kind; /* "fill", "rect", "lcg" */
    unsigned a, b, c, d; /* fill: a = byte; rect: x, y, w, h; lcg: a = seed */
} spec_t;

static void make_plane(uint8_t *plane, const spec_t *s)
{
    memset(plane, 0, PLANE);
    if (!strcmp(s->kind, "fill"))
        memset(plane, (int)s->a, PLANE);
    else if (!strcmp(s->kind, "rect"))
        plane_rect(plane, s->a, s->b, s->c, s->d);
    else
        lcg_fill(plane, PLANE, s->a);
}

static void put_spec(FILE *f, const spec_t *s)
{
    if (!strcmp(s->kind, "fill"))
        fprintf(f, "{\"fill\": %u}", s->a);
    else if (!strcmp(s->kind, "rect"))
        fprintf(f, "{\"rect\": [%u, %u, %u, %u]}", s->a, s->b, s->c, s->d);
    else
        fprintf(f, "{\"lcg\": %u}", s->a);
}

/* ---- output -------------------------------------------------------------------------- */

static void put_hex(FILE *f, const uint8_t *d, size_t n)
{
    for (size_t i = 0; i < n; i++)
        fprintf(f, "%02x", d[i]);
}

static void put_sha(FILE *f, const uint8_t *d, size_t n)
{
    uint8_t h[32];
    sha256(d, n, h);
    fputc('"', f);
    put_hex(f, h, sizeof h);
    fputc('"', f);
}

static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static void put_b64(FILE *f, const uint8_t *d, size_t n)
{
    fputc('"', f);
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)d[i] << 16;
        if (i + 1 < n)
            v |= (uint32_t)d[i + 1] << 8;
        if (i + 2 < n)
            v |= d[i + 2];
        fputc(B64[(v >> 18) & 63], f);
        fputc(B64[(v >> 12) & 63], f);
        fputc(i + 1 < n ? B64[(v >> 6) & 63] : '=', f);
        fputc(i + 2 < n ? B64[v & 63] : '=', f);
    }
    fputc('"', f);
}

/* ---- the packing cases ------------------------------------------------------------- */

typedef struct {
    const char *name, *about;
    unsigned planes; /* 1, 2 or 3 */
    spec_t spec[3];
} plane_case_t;

static const plane_case_t PLANE_CASES[] = {
    {"white", "no ink: every pixel white (0x55)", 3, {{"fill", 0, 0, 0, 0}, {"fill", 0, 0, 0, 0}, {"fill", 0, 0, 0, 0}}},
    {"black", "the black plane full: every pixel black (0x00)", 3, {{"fill", 255, 0, 0, 0}, {"fill", 0, 0, 0, 0}, {"fill", 0, 0, 0, 0}}},
    {"red", "the red plane full: every pixel red (0xff)", 3, {{"fill", 0, 0, 0, 0}, {"fill", 255, 0, 0, 0}, {"fill", 0, 0, 0, 0}}},
    {"yellow", "the yellow plane full: every pixel yellow (0xaa)", 3, {{"fill", 0, 0, 0, 0}, {"fill", 0, 0, 0, 0}, {"fill", 255, 0, 0, 0}}},
    {"square", "a 60 x 60 black square at the top-left (the check in docs/gicisky-296-bwry.md)", 3,
     {{"rect", 0, 0, 60, 60}, {"fill", 0, 0, 0, 0}, {"fill", 0, 0, 0, 0}}},
    {"overlap", "black, red and yellow boxes that overlap: red wins over yellow, yellow over black", 3,
     {{"rect", 10, 10, 120, 70}, {"rect", 70, 40, 100, 60}, {"rect", 110, 0, 80, 128}}},
    {"random3", "three pseudo-random planes: every combination of the three bits", 3,
     {{"lcg", 1, 0, 0, 0}, {"lcg", 2, 0, 0, 0}, {"lcg", 3, 0, 0, 0}}},
    {"random2", "two pseudo-random planes (black, red): a model without yellow", 2,
     {{"lcg", 1, 0, 0, 0}, {"lcg", 2, 0, 0, 0}, {"fill", 0, 0, 0, 0}}},
    {"random1", "one pseudo-random plane (black): a black and white model", 1,
     {{"lcg", 1, 0, 0, 0}, {"fill", 0, 0, 0, 0}, {"fill", 0, 0, 0, 0}}},
};

static uint8_t in[3 * PLANE];
static uint8_t fb[ESL_GICISKY_FB_SIZE];

static int write_plane_cases(FILE *f)
{
    fprintf(f, "  \"pack_planes\": [\n");
    size_t n = sizeof PLANE_CASES / sizeof PLANE_CASES[0];
    for (size_t i = 0; i < n; i++) {
        const plane_case_t *c = &PLANE_CASES[i];
        for (unsigned p = 0; p < c->planes; p++)
            make_plane(in + p * PLANE, &c->spec[p]);
        size_t len = c->planes * PLANE;
        if (!esl_gicisky_pack_planes(in, len, fb)) {
            fprintf(stderr, "pack_planes refused case %s\n", c->name);
            return -1;
        }
        fprintf(f, "    {\n      \"name\": \"%s\",\n      \"about\": \"%s\",\n      \"planes\": [", c->name, c->about);
        for (unsigned p = 0; p < c->planes; p++) {
            if (p)
                fprintf(f, ", ");
            put_spec(f, &c->spec[p]);
        }
        fprintf(f, "],\n      \"input_sha256\": ");
        put_sha(f, in, len);
        fprintf(f, ",\n      \"fb_sha256\": ");
        put_sha(f, fb, sizeof fb);
        fprintf(f, ",\n      \"fb\": ");
        put_b64(f, fb, sizeof fb);
        fprintf(f, "\n    }%s\n", i + 1 < n ? "," : "");
    }
    fprintf(f, "  ],\n");
    return 0;
}

/* ---- the logical 2-bit cases ------------------------------------------------------- */

static void set_logical(uint8_t *buf, unsigned x, unsigned y, uint8_t v)
{
    unsigned idx = y * ESL_GICISKY_WIDTH + x;
    buf[idx >> 2] |= (uint8_t)(v << (6u - 2u * (idx & 3u)));
}

static int write_logical_cases(FILE *f)
{
    fprintf(f, "  \"pack_logical_2bpp\": [\n");
    /* quadrants: black top-left, white top-right, yellow bottom-left, red bottom-right */
    memset(in, 0, ESL_GICISKY_FB_SIZE);
    for (unsigned y = 0; y < ESL_GICISKY_HEIGHT; y++)
        for (unsigned x = 0; x < ESL_GICISKY_WIDTH; x++)
            set_logical(in, x, y, x < ESL_GICISKY_WIDTH / 2
                                      ? (y < ESL_GICISKY_HEIGHT / 2 ? ESL_GICISKY_BLACK : ESL_GICISKY_YELLOW)
                                      : (y < ESL_GICISKY_HEIGHT / 2 ? ESL_GICISKY_WHITE : ESL_GICISKY_RED));
    if (!esl_gicisky_pack_logical_2bpp(in, ESL_GICISKY_FB_SIZE, fb))
        return -1;
    fprintf(f, "    {\n      \"name\": \"quadrants\",\n      \"about\": \"black top-left, white top-right, "
               "yellow bottom-left, red bottom-right (the check in docs/gicisky-296-bwry.md)\",\n"
               "      \"logical\": {\"quadrants\": [0, 1, 2, 3]},\n      \"input_sha256\": ");
    put_sha(f, in, ESL_GICISKY_FB_SIZE);
    fprintf(f, ",\n      \"fb_sha256\": ");
    put_sha(f, fb, sizeof fb);
    fprintf(f, ",\n      \"fb\": ");
    put_b64(f, fb, sizeof fb);
    fprintf(f, "\n    },\n");

    lcg_fill(in, ESL_GICISKY_FB_SIZE, 4);
    if (!esl_gicisky_pack_logical_2bpp(in, ESL_GICISKY_FB_SIZE, fb))
        return -1;
    fprintf(f, "    {\n      \"name\": \"random\",\n      \"about\": \"a pseudo-random logical image: every value "
               "at every position in a byte\",\n      \"logical\": {\"lcg\": 4},\n      \"input_sha256\": ");
    put_sha(f, in, ESL_GICISKY_FB_SIZE);
    fprintf(f, ",\n      \"fb_sha256\": ");
    put_sha(f, fb, sizeof fb);
    fprintf(f, ",\n      \"fb\": ");
    put_b64(f, fb, sizeof fb);
    fprintf(f, "\n    }\n  ],\n");
    return 0;
}

/* ---- the transfer ------------------------------------------------------------------ */

/* A fake tag: records every write and wait as a step, and answers each wait */
static struct {
    FILE *f;
    unsigned steps;
} rec;

static void step_sep(void)
{
    fprintf(rec.f, "%s\n      ", rec.steps++ ? "," : "");
}

static bool rec_write(void *ctx, esl_gicisky_chan_t chan, const uint8_t *data, size_t len)
{
    (void)ctx;
    step_sep();
    fprintf(rec.f, "{\"write\": \"%s\", \"data\": \"", chan == ESL_GICISKY_CMD ? "FEF1" : "FEF2");
    put_hex(rec.f, data, len);
    fprintf(rec.f, "\"}");
    return true;
}

static bool rec_wait(void *ctx, const uint8_t *prefix, size_t len)
{
    (void)ctx;
    step_sep();
    fprintf(rec.f, "{\"wait\": \"FEF1\", \"prefix\": \"");
    put_hex(rec.f, prefix, len);
    fprintf(rec.f, "\"}");
    return true;
}

static int write_send(FILE *f)
{
    static const esl_gicisky_io_t io = {NULL, rec_write, rec_wait};
    lcg_fill(fb, sizeof fb, SEND_SEED);
    fprintf(f, "  \"send\": {\n    \"about\": \"every write (characteristic, bytes) and every wait (a "
               "notification on FEF1 that starts with prefix) of one transfer, in order; the central "
               "disconnects after the last step and the tag then refreshes\",\n");
    fprintf(f, "    \"fb\": {\"lcg\": %u},\n    \"fb_sha256\": ", SEND_SEED);
    put_sha(f, fb, sizeof fb);
    fprintf(f, ",\n    \"steps\": [");
    rec.f = f;
    rec.steps = 0;
    if (esl_gicisky_send(&io, fb, sizeof fb) != ESL_GICISKY_SENT)
        return -1;
    fprintf(f, "\n    ]\n  }\n");
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: gen_gicisky OUT.json\n");
        return 2;
    }
    FILE *f = fopen(argv[1], "w");
    if (!f) {
        perror(argv[1]);
        return 1;
    }
    fprintf(f, "{\n  \"about\": \"Gicisky/PICKSMART 2.9-inch BWRY test vectors, written by "
               "ap/test/vectors/gen_gicisky.c from ap/components/esl_core/esl_gicisky.c; do not edit. "
               "How to read them: ap/test/vectors/README.md\",\n");
    fprintf(f, "  \"model\": \"gicisky-29-bwry\",\n");
    fprintf(f, "  \"width\": %u,\n  \"height\": %u,\n  \"col_bytes\": %u,\n  \"fb_size\": %u,\n",
            ESL_GICISKY_WIDTH, ESL_GICISKY_HEIGHT, ESL_GICISKY_COL_BYTES, ESL_GICISKY_FB_SIZE);
    fprintf(f, "  \"chunk\": %u,\n  \"chunks\": %u,\n", ESL_GICISKY_CHUNK, ESL_GICISKY_CHUNKS);
    int rc = write_plane_cases(f) || write_logical_cases(f) || write_send(f);
    fprintf(f, "}\n");
    if (fclose(f) != 0 || rc) {
        fprintf(stderr, "gen_gicisky: failed\n");
        return 1;
    }
    return 0;
}
