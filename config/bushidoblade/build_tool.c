/* Standalone PlayStation build helper for bushidoblade (strict ISO C99, zero external deps). */
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void die(const char *msg) {
    fprintf(stderr, "error: %s\n", msg);
    exit(1);
}

static void *xmalloc(size_t n) {
    void *p = malloc(n ? n : 1);
    if (!p) die("out of memory");
    return p;
}

static void *xrealloc(void *ptr, size_t n) {
    void *p = realloc(ptr, n ? n : 1);
    if (!p) die("out of memory");
    return p;
}

static inline uint16_t rd_u16le(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static inline uint32_t rd_u32le(const uint8_t *p) {
    return (uint32_t)p[0]
        | ((uint32_t)p[1] << 8)
        | ((uint32_t)p[2] << 16)
        | ((uint32_t)p[3] << 24);
}

static inline uint16_t rd_u16be(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static inline uint32_t rd_u32be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24)
        | ((uint32_t)p[1] << 16)
        | ((uint32_t)p[2] << 8)
        | (uint32_t)p[3];
}

static inline void wr_u16le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
}

static inline void wr_u32le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
    p[2] = (uint8_t)((v >> 16) & 0xffu);
    p[3] = (uint8_t)((v >> 24) & 0xffu);
}

static inline void wr_u32be(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xffu);
    p[1] = (uint8_t)((v >> 16) & 0xffu);
    p[2] = (uint8_t)((v >> 8) & 0xffu);
    p[3] = (uint8_t)(v & 0xffu);
}

static uint8_t *read_file_all(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "error: cannot open %s for reading\n", path);
        exit(1);
    }
    size_t cap = 4096, len = 0;
    uint8_t *buf = (uint8_t *)xmalloc(cap + 1);
    for (;;) {
        if (len == cap) {
            cap *= 2;
            buf = (uint8_t *)xrealloc(buf, cap + 1);
        }
        size_t got = fread(buf + len, 1, cap - len, f);
        len += got;
        if (got == 0) {
            if (ferror(f)) {
                fclose(f);
                free(buf);
                fprintf(stderr, "error: read failed on %s\n", path);
                exit(1);
            }
            break;
        }
    }
    fclose(f);
    buf[len] = 0;
    *out_len = len;
    return buf;
}

static void write_file_all(const char *path, const void *data, size_t len) {
    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "error: cannot open %s for writing\n", path);
        exit(1);
    }
    if (len > 0 && fwrite(data, 1, len, f) != len) {
        fclose(f);
        fprintf(stderr, "error: write failed on %s\n", path);
        exit(1);
    }
    if (fclose(f) != 0) {
        fprintf(stderr, "error: close failed on %s\n", path);
        exit(1);
    }
}

static uint64_t parse_u64(const char *s) {
    if (!s) die("empty integer argument");
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) die("empty integer argument");
    char *end = NULL;
    int base = 10;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) base = 16;
    unsigned long long v = strtoull(s, &end, base);
    if (!end) die("invalid integer");
    while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n') end++;
    if (*end != '\0') {
        fprintf(stderr, "error: invalid integer: %s\n", s);
        exit(1);
    }
    return (uint64_t)v;
}

/* FIPS 180-4 SHA-256 */
typedef struct {
    uint32_t h[8];
    uint64_t bits;
    uint8_t buf[64];
    size_t len;
} Sha256Ctx;

static const uint32_t SHA256_K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

static inline uint32_t rotr32(uint32_t x, unsigned n) {
    return (x >> n) | (x << (32u - n));
}

static void sha256_init(Sha256Ctx *c) {
    c->h[0] = 0x6a09e667u; c->h[1] = 0xbb67ae85u;
    c->h[2] = 0x3c6ef372u; c->h[3] = 0xa54ff53au;
    c->h[4] = 0x510e527fu; c->h[5] = 0x9b05688cu;
    c->h[6] = 0x1f83d9abu; c->h[7] = 0x5be0cd19u;
    c->bits = 0;
    c->len = 0;
}

static void sha256_block(Sha256Ctx *c, const uint8_t b[64]) {
    uint32_t w[64];
    int i;
    for (i = 0; i < 16; i++) w[i] = rd_u32be(b + i * 4);
    for (i = 16; i < 64; i++) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = c->h[0], bb = c->h[1], cc = c->h[2], d = c->h[3];
    uint32_t e = c->h[4], f = c->h[5], g = c->h[6], h = c->h[7];
    for (i = 0; i < 64; i++) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + SHA256_K[i] + w[i];
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & bb) ^ (a & cc) ^ (bb & cc);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = cc; cc = bb; bb = a; a = t1 + t2;
    }
    c->h[0] += a; c->h[1] += bb; c->h[2] += cc; c->h[3] += d;
    c->h[4] += e; c->h[5] += f; c->h[6] += g; c->h[7] += h;
}

static void sha256_update(Sha256Ctx *c, const uint8_t *data, size_t len) {
    c->bits += (uint64_t)len * 8u;
    while (len > 0) {
        size_t take = 64 - c->len;
        if (take > len) take = len;
        memcpy(c->buf + c->len, data, take);
        c->len += take;
        data += take;
        len -= take;
        if (c->len == 64) {
            sha256_block(c, c->buf);
            c->len = 0;
        }
    }
}

static void sha256_final_hex(Sha256Ctx *c, char out[65]) {
    static const char HEX[17] = "0123456789abcdef";
    uint64_t bits = c->bits;
    uint8_t pad = 0x80u;
    sha256_update(c, &pad, 1);
    uint8_t zero = 0;
    while (c->len != 56) sha256_update(c, &zero, 1);
    uint8_t len_be[8];
    wr_u32be(len_be, (uint32_t)(bits >> 32));
    wr_u32be(len_be + 4, (uint32_t)(bits & 0xffffffffu));
    sha256_update(c, len_be, 8);
    for (int i = 0; i < 8; i++) {
        uint32_t v = c->h[i];
        for (int j = 7; j >= 0; j--) {
            out[i * 8 + (7 - j)] = HEX[(v >> (j * 4)) & 0xfu];
        }
    }
    out[64] = '\0';
}

static void sha256_bytes(const uint8_t *data, size_t len, char out[65]) {
    Sha256Ctx c;
    sha256_init(&c);
    sha256_update(&c, data, len);
    sha256_final_hex(&c, out);
}

static void sha256_file(const char *path, char out[65]) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "error: cannot open %s for sha256\n", path);
        exit(1);
    }
    Sha256Ctx c;
    sha256_init(&c);
    uint8_t buf[16384];
    for (;;) {
        size_t got = fread(buf, 1, sizeof(buf), f);
        if (got > 0) sha256_update(&c, buf, got);
        if (got < sizeof(buf)) {
            if (ferror(f)) {
                fclose(f);
                fprintf(stderr, "error: read failed on %s\n", path);
                exit(1);
            }
            break;
        }
    }
    fclose(f);
    sha256_final_hex(&c, out);
}

static int hex_eq_ci(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == '\0' && *b == '\0';
}

static void format_elem(char *dst, size_t cap, uint32_t v, int w, int is_signed, int lang, int upper_hex) {
    if (lang == 2) {
        if (w == 1) snprintf(dst, cap, "$%02X", v & 0xffu);
        else if (w == 2) snprintf(dst, cap, "$%04X", v & 0xffffu);
        else snprintf(dst, cap, "$%08X", v);
        return;
    }
    if (is_signed) {
        if (w == 1) {
            int32_t sv = (v >= 128u) ? (int32_t)v - 256 : (int32_t)v;
            snprintf(dst, cap, "%ld", (long)sv);
        } else if (w == 2) {
            int32_t sv = (v >= 32768u) ? (int32_t)v - 65536 : (int32_t)v;
            snprintf(dst, cap, "%ld", (long)sv);
        } else if (v == 0x80000000u) {
            snprintf(dst, cap, "%s", lang == 0 ? "(-2147483647 - 1)" : "-2147483648");
        } else {
            int32_t sv = (int32_t)v;
            snprintf(dst, cap, "%ld", (long)sv);
        }
        return;
    }
    if (w == 1) snprintf(dst, cap, upper_hex ? "0x%02X" : "0x%02x", v & 0xffu);
    else if (w == 2) snprintf(dst, cap, upper_hex ? "0x%04X" : "0x%04x", v & 0xffffu);
    else snprintf(dst, cap, upper_hex ? "0x%08X" : "0x%08x", v);
}

/* Emit a raw binary buffer as a C or assembly initializer include file.
 * style: "gnu"     (lowercase hex, 16 cols, trailing commas, signed i8/i16/i32) or
 *        "compact" (uppercase hex, width-scaled cols 16/8/4, separator commas only). */
static void emit_data_array(const uint8_t *buf, size_t n, const char *layout, const char *style, const char *out_path) {
    char base[256];
    size_t rows = 0;
    const char *rp = strstr(layout, ", rows of ");
    if (rp) {
        size_t blen = (size_t)(rp - layout);
        if (blen >= sizeof(base)) blen = sizeof(base) - 1;
        memcpy(base, layout, blen);
        base[blen] = '\0';
        rows = (size_t)parse_u64(rp + 10);
    } else {
        snprintf(base, sizeof(base), "%s", layout);
    }

    int compact = (style && strcmp(style, "compact") == 0);
    int lang = 0; /* 0=c, 1=gnu-asm, 2=dollar-asm */
    const char *p = base;
    if (strncmp(p, "asm_dollar ", 11) == 0) {
        lang = 2;
        p += 11;
    } else if (strncmp(p, "asm ", 4) == 0) {
        lang = 1;
        p += 4;
    } else if (strncmp(p, "c ", 2) == 0) {
        lang = 0;
        p += 2;
    } else if (strncmp(p, "u8", 2) == 0 || strncmp(p, "i8", 2) == 0 || strncmp(p, "s8", 2) == 0
            || strncmp(p, "u16", 3) == 0 || strncmp(p, "i16", 3) == 0 || strncmp(p, "s16", 3) == 0
            || strncmp(p, "u32", 3) == 0 || strncmp(p, "i32", 3) == 0 || strncmp(p, "s32", 3) == 0) {
        lang = 0;
    } else {
        lang = 1;
    }

    int w = 1, is_signed = 0, big_endian = (strstr(base, "big-endian") != NULL);
    if (strstr(p, "u16") || strstr(p, "i16") || strstr(p, "s16")) w = 2;
    else if (strstr(p, "u32") || strstr(p, "i32") || strstr(p, "s32")) w = 4;
    if (!compact && (strstr(p, "i8") || strstr(p, "i16") || strstr(p, "i32"))) is_signed = 1;

    size_t cnt = n / (size_t)w;
    size_t cols = compact ? (w == 1 ? 16u : (w == 2 ? 8u : 4u)) : 16u;
    FILE *out = fopen(out_path, "wb");
    if (!out) {
        fprintf(stderr, "error: cannot open %s for writing\n", out_path);
        exit(1);
    }

    char tok[32];
    if (lang == 0 && rows > 0) {
        for (size_t r = 0; r < cnt; r += rows) {
            fputs("    { ", out);
            for (size_t j = 0; j < rows && r + j < cnt; j++) {
                size_t off = (r + j) * (size_t)w;
                uint32_t v = (w == 1) ? buf[off]
                    : (w == 2) ? (big_endian ? rd_u16be(buf + off) : rd_u16le(buf + off))
                    : (big_endian ? rd_u32be(buf + off) : rd_u32le(buf + off));
                format_elem(tok, sizeof(tok), v, w, is_signed, lang, compact);
                fprintf(out, "%s%s", j ? ", " : "", tok);
            }
            if (compact) fprintf(out, " }%s\n", (r + rows < cnt) ? "," : "");
            else fputs(" },\n", out);
        }
    } else if (lang == 0) {
        for (size_t i = 0; i < cnt; i += cols) {
            fputs("    ", out);
            for (size_t j = 0; j < cols && i + j < cnt; j++) {
                size_t off = (i + j) * (size_t)w;
                uint32_t v = (w == 1) ? buf[off]
                    : (w == 2) ? (big_endian ? rd_u16be(buf + off) : rd_u16le(buf + off))
                    : (big_endian ? rd_u32be(buf + off) : rd_u32le(buf + off));
                format_elem(tok, sizeof(tok), v, w, is_signed, lang, compact);
                if (compact) fprintf(out, "%s%s", j ? ", " : "", tok);
                else fprintf(out, "%s%s,", j ? " " : "", tok);
            }
            if (compact) fprintf(out, "%s\n", (i + cols < cnt) ? "," : "");
            else fputc('\n', out);
        }
    } else {
        const char *dir = (lang == 2)
            ? (w == 1 ? "db" : (w == 2 ? "dh" : "dw"))
            : (w == 1 ? ".byte" : (w == 2 ? ".half" : ".word"));
        for (size_t i = 0; i < cnt; i += cols) {
            fprintf(out, "\t%s\t", dir);
            for (size_t j = 0; j < cols && i + j < cnt; j++) {
                size_t off = (i + j) * (size_t)w;
                uint32_t v = (w == 1) ? buf[off]
                    : (w == 2) ? (big_endian ? rd_u16be(buf + off) : rd_u16le(buf + off))
                    : (big_endian ? rd_u32be(buf + off) : rd_u32le(buf + off));
                format_elem(tok, sizeof(tok), v, w, is_signed, lang, compact);
                fprintf(out, "%s%s", j ? ", " : "", tok);
            }
            fputc('\n', out);
        }
    }
    if (fclose(out) != 0) die("close output failed");
}

static int build_tool_common_dispatch(int argc, char **argv) {
    if (argc < 2) return -1;
    if (strcmp(argv[1], "sha256") == 0) {
        if (argc != 3) die("usage: build_tool sha256 <file>");
        char hex[65];
        sha256_file(argv[2], hex);
        printf("%s\n", hex);
        return 0;
    }
    if (strcmp(argv[1], "verify-sha256") == 0) {
        if (argc != 4) die("usage: build_tool verify-sha256 <expected> <file>");
        char hex[65];
        sha256_file(argv[3], hex);
        if (!hex_eq_ci(hex, argv[2])) {
            fprintf(stderr, "error: %s sha256 %s != %s\n", argv[3], hex, argv[2]);
            return 1;
        }
        return 0;
    }
    if (strcmp(argv[1], "slice") == 0) {
        if (argc != 6 && argc != 7) {
            die("usage: build_tool slice <in> <offset> <length> <out> [expected_sha256]");
        }
        size_t in_len = 0;
        uint8_t *in_buf = read_file_all(argv[2], &in_len);
        uint64_t off = parse_u64(argv[3]);
        uint64_t sz = parse_u64(argv[4]);
        if (off > (uint64_t)in_len || sz > (uint64_t)in_len - off) {
            free(in_buf);
            fprintf(stderr, "error: slice [%llu..+%llu] out of bounds (%zu)\n",
                (unsigned long long)off, (unsigned long long)sz, in_len);
            return 1;
        }
        if (argc == 7) {
            char hex[65];
            sha256_bytes(in_buf + (size_t)off, (size_t)sz, hex);
            if (!hex_eq_ci(hex, argv[6])) {
                free(in_buf);
                fprintf(stderr, "error: slice sha256 %s != %s\n", hex, argv[6]);
                return 1;
            }
        }
        write_file_all(argv[5], in_buf + (size_t)off, (size_t)sz);
        free(in_buf);
        return 0;
    }
    if (strcmp(argv[1], "emit-array") == 0) {
        if (argc != 5 && argc != 6) {
            die("usage: build_tool emit-array <raw> <out> <layout> [gnu|compact]");
        }
        size_t len = 0;
        uint8_t *buf = read_file_all(argv[2], &len);
        emit_data_array(buf, len, argv[4], argc == 6 ? argv[5] : "gnu", argv[3]);
        free(buf);
        return 0;
    }
    return -1;
}

static void need_argc(int argc, int want, const char *usage) {
    if (argc != want) {
        fprintf(stderr, "error: usage: build_tool %s\n", usage);
        exit(2);
    }
}

typedef struct {
    uint8_t *data;
    size_t len;
    size_t cap;
} ByteBuf;

static void bb_append(ByteBuf *b, const void *src, size_t n) {
    if (n == 0) return;
    if (b->len + n > b->cap) {
        size_t ncap = b->cap ? b->cap : 256u;
        while (ncap < b->len + n) ncap *= 2u;
        b->data = (uint8_t *)xrealloc(b->data, ncap);
        b->cap = ncap;
    }
    memcpy(b->data + b->len, src, n);
    b->len += n;
}

static void bb_push(ByteBuf *b, uint8_t ch) {
    bb_append(b, &ch, 1u);
}

static char *xstrdup(const char *s) {
    size_t n = strlen(s) + 1u;
    char *p = (char *)xmalloc(n);
    memcpy(p, s, n);
    return p;
}

static int eq_ci(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static int read_line_dyn(FILE *f, char **buf, size_t *cap) {
    size_t len = 0;
    int ch;
    if (!*buf || *cap == 0) {
        *cap = 1024u;
        *buf = (char *)xmalloc(*cap);
    }
    while ((ch = fgetc(f)) != EOF) {
        if (ch == '\n') break;
        if (len + 2u > *cap) {
            *cap *= 2u;
            *buf = (char *)xrealloc(*buf, *cap);
        }
        (*buf)[len++] = (char)ch;
    }
    if (ch == EOF && len == 0) return 0;
    while (len > 0 && (*buf)[len - 1u] == '\r') len--;
    (*buf)[len] = '\0';
    return 1;
}

static size_t split_tabs(char *line, char **cols, size_t max_cols) {
    size_t n = 0;
    char *p = line;
    if (max_cols == 0) return 0;
    for (;;) {
        cols[n++] = p;
        char *t = strchr(p, '\t');
        if (!t || n == max_cols) break;
        *t = '\0';
        p = t + 1;
    }
    return n;
}

static uint64_t parse_hex_u64(const char *s) {
    uint64_t v = 0;
    size_t digits = 0;
    if (!s) die("empty hex value");
    while (*s == ' ' || *s == '\t') s++;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    while (*s && *s != ' ' && *s != '\t' && *s != '\r' && *s != '\n') {
        unsigned d = 0u;
        if (*s >= '0' && *s <= '9') d = (unsigned)(*s - '0');
        else if (*s >= 'a' && *s <= 'f') d = (unsigned)(*s - 'a' + 10);
        else if (*s >= 'A' && *s <= 'F') d = (unsigned)(*s - 'A' + 10);
        else die("invalid hex integer");
        v = (v << 4) | (uint64_t)d;
        digits++;
        s++;
    }
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
    if (digits == 0 || *s != '\0') die("invalid hex integer");
    return v;
}

static uint64_t parse_dec_u64(const char *s) {
    uint64_t v = 0;
    size_t digits = 0;
    if (!s) die("empty decimal value");
    while (*s == ' ' || *s == '\t') s++;
    while (*s >= '0' && *s <= '9') {
        v = v * 10u + (uint64_t)(*s - '0');
        digits++;
        s++;
    }
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
    if (digits == 0 || *s != '\0') die("invalid decimal integer");
    return v;
}

static void range_ok(size_t n, size_t p, size_t len) {
    if (p > n || len > n - p) die("binary range out of bounds");
}

static uint16_t u16_at(const uint8_t *b, size_t n, size_t p) {
    range_ok(n, p, 2u);
    return rd_u16le(b + p);
}

static uint32_t u32_at(const uint8_t *b, size_t n, size_t p) {
    range_ok(n, p, 4u);
    return rd_u32le(b + p);
}

static void put_u32(FILE *f, uint32_t v) {
    uint8_t b[4];
    wr_u32le(b, v);
    if (fwrite(b, 1u, 4u, f) != 4u) die("write failed");
}

static void put_name(FILE *f, const char *s) {
    size_t i, n = strlen(s);
    for (i = 0; i < 8u; i++) {
        int ch = i < n ? toupper((unsigned char)s[i]) : ' ';
        if (fputc(ch, f) == EOF) die("write failed");
    }
}

static uint64_t uninit_align(uint64_t sz) {
    if (sz <= 1u) return 1u;
    if (sz <= 2u) return 2u;
    if (sz <= 4u) return 4u;
    return 8u;
}

static uint64_t align_up(uint64_t v, uint64_t a) {
    return ((v + a - 1u) / a) * a;
}

/* ---- SN LNK v2 object inspection ---- */

static size_t ps_string(const uint8_t *b, size_t n, size_t p, char *out, size_t cap) {
    size_t len, i;
    range_ok(n, p, 1u);
    len = b[p++];
    range_ok(n, p, len);
    if (len + 1u > cap) die("SN string too long");
    for (i = 0; i < len; i++) out[i] = (char)b[p + i];
    out[len] = '\0';
    return p + len;
}

static size_t skip_expr_c(const uint8_t *b, size_t n, size_t p, unsigned depth) {
    uint8_t op;
    if (depth >= 256u) die("SN expression nesting too deep");
    range_ok(n, p, 1u);
    op = b[p++];
    if (op == 0u) {
        range_ok(n, p, 4u);
        return p + 4u;
    }
    if (op <= 24u) {
        range_ok(n, p, 2u);
        return p + 2u;
    }
    p = skip_expr_c(b, n, p, depth + 1u);
    return skip_expr_c(b, n, p, depth + 1u);
}

static int placeholder_word(uint32_t w) {
    return (w & 0xfc00003fu) == 0x3fu;
}

typedef struct {
    char kind[8];
    char name[256];
    uint16_t sec_id;
    uint32_t size;
} SnExp;

typedef struct {
    uint16_t id;
    char name[256];
    uint32_t size;
} SnSec;

typedef struct {
    char name[256];
} SnRef;

static void inspect_sn(const char *path) {
    size_t n = 0, p = 4u, i, j;
    uint8_t *b = read_file_all(path, &n);
    SnExp *ex = NULL;
    SnSec *secs = NULL;
    SnRef *refs = NULL;
    size_t ne = 0, ce = 0, ns = 0, cs = 0, nr = 0, cr = 0;
    size_t cur = (size_t)-1;
    int ph = 0;

    if (n < 4u || b[0] != 'L' || b[1] != 'N' || b[2] != 'K' || b[3] != 2u) {
        die("not SN LNK v2");
    }
    while (p < n) {
        uint8_t tag = b[p++];
        uint16_t id;
        char name[256];
        if (tag == 0u) break;
        if (tag == 2u) {
            uint16_t len = u16_at(b, n, p);
            p += 2u;
            range_ok(n, p, len);
            if (cur < ns) {
                if (strcmp(secs[cur].name, ".text") == 0) {
                    uint32_t base = secs[cur].size;
                    for (i = 0; i + 4u <= (size_t)len; i++) {
                        if (((base + (uint32_t)i) & 3u) == 0u
                            && placeholder_word(rd_u32le(b + p + i))) {
                            ph = 1;
                        }
                    }
                }
                secs[cur].size += (uint32_t)len;
            }
            p += len;
        } else if (tag == 4u) {
            range_ok(n, p, 6u);
            p += 6u;
        } else if (tag == 6u) {
            id = u16_at(b, n, p);
            p += 2u;
            cur = (size_t)-1;
            for (j = 0; j < ns; j++) {
                if (secs[j].id == id) {
                    cur = j;
                    break;
                }
            }
        } else if (tag == 8u) {
            uint32_t z = u32_at(b, n, p);
            p += 4u;
            if (cur < ns) secs[cur].size += z;
        } else if (tag == 10u) {
            range_ok(n, p, 3u);
            p += 3u;
            p = skip_expr_c(b, n, p, 0u);
        } else if (tag == 12u) {
            range_ok(n, p, 8u);
            id = u16_at(b, n, p + 2u);
            p += 8u;
            p = ps_string(b, n, p, name, sizeof(name));
            if (ne == ce) {
                ce = ce ? ce * 2u : 32u;
                ex = (SnExp *)xrealloc(ex, ce * sizeof(*ex));
            }
            strcpy(ex[ne].kind, "XDEF");
            strcpy(ex[ne].name, name);
            ex[ne].sec_id = id;
            ex[ne].size = 0u;
            ne++;
        } else if (tag == 14u) {
            range_ok(n, p, 2u);
            p += 2u;
            if (nr == cr) {
                cr = cr ? cr * 2u : 32u;
                refs = (SnRef *)xrealloc(refs, cr * sizeof(*refs));
            }
            p = ps_string(b, n, p, refs[nr].name, sizeof(refs[nr].name));
            nr++;
        } else if (tag == 16u) {
            range_ok(n, p, 5u);
            id = u16_at(b, n, p);
            p += 5u;
            if (ns == cs) {
                cs = cs ? cs * 2u : 16u;
                secs = (SnSec *)xrealloc(secs, cs * sizeof(*secs));
            }
            secs[ns].id = id;
            p = ps_string(b, n, p, secs[ns].name, sizeof(secs[ns].name));
            secs[ns].size = 0u;
            ns++;
        } else if (tag == 18u || tag == 40u) {
            range_ok(n, p, 6u);
            p += 6u;
            p = ps_string(b, n, p, name, sizeof(name));
        } else if (tag == 20u) {
            range_ok(n, p, 3u);
            p += 3u;
            p = ps_string(b, n, p, name, sizeof(name));
        } else if (tag == 22u || tag == 24u || tag == 26u || tag == 42u) {
            p = skip_expr_c(b, n, p, 0u);
            range_ok(n, p, 2u);
            p += 2u;
        } else if (tag == 28u) {
            range_ok(n, p, 2u);
            p += 2u;
            p = ps_string(b, n, p, name, sizeof(name));
        } else if (tag == 30u) {
            range_ok(n, p, 6u);
            p += 6u;
        } else if (tag == 32u) {
            range_ok(n, p, 4u);
            p += 4u;
        } else if (tag == 34u) {
            /* IncLine: 0 bytes */
        } else if (tag == 36u || tag == 46u) {
            range_ok(n, p, 1u);
            p += 1u;
        } else if (tag == 38u || tag == 50u || tag == 60u) {
            range_ok(n, p, 2u);
            p += 2u;
        } else if (tag == 44u || tag == 52u) {
            range_ok(n, p, 3u);
            p += 3u;
        } else if (tag == 48u) {
            uint32_t sz;
            range_ok(n, p, 8u);
            id = u16_at(b, n, p + 2u);
            sz = u32_at(b, n, p + 4u);
            p += 8u;
            p = ps_string(b, n, p, name, sizeof(name));
            if (ne == ce) {
                ce = ce ? ce * 2u : 32u;
                ex = (SnExp *)xrealloc(ex, ce * sizeof(*ex));
            }
            strcpy(ex[ne].kind, "XBSS");
            strcpy(ex[ne].name, name);
            ex[ne].sec_id = id;
            ex[ne].size = sz;
            ne++;
        } else if (tag == 54u) {
            range_ok(n, p, 4u);
            p += 4u;
        } else if (tag == 56u) {
            range_ok(n, p, 6u);
            p += 6u;
        } else if (tag == 58u) {
            range_ok(n, p, 8u);
            p += 8u;
        } else if (tag == 62u || tag == 64u || tag == 66u || tag == 72u) {
            p = skip_expr_c(b, n, p, 0u);
            range_ok(n, p, 4u);
            p += 4u;
        } else if (tag == 68u) {
            range_ok(n, p, 11u);
            p += 11u;
        } else if (tag == 70u || tag == 76u || tag == 78u || tag == 80u) {
            range_ok(n, p, 10u);
            p += 10u;
        } else if (tag == 74u) {
            range_ok(n, p, 28u);
            p += 28u;
            p = ps_string(b, n, p, name, sizeof(name));
        } else if (tag == 82u) {
            range_ok(n, p, 14u);
            p += 14u;
            p = ps_string(b, n, p, name, sizeof(name));
        } else if (tag == 84u) {
            uint16_t count;
            range_ok(n, p, 16u);
            count = u16_at(b, n, p + 14u);
            p += 16u;
            range_ok(n, p, (size_t)count * 4u);
            p += (size_t)count * 4u;
            p = ps_string(b, n, p, name, sizeof(name));
            p = ps_string(b, n, p, name, sizeof(name));
        } else {
            die("unknown SN LNK v2 record");
        }
    }

    for (i = 0; i < ne; i++) {
        const char *sname = "";
        for (j = 0; j < ns; j++) {
            if (secs[j].id == ex[i].sec_id) {
                sname = secs[j].name;
                break;
            }
        }
        printf("EXP\t%s\t%s\n", ex[i].kind, ex[i].name);
        if (strcmp(ex[i].kind, "XDEF") == 0) {
            printf("DEF\t%s\t%s\n", sname, ex[i].name);
        } else {
            printf("COM\t%s\t%u\t%s\n", sname, (unsigned)ex[i].size, ex[i].name);
        }
    }
    for (i = 0; i < nr; i++) printf("REF\t%s\n", refs[i].name);
    for (i = 0; i < ns; i++) printf("SEC\t%s\t%u\n", secs[i].name, (unsigned)secs[i].size);
    if (ph) puts("PLACEHOLDER");

    free(b);
    free(ex);
    free(secs);
    free(refs);
}

/* ---- SN LIB v1 packing and patching ---- */

static void append_lib_export(ByteBuf *exp, const char *name, int marked_common) {
    size_t nl = strlen(name);
    if (marked_common) {
        if (nl > 254u) die("LIB export name too long");
        bb_push(exp, (uint8_t)(nl + 1u));
        bb_push(exp, 0u);
    } else {
        if (nl > 255u) die("LIB export name too long");
        bb_push(exp, (uint8_t)nl);
    }
    bb_append(exp, name, nl);
}

static void pack_entry(
    FILE *out,
    const char *stem,
    const char *mode,
    const char *obj_path,
    const char *meta_path,
    const char *override,
    int skip_if_no_xdef
) {
    ByteBuf exp = { NULL, 0u, 0u };
    int marked = (strcmp(mode, "marked") == 0);
    int has_override = (override && override[0] != '\0' && strcmp(override, "-") != 0);

    if (has_override) {
        const char *tab = strchr(override, '\t');
        int is_common;
        if (!tab || tab[1] == '\0') die("invalid LIB export override");
        is_common = ((size_t)(tab - override) == 1u && override[0] == 'C');
        append_lib_export(&exp, tab + 1, is_common);
    } else {
        FILE *m = fopen(meta_path, "rb");
        char *line = NULL;
        size_t cap = 0;
        int has_xdef = 0;
        if (!m) die("cannot open object metadata");
        while (read_line_dyn(m, &line, &cap)) {
            char *t;
            const char *kind;
            const char *nm;
            if (strncmp(line, "EXP\t", 4u) != 0) continue;
            t = strchr(line + 4u, '\t');
            if (!t || t[1] == '\0') continue;
            *t = '\0';
            kind = line + 4u;
            nm = t + 1;
            if (strcmp(kind, "XDEF") == 0) has_xdef = 1;
            append_lib_export(&exp, nm, marked && strcmp(kind, "XBSS") == 0);
        }
        free(line);
        fclose(m);
        if (skip_if_no_xdef && !has_xdef) {
            free(exp.data);
            return;
        }
    }

    bb_push(&exp, 0u);
    {
        size_t n = 0;
        uint8_t *bytes = read_file_all(obj_path, &n);
        uint32_t hl = (uint32_t)(20u + exp.len);
        uint32_t ent = (uint32_t)(20u + exp.len + n);
        put_name(out, stem);
        put_u32(out, 0u);
        put_u32(out, hl);
        put_u32(out, ent);
        if (fwrite(exp.data, 1u, exp.len, out) != exp.len) die("archive export write failed");
        if (n > 0 && fwrite(bytes, 1u, n, out) != n) die("archive object write failed");
        free(bytes);
    }
    free(exp.data);
}

static void pack_lib(const char *out_path, const char *mode, const char *spec_path) {
    FILE *out = fopen(out_path, "wb");
    FILE *spec = fopen(spec_path, "rb");
    char *line = NULL;
    size_t cap = 0;
    if (!out) die("cannot open archive output");
    if (!spec) {
        fclose(out);
        die("cannot open archive spec");
    }
    if (fwrite("LIB\001", 1u, 4u, out) != 4u) die("archive header write failed");
    while (read_line_dyn(spec, &line, &cap)) {
        char *cols[4];
        size_t nc;
        if (line[0] == '\0') continue;
        nc = split_tabs(line, cols, 4u);
        if (nc < 3u || cols[0][0] == '\0') continue;
        pack_entry(out, cols[0], mode, cols[1], cols[2], nc >= 4u ? cols[3] : "", 1);
    }
    free(line);
    fclose(spec);
    if (fclose(out) != 0) die("close archive failed");
}

typedef struct {
    char *name;
    char *obj;
    char *meta;
} PatchMapEntry;

static void patch_lib(const char *kit_path, const char *out_path, const char *mode, const char *pmap_path) {
    size_t n = 0, p = 4u, i;
    uint8_t *b = read_file_all(kit_path, &n);
    FILE *out = fopen(out_path, "wb");
    FILE *map = fopen(pmap_path, "rb");
    PatchMapEntry *entries = NULL;
    size_t ne = 0, ce = 0;
    char *line = NULL;
    size_t cap = 0;

    if (!out || !map || n < 4u || memcmp(b, "LIB\001", 4u) != 0) die("not SN LIB v1");
    while (read_line_dyn(map, &line, &cap)) {
        char *cols[3];
        if (line[0] == '\0') continue;
        if (split_tabs(line, cols, 3u) < 3u) continue;
        if (ne == ce) {
            ce = ce ? ce * 2u : 16u;
            entries = (PatchMapEntry *)xrealloc(entries, ce * sizeof(*entries));
        }
        entries[ne].name = xstrdup(cols[0]);
        entries[ne].obj = xstrdup(cols[1]);
        entries[ne].meta = xstrdup(cols[2]);
        ne++;
    }
    free(line);
    fclose(map);

    if (fwrite(b, 1u, 4u, out) != 4u) die("archive header write failed");
    while (p < n) {
        char name[9];
        size_t nlen = 8u;
        uint32_t ent;
        const PatchMapEntry *hit = NULL;
        range_ok(n, p, 20u);
        memcpy(name, b + p, 8u);
        while (nlen > 0 && name[nlen - 1u] == ' ') nlen--;
        name[nlen] = '\0';
        ent = u32_at(b, n, p + 16u);
        if (ent < 20u || ent > n - p) die("invalid LIB v1 entry length");
        for (i = 0; i < ne; i++) {
            if (eq_ci(entries[i].name, name)) {
                hit = &entries[i];
                break;
            }
        }
        if (hit) {
            pack_entry(out, name, mode, hit->obj, hit->meta, "", 0);
        } else {
            if (fwrite(b + p, 1u, (size_t)ent, out) != (size_t)ent) die("archive copy failed");
        }
        p += (size_t)ent;
    }

    for (i = 0; i < ne; i++) {
        free(entries[i].name);
        free(entries[i].obj);
        free(entries[i].meta);
    }
    free(entries);
    free(b);
    if (fclose(out) != 0) die("close patched archive failed");
}

/* ---- CPE -> PS-X EXE / raw ---- */

typedef struct {
    uint32_t addr;
    uint32_t len;
    size_t off;
} CpeLoad;

static void cpe_exe(const char *in_path, const char *out_path, const char *marker, const char *fmt) {
    size_t n = 0, p = 4u, i, count = 0, cap = 0;
    uint8_t *b = read_file_all(in_path, &n);
    CpeLoad *loads = NULL;
    uint32_t low = 0xffffffffu, pc = 0xffffffffu;
    uint64_t high = 0u;
    int is_raw = (strcmp(fmt, "raw") == 0);
    size_t body;
    uint8_t *img;
    FILE *o;

    if (!is_raw && strcmp(fmt, "psx-exe") != 0) die("unknown cpe-to-exe format");
    if (n < 4u || memcmp(b, "CPE\001", 4u) != 0) die("invalid CPE");
    while (p < n) {
        uint8_t t = b[p++];
        if (t == 0u) break;
        if (t == 1u) {
            uint32_t a = u32_at(b, n, p);
            uint32_t z = u32_at(b, n, p + 4u);
            p += 8u;
            range_ok(n, p, (size_t)z);
            if (z > 0u) {
                uint64_t end = (uint64_t)a + (uint64_t)z;
                if (end > 0x100000000ULL) die("CPE load wraps 32-bit address space");
                if (count == cap) {
                    cap = cap ? cap * 2u : 32u;
                    loads = (CpeLoad *)xrealloc(loads, cap * sizeof(*loads));
                }
                loads[count].addr = a;
                loads[count].len = z;
                loads[count].off = p;
                count++;
                if (a < low) low = a;
                if (end > high) high = end;
            }
            p += (size_t)z;
        } else if (t == 2u) {
            range_ok(n, p, 4u);
            p += 4u;
        } else if (t == 3u) {
            uint16_t reg = u16_at(b, n, p);
            uint32_t val = u32_at(b, n, p + 2u);
            p += 6u;
            if (reg == 144u) pc = val;
        } else if (t == 4u || t == 7u) {
            range_ok(n, p, 4u);
            p += 4u;
        } else if (t == 5u) {
            range_ok(n, p, 3u);
            p += 3u;
        } else if (t == 6u) {
            range_ok(n, p, 5u);
            p += 5u;
        } else if (t == 8u) {
            range_ok(n, p, 1u);
            p += 1u;
        } else {
            die("unknown CPE record");
        }
    }

    if (count == 0u) {
        if (!is_raw) die("CPE has no loadable segments");
        low = 0u;
        high = 0u;
    }
    {
        uint64_t span = high - (uint64_t)low;
        uint64_t sz64 = is_raw ? span : (((span + 2047u) / 2048u) * 2048u);
        if (sz64 > 16u * 1024u * 1024u) die("CPE output exceeds 16 MiB");
        body = (size_t)sz64;
    }

    o = fopen(out_path, "wb");
    if (!o) die("cannot open CPE output");
    if (!is_raw) {
        uint8_t h[2048];
        size_t mlen = strlen(marker);
        if (mlen >= 1972u) die("region marker too long");
        memset(h, 0, sizeof(h));
        memcpy(h, "PS-X EXE", 8u);
        wr_u32le(h + 16u, pc);
        wr_u32le(h + 24u, low);
        wr_u32le(h + 28u, (uint32_t)body);
        wr_u32le(h + 48u, 0x801ffff0u);
        if (mlen > 0u) memcpy(h + 76u, marker, mlen);
        if (fwrite(h, 1u, 2048u, o) != 2048u) die("PS-X EXE header write failed");
    }

    img = (uint8_t *)calloc(body ? body : 1u, 1u);
    if (!img) die("out of memory");
    for (i = 0; i < count; i++) {
        memcpy(img + (size_t)(loads[i].addr - low), b + loads[i].off, (size_t)loads[i].len);
    }
    if (body > 0u && fwrite(img, 1u, body, o) != body) die("PS-X EXE body write failed");
    if (fclose(o) != 0) die("close PS-X EXE failed");

    free(img);
    free(loads);
    free(b);
}

/* ---- MIPS ECOFF -> PS-X EXE / eco2exe / raw ---- */

static uint16_t eco_u16(const uint8_t *b, size_t p, int big) {
    return big ? rd_u16be(b + p) : rd_u16le(b + p);
}

static uint32_t eco_u32(const uint8_t *b, size_t p, int big) {
    return big ? rd_u32be(b + p) : rd_u32le(b + p);
}

typedef struct {
    uint32_t start;
    uint32_t size;
    uint32_t off;
} EcoLoaded;

static int cmp_eco_loaded(const void *a, const void *b) {
    const EcoLoaded *sa = (const EcoLoaded *)a;
    const EcoLoaded *sb = (const EcoLoaded *)b;
    if (sa->start < sb->start) return -1;
    if (sa->start > sb->start) return 1;
    return 0;
}

static void ecoff_exe(const char *in_path, const char *out_path, const char *marker, const char *fmt) {
    size_t n = 0, i, p, limit;
    uint8_t *b = read_file_all(in_path, &n);
    int big, is_raw, is_eco2exe;
    uint16_t magic, count, opt, flags;
    uint32_t entry, base, gp, daddr = 0u;
    uint64_t high = 0u, body64;
    EcoLoaded *secs = NULL;
    size_t nsecs = 0u;
    uint8_t *img;
    FILE *o;

    is_raw = (strcmp(fmt, "raw") == 0);
    is_eco2exe = (strcmp(fmt, "eco2exe") == 0);
    if (!is_raw && !is_eco2exe && strcmp(fmt, "psx-exe") != 0) {
        die("unknown ecoff-to-exe format");
    }
    if (n < 76u) die("invalid ECOFF");
    big = (b[0] == 1u);
    magic = eco_u16(b, 0u, big);
    count = eco_u16(b, 2u, big);
    opt = eco_u16(b, 16u, big);
    flags = eco_u16(b, 18u, big);
    limit = 76u + 40u * (size_t)count;
    if ((magic != 354u && magic != 358u && magic != 322u)
        || opt != 56u
        || (flags & 2u) == 0u
        || limit > n) {
        die("invalid ECOFF header");
    }

    entry = eco_u32(b, 36u, big);
    base = eco_u32(b, 40u, big);
    gp = eco_u32(b, 72u, big);
    secs = (EcoLoaded *)xmalloc((count ? (size_t)count : 1u) * sizeof(*secs));

    for (i = 0; i < (size_t)count; i++) {
        uint32_t addr, size, off, f;
        char secname[9];
        size_t k, slen = 0u;
        p = 76u + i * 40u;
        addr = eco_u32(b, p + 12u, big);
        size = eco_u32(b, p + 16u, big);
        off = eco_u32(b, p + 20u, big);
        f = eco_u32(b, p + 36u, big);
        if (size == 0u || (f & 0x80u) != 0u || (f & 0x400u) != 0u) continue;
        if (addr < base
            || (uint64_t)addr + (uint64_t)size > 0x100000000ULL
            || (size_t)off < limit
            || (uint64_t)off + (uint64_t)size > (uint64_t)n) {
            die("invalid ECOFF section");
        }
        for (k = 0; k < 8u && b[p + k] != 0u; k++) secname[slen++] = (char)b[p + k];
        while (slen > 0u && secname[slen - 1u] >= '0' && secname[slen - 1u] <= '9') slen--;
        secname[slen] = '\0';
        if (strcmp(secname, ".data") == 0
            || strcmp(secname, ".lit8") == 0
            || strcmp(secname, ".lit4") == 0
            || strcmp(secname, ".sdata") == 0) {
            if (daddr == 0u || addr < daddr) daddr = addr;
        }
        {
            uint32_t start = addr - base;
            uint64_t end = (uint64_t)start + (uint64_t)size;
            if (end > high) high = end;
            secs[nsecs].start = start;
            secs[nsecs].size = size;
            secs[nsecs].off = off;
            nsecs++;
        }
    }

    if (nsecs > 1u) {
        qsort(secs, nsecs, sizeof(*secs), cmp_eco_loaded);
        for (i = 1u; i < nsecs; i++) {
            if ((uint64_t)secs[i - 1u].start + (uint64_t)secs[i - 1u].size > (uint64_t)secs[i].start) {
                die("overlapping ECOFF sections");
            }
        }
    }

    body64 = is_raw ? high : (((high + 2047u) / 2048u) * 2048u);
    if (body64 > 16u * 1024u * 1024u || (uint64_t)base + body64 > 0x100000000ULL) {
        die("ECOFF image size out of range");
    }

    o = fopen(out_path, "wb");
    if (!o) die("cannot open ECOFF output");
    if (!is_raw) {
        uint8_t h[2048];
        size_t mlen = strlen(marker);
        if (mlen >= 1972u) die("region marker too long");
        memset(h, 0, sizeof(h));
        memcpy(h, "PS-X EXE", 8u);
        if (is_eco2exe) {
            uint32_t doff = 0u, dsize = 0u;
            if (daddr > 0u && (uint64_t)base + high >= (uint64_t)daddr) {
                doff = 2048u + (daddr - base);
                dsize = (uint32_t)((uint64_t)base + high - (uint64_t)daddr);
            } else {
                daddr = 0u;
            }
            wr_u32le(h + 8u, 2048u);
            wr_u32le(h + 12u, doff);
            wr_u32le(h + 16u, entry);
            wr_u32le(h + 20u, 0u);
            wr_u32le(h + 24u, base);
            wr_u32le(h + 28u, (uint32_t)body64);
            wr_u32le(h + 32u, daddr);
            wr_u32le(h + 36u, dsize);
        } else {
            wr_u32le(h + 16u, entry);
            wr_u32le(h + 20u, gp);
            wr_u32le(h + 24u, base);
            wr_u32le(h + 28u, (uint32_t)body64);
        }
        if (mlen > 0u) memcpy(h + 76u, marker, mlen);
        if (fwrite(h, 1u, 2048u, o) != 2048u) die("PS-X EXE header write failed");
    }

    img = (uint8_t *)calloc(body64 ? (size_t)body64 : 1u, 1u);
    if (!img) die("out of memory");
    for (i = 0; i < nsecs; i++) {
        memcpy(img + secs[i].start, b + secs[i].off, secs[i].size);
    }
    if (body64 > 0u && fwrite(img, 1u, (size_t)body64, o) != (size_t)body64) {
        die("PS-X EXE body write failed");
    }
    if (fclose(o) != 0) die("close ECOFF output failed");

    free(img);
    free(secs);
    free(b);
}

/* ---- GNU multi-group Unix ar staging ---- */

static int eco_member(const uint8_t *b, size_t n) {
    return n >= 2u
        && ((b[0] == 1u && (b[1] == 0x60u || b[1] == 0x62u || b[1] == 0x63u || b[1] == 0x66u))
            || (b[1] == 1u && (b[0] == 0x60u || b[0] == 0x62u || b[0] == 0x63u || b[0] == 0x66u)));
}

static void stage_archive(const char *src_path, const char *dst_path, const char *group) {
    size_t n = 0, p = 8u;
    unsigned idx = 0u;
    uint8_t *b = read_file_all(src_path, &n);
    FILE *o = fopen(dst_path, "wb");

    if (!o || n < 8u || memcmp(b, "!<arch>\n", 8u) != 0) die("invalid ar archive");
    if (fwrite("!<arch>\n", 1u, 8u, o) != 8u) die("ar header write failed");

    while (p + 60u <= n) {
        char zbuf[11];
        uint64_t z;
        size_t data = p + 60u, pad, rec_len;
        int special;

        memcpy(zbuf, b + p + 48u, 10u);
        zbuf[10] = '\0';
        z = parse_dec_u64(zbuf);
        range_ok(n, data, (size_t)z);
        pad = ((z & 1u) != 0u && data + (size_t)z < n) ? 1u : 0u;
        rec_len = 60u + (size_t)z + pad;

        special = (b[p] == '/' && (b[p + 1u] == ' ' || b[p + 1u] == '/'))
            || (b[p] == '_' && b[p + 1u] == '_' && b[p + 2u] == '_');
        if (!special && eco_member(b + data, (size_t)z)) {
            char nm[32];
            int slash = (memchr(b + p, '/', 16u) != NULL);
            size_t nlen, k;
            if (b[p] == '#' && b[p + 1u] == '1' && b[p + 2u] == '/') {
                die("unsupported BSD extended ar member name");
            }
            snprintf(nm, sizeof(nm), "g%s_u%u.o%s", group, idx++, slash ? "/" : "");
            nlen = strlen(nm);
            if (nlen > 16u) die("staged ar member name exceeds 16 bytes");
            memcpy(b + p, nm, nlen);
            for (k = nlen; k < 16u; k++) b[p + k] = ' ';
        }
        if (fwrite(b + p, 1u, rec_len, o) != rec_len) die("ar member write failed");
        p = data + (size_t)z + pad;
    }
    if (p != n) die("invalid ar alignment");
    if (fclose(o) != 0) die("close staged ar failed");
    free(b);
}

/* ---- Stated retail library section assembly emitter ---- */

typedef struct {
    char *name;
    uint64_t offset;
} StatedExport;

static int has_export_at(const StatedExport *exps, size_t nexp, uint64_t off) {
    size_t i;
    for (i = 0; i < nexp; i++) {
        if (exps[i].offset == off) return 1;
    }
    return 0;
}

static void emit_exports_at(FILE *out, const StatedExport *exps, size_t nexp, uint64_t off) {
    size_t i;
    for (i = 0; i < nexp; i++) {
        if (exps[i].offset == off) {
            fprintf(out, "\t.globl %s\r\n%s:\r\n", exps[i].name, exps[i].name);
        }
    }
}

static void emit_stated(
    const char *prog,
    const char *lib,
    const char *mod,
    const char *exe_path,
    const char *table_path,
    const char *out_path,
    const char *fmt,
    const char *load_hex
) {
    size_t n = 0;
    int is_raw = (strcmp(fmt, "raw") == 0);
    size_t hdr = is_raw ? 0u : 2048u;
    uint8_t *image = read_file_all(exe_path, &n);
    uint64_t load = is_raw ? parse_u64(load_hex) : (uint64_t)u32_at(image, n, 24u);
    FILE *in = fopen(table_path, "rb");
    FILE *out = fopen(out_path, "wb");
    char *line = NULL;
    size_t cap = 0;

    if (!in || !out) die("cannot open stated input");
    while (read_line_dyn(in, &line, &cap)) {
        char *cols[10];
        size_t nc;
        const char *sec, *addr_s, *size_s, *sha, *exps_s, *imps_s;
        uint64_t addr, size;
        StatedExport *exps = NULL;
        size_t nexp = 0u, cexp = 0u, ei;

        if (line[0] == '\0' || line[0] == '#') continue;
        nc = split_tabs(line, cols, 10u);
        if (nc < 9u || strcmp(cols[0], "program") == 0) continue;
        if (strcmp(cols[0], prog) != 0 || strcmp(cols[1], lib) != 0 || strcmp(cols[2], mod) != 0) {
            continue;
        }
        sec = cols[3];
        addr_s = cols[4];
        size_s = cols[5];
        sha = cols[6];
        exps_s = cols[7];
        imps_s = cols[8];

        addr = parse_hex_u64(addr_s);
        size = parse_dec_u64(size_s);
        fprintf(out, "\t.section %s\r\n", sec);

        if (exps_s[0] != '\0' && strcmp(exps_s, "-") != 0) {
            char *copy = xstrdup(exps_s);
            char *p = copy;
            while (p && *p) {
                char *comma = strchr(p, ',');
                char *plus;
                if (comma) *comma = '\0';
                plus = strrchr(p, '+');
                if (plus && plus != p) {
                    *plus = '\0';
                    if (nexp == cexp) {
                        cexp = cexp ? cexp * 2u : 16u;
                        exps = (StatedExport *)xrealloc(exps, cexp * sizeof(*exps));
                    }
                    exps[nexp].name = xstrdup(p);
                    exps[nexp].offset = parse_dec_u64(plus + 1);
                    nexp++;
                }
                p = comma ? comma + 1 : NULL;
            }
            free(copy);
        }

        if (sha[0] != '\0' && strcmp(sha, "-") != 0) {
            uint64_t off64;
            size_t off, i;
            char got[65];
            if (addr < load) die("stated section below load address");
            off64 = (uint64_t)hdr + (addr - load);
            if (off64 > (uint64_t)n || size > (uint64_t)n - off64) {
                die("stated section out of bounds");
            }
            off = (size_t)off64;
            sha256_bytes(image + off, (size_t)size, got);
            if (!hex_eq_ci(got, sha)) die("stated section sha256 mismatch");
            i = 0u;
            while (i < (size_t)size) {
                size_t cnt = 0u;
                emit_exports_at(out, exps, nexp, (uint64_t)i);
                fputs("\t.byte ", out);
                while (i < (size_t)size && cnt < 16u) {
                    if (cnt > 0u && has_export_at(exps, nexp, (uint64_t)i)) break;
                    fprintf(out, "%s0x%02X", cnt > 0u ? "," : "", (unsigned)image[off + i]);
                    i++;
                    cnt++;
                }
                fputs("\r\n", out);
            }
        } else {
            uint64_t at = 0u;
            while (at < size) {
                uint64_t nxt = size;
                emit_exports_at(out, exps, nexp, at);
                for (ei = 0; ei < nexp; ei++) {
                    if (exps[ei].offset > at && exps[ei].offset < nxt) {
                        nxt = exps[ei].offset;
                    }
                }
                fprintf(out, "\t.space %llu\r\n", (unsigned long long)(nxt - at));
                at = nxt;
            }
        }

        if (imps_s[0] != '\0' && strcmp(imps_s, "-") != 0) {
            char *copy = xstrdup(imps_s);
            char *p = copy;
            while (p && *p) {
                char *comma = strchr(p, ',');
                if (comma) *comma = '\0';
                if (p[0] != '\0') fprintf(out, "\t.extern %s,4\r\n", p);
                p = comma ? comma + 1 : NULL;
            }
            free(copy);
        }

        for (ei = 0; ei < nexp; ei++) free(exps[ei].name);
        free(exps);
    }

    free(line);
    fclose(in);
    if (fclose(out) != 0) die("close stated assembly failed");
    free(image);
}

/* ---- Hash-indexed symbol table for commons ordering ---- */

typedef struct {
    char *name;
    int is_def;
    int is_ref;
    int is_com;
    int com_sbss;
    int listed_sbss;
    uint64_t com_sz;
    int has_own;
    uint64_t own_idx;
    uint64_t own_sz;
} SymEntry;

typedef struct {
    SymEntry *items;
    size_t len;
    size_t cap;
    size_t *slots;
    size_t slot_cap;
} SymMap;

static uint64_t fnv1a_str(const char *s) {
    uint64_t h = 1469598103934665603ULL;
    while (*s) {
        h ^= (uint64_t)(unsigned char)*s++;
        h *= 1099511628211ULL;
    }
    return h;
}

static void symmap_rehash(SymMap *m, size_t ncap) {
    size_t i;
    free(m->slots);
    m->slots = (size_t *)xmalloc(ncap * sizeof(size_t));
    m->slot_cap = ncap;
    for (i = 0; i < ncap; i++) m->slots[i] = (size_t)-1;
    for (i = 0; i < m->len; i++) {
        size_t mask = ncap - 1u;
        size_t h = (size_t)fnv1a_str(m->items[i].name) & mask;
        while (m->slots[h] != (size_t)-1) h = (h + 1u) & mask;
        m->slots[h] = i;
    }
}

static SymEntry *symmap_find(const SymMap *m, const char *name) {
    size_t mask, h;
    if (m->slot_cap == 0u) return NULL;
    mask = m->slot_cap - 1u;
    h = (size_t)fnv1a_str(name) & mask;
    while (m->slots[h] != (size_t)-1) {
        SymEntry *e = &m->items[m->slots[h]];
        if (strcmp(e->name, name) == 0) return e;
        h = (h + 1u) & mask;
    }
    return NULL;
}

static SymEntry *symmap_intern(SymMap *m, const char *name) {
    SymEntry *e = symmap_find(m, name);
    size_t idx, mask, h;
    if (e) return e;
    if (m->slot_cap == 0u || (m->len + 1u) * 10u >= m->slot_cap * 6u) {
        symmap_rehash(m, m->slot_cap ? m->slot_cap * 2u : 256u);
    }
    if (m->len == m->cap) {
        m->cap = m->cap ? m->cap * 2u : 128u;
        m->items = (SymEntry *)xrealloc(m->items, m->cap * sizeof(SymEntry));
    }
    idx = m->len++;
    memset(&m->items[idx], 0, sizeof(SymEntry));
    m->items[idx].name = xstrdup(name);
    mask = m->slot_cap - 1u;
    h = (size_t)fnv1a_str(name) & mask;
    while (m->slots[h] != (size_t)-1) h = (h + 1u) & mask;
    m->slots[h] = idx;
    return &m->items[idx];
}

static void symmap_free(SymMap *m) {
    size_t i;
    for (i = 0; i < m->len; i++) free(m->items[i].name);
    free(m->items);
    free(m->slots);
}

/* ---- emit-order-sbss-bss ---- */

typedef struct {
    char *name;
    uint64_t addr;
    uint64_t size;
} OrderSym;

static void emit_order_sec(
    FILE *out,
    const char *sec,
    uint64_t cap_chunk,
    const OrderSym *list,
    size_t cnt,
    int bw,
    const SymMap *syms,
    const uint64_t *inc_sbss,
    size_t nsb,
    int *emitted_hdr
) {
    size_t k;
    uint64_t at;
    if (cnt == 0u) return;
    fprintf(out, "\t.section %s\r\n", sec);
    if (!*emitted_hdr) {
        fputs("\t.globl __commons_order\r\n__commons_order:\r\n", out);
        *emitted_hdr = 1;
    }
    if (bw == 0 && strcmp(sec, ".sbss") == 0) {
        uint64_t oa = 4u, ra = 4u;
        for (k = 0; k < syms->len; k++) {
            const SymEntry *e = &syms->items[k];
            uint64_t a;
            if (!e->is_com || e->is_def || !e->com_sbss) continue;
            a = uninit_align(e->com_sz);
            if (a > oa) oa = a;
            if (!e->listed_sbss && a > ra) ra = a;
        }
        if (oa > ra) {
            uint64_t po = 0u, pa = 0u, wanted, actual;
            for (k = 0; k < nsb; k++) {
                po = align_up(po, oa) + inc_sbss[k];
                pa = align_up(pa, ra) + inc_sbss[k];
            }
            wanted = align_up(po, oa);
            actual = align_up(pa, ra);
            if (wanted > actual) {
                fprintf(out, "\t.space %llu\r\n", (unsigned long long)(wanted - actual));
            }
        }
    }
    at = (list[0].addr / 4u) * 4u;
    for (k = 0; k < cnt; k++) {
        uint64_t addr = list[k].addr;
        uint64_t end = addr + list[k].size;
        const SymEntry *e = symmap_find(syms, list[k].name);
        int present = (e != NULL && (e->is_com || e->is_ref) && !e->is_def);
        while (at < end) {
            uint64_t stop = (at < addr) ? addr : end;
            uint64_t rest = stop - at;
            uint64_t al, chunk;
            if (rest > cap_chunk) rest = cap_chunk;
            al = uninit_align(rest);
            if ((at % al) == 0u) {
                chunk = rest;
            } else {
                uint64_t fits = 1u, lb = 1u, tmp = at;
                while (fits * 2u <= rest) fits *= 2u;
                while (lb < 8u && (tmp & 1u) == 0u) {
                    lb *= 2u;
                    tmp >>= 1;
                }
                chunk = (lb < fits) ? lb : fits;
            }
            if (present && at == addr) {
                fprintf(out, "\t.globl %s\r\n%s:\r\n", list[k].name, list[k].name);
            }
            fprintf(out, "\t.space %llu\r\n", (unsigned long long)chunk);
            at += chunk;
        }
    }
}

static void emit_order_sbss_bss(
    const char *prog,
    const char *all_meta_path,
    const char *inc_meta_path,
    const char *commons_path,
    const char *bw_str,
    const char *out_path
) {
    SymMap syms;
    uint64_t *inc_sbss = NULL;
    size_t nsb = 0u, csb = 0u;
    OrderSym *s_list = NULL, *b_list = NULL;
    size_t s_n = 0u, s_c = 0u, b_n = 0u, b_c = 0u, i;
    int bw = (int)parse_dec_u64(bw_str);
    char *line = NULL;
    size_t cap = 0u;
    FILE *f, *out;
    size_t prog_col = (size_t)-1;
    int emitted_hdr = 0;

    memset(&syms, 0, sizeof(syms));

    f = fopen(all_meta_path, "rb");
    if (!f) die("cannot open all.meta");
    while (read_line_dyn(f, &line, &cap)) {
        char *cols[5];
        size_t nc = split_tabs(line, cols, 5u);
        if (nc >= 3u && strcmp(cols[0], "DEF") == 0) {
            symmap_intern(&syms, cols[2])->is_def = 1;
        } else if (nc >= 2u && strcmp(cols[0], "REF") == 0) {
            symmap_intern(&syms, cols[1])->is_ref = 1;
        } else if (nc >= 4u && strcmp(cols[0], "COM") == 0) {
            uint64_t sz = parse_dec_u64(cols[2]);
            SymEntry *e = symmap_intern(&syms, cols[3]);
            if (!e->is_com || sz > e->com_sz) e->com_sz = sz;
            e->is_com = 1;
            if (strcmp(cols[1], ".sbss") == 0) e->com_sbss = 1;
        }
    }
    fclose(f);

    f = fopen(inc_meta_path, "rb");
    if (!f) die("cannot open inc.meta");
    while (read_line_dyn(f, &line, &cap)) {
        char *cols[5];
        size_t nc = split_tabs(line, cols, 5u);
        if (nc >= 4u && strcmp(cols[1], "SEC") == 0 && strcmp(cols[2], ".sbss") == 0) {
            if (nsb == csb) {
                csb = csb ? csb * 2u : 64u;
                inc_sbss = (uint64_t *)xrealloc(inc_sbss, csb * sizeof(uint64_t));
            }
            inc_sbss[nsb++] = parse_dec_u64(cols[3]);
        }
    }
    fclose(f);

    f = fopen(commons_path, "rb");
    if (!f) die("cannot open commons order table");
    while (read_line_dyn(f, &line, &cap)) {
        char *cols[512];
        size_t nc;
        const char *sec, *nm, *cell;
        char *plus;
        uint64_t addr, sz;
        if (line[0] == '\0' || line[0] == '#') continue;
        nc = split_tabs(line, cols, 512u);
        if (nc < 3u) continue;
        if (strcmp(cols[0], "section") == 0 && strcmp(cols[1], "name") == 0) {
            prog_col = (size_t)-1;
            for (i = 2u; i < nc; i++) {
                if (strcmp(cols[i], prog) == 0) {
                    prog_col = i;
                    break;
                }
            }
            continue;
        }
        if (prog_col == (size_t)-1 || prog_col >= nc) continue;
        cell = cols[prog_col];
        if (cell[0] == '\0' || strcmp(cell, "-") == 0) continue;
        sec = cols[0];
        nm = cols[1];
        if (bw == 0 && strcmp(sec, ".sbss") != 0) continue;
        plus = strchr(cols[prog_col], '+');
        if (!plus) die("malformed commons order cell");
        *plus = '\0';
        addr = parse_hex_u64(cols[prog_col]);
        sz = parse_dec_u64(plus + 1);
        if (strcmp(sec, ".sbss") == 0) {
            if (s_n == s_c) {
                s_c = s_c ? s_c * 2u : 64u;
                s_list = (OrderSym *)xrealloc(s_list, s_c * sizeof(*s_list));
            }
            s_list[s_n].name = xstrdup(nm);
            s_list[s_n].addr = addr;
            s_list[s_n].size = sz;
            s_n++;
            symmap_intern(&syms, nm)->listed_sbss = 1;
        } else if (strcmp(sec, ".bss") == 0) {
            if (b_n == b_c) {
                b_c = b_c ? b_c * 2u : 64u;
                b_list = (OrderSym *)xrealloc(b_list, b_c * sizeof(*b_list));
            }
            b_list[b_n].name = xstrdup(nm);
            b_list[b_n].addr = addr;
            b_list[b_n].size = sz;
            b_n++;
        }
    }
    fclose(f);

    out = fopen(out_path, "wb");
    if (!out) die("cannot write order assembly");
    emit_order_sec(out, ".sbss", 8u, s_list, s_n, bw, &syms, inc_sbss, nsb, &emitted_hdr);
    if (bw == 1) {
        emit_order_sec(out, ".bss", 0xffffffffULL, b_list, b_n, bw, &syms, inc_sbss, nsb, &emitted_hdr);
    }
    if (fclose(out) != 0) die("close order assembly failed");

    for (i = 0; i < s_n; i++) free(s_list[i].name);
    for (i = 0; i < b_n; i++) free(b_list[i].name);
    free(s_list);
    free(b_list);
    free(inc_sbss);
    free(line);
    symmap_free(&syms);
}

/* ---- emit-per-object-bss ---- */

typedef struct {
    uint64_t addr;
    char *name;
    uint64_t size;
    size_t seq;
} ObjBssItem;

typedef struct {
    uint64_t obj_idx;
    ObjBssItem *items;
    size_t len;
    size_t cap;
} ObjBssBucket;

static int cmp_obj_bucket(const void *a, const void *b) {
    const ObjBssBucket *ba = (const ObjBssBucket *)a;
    const ObjBssBucket *bb = (const ObjBssBucket *)b;
    if (ba->obj_idx < bb->obj_idx) return -1;
    if (ba->obj_idx > bb->obj_idx) return 1;
    return 0;
}

static int cmp_obj_bss_item(const void *a, const void *b) {
    const ObjBssItem *ia = (const ObjBssItem *)a;
    const ObjBssItem *ib = (const ObjBssItem *)b;
    if (ia->addr < ib->addr) return -1;
    if (ia->addr > ib->addr) return 1;
    if (ia->seq < ib->seq) return -1;
    if (ia->seq > ib->seq) return 1;
    return 0;
}

static void emit_per_object_bss(
    const char *prog,
    const char *inc_meta_path,
    const char *commons_path,
    const char *outdir
) {
    SymMap syms;
    ObjBssBucket *buckets = NULL;
    size_t nb = 0u, cb = 0u, i, j;
    size_t prog_col = (size_t)-1;
    size_t seq = 0u;
    char *line = NULL;
    size_t cap = 0u;
    FILE *f;

    memset(&syms, 0, sizeof(syms));

    f = fopen(inc_meta_path, "rb");
    if (!f) die("cannot open inc.meta");
    while (read_line_dyn(f, &line, &cap)) {
        char *cols[6];
        size_t nc = split_tabs(line, cols, 6u);
        uint64_t idx;
        if (nc < 4u) continue;
        idx = parse_dec_u64(cols[0]);
        if (strcmp(cols[1], "DEF") == 0) {
            symmap_intern(&syms, cols[3])->is_def = 1;
        } else if (nc >= 5u && strcmp(cols[1], "COM") == 0 && strcmp(cols[2], ".bss") == 0) {
            uint64_t sz = parse_dec_u64(cols[3]);
            SymEntry *e = symmap_intern(&syms, cols[4]);
            if (!e->has_own || sz > e->own_sz) {
                e->has_own = 1;
                e->own_idx = idx;
                e->own_sz = sz;
            }
        }
    }
    fclose(f);

    f = fopen(commons_path, "rb");
    if (!f) die("cannot open commons order table");
    while (read_line_dyn(f, &line, &cap)) {
        char *cols[512];
        size_t nc;
        const char *nm;
        const SymEntry *e;
        char *plus;
        uint64_t addr;
        ObjBssBucket *bk = NULL;

        if (line[0] == '\0' || line[0] == '#') continue;
        nc = split_tabs(line, cols, 512u);
        if (nc < 3u) continue;
        if (strcmp(cols[0], "section") == 0 && strcmp(cols[1], "name") == 0) {
            prog_col = (size_t)-1;
            for (i = 2u; i < nc; i++) {
                if (strcmp(cols[i], prog) == 0) {
                    prog_col = i;
                    break;
                }
            }
            continue;
        }
        if (prog_col == (size_t)-1 || prog_col >= nc) continue;
        if (strcmp(cols[0], ".bss") != 0 || cols[prog_col][0] == '\0' || strcmp(cols[prog_col], "-") == 0) {
            continue;
        }
        nm = cols[1];
        e = symmap_find(&syms, nm);
        if (!e || e->is_def || !e->has_own) continue;
        plus = strchr(cols[prog_col], '+');
        if (!plus) die("malformed commons order cell");
        *plus = '\0';
        addr = parse_hex_u64(cols[prog_col]);

        for (i = 0; i < nb; i++) {
            if (buckets[i].obj_idx == e->own_idx) {
                bk = &buckets[i];
                break;
            }
        }
        if (!bk) {
            if (nb == cb) {
                cb = cb ? cb * 2u : 32u;
                buckets = (ObjBssBucket *)xrealloc(buckets, cb * sizeof(*buckets));
            }
            bk = &buckets[nb++];
            memset(bk, 0, sizeof(*bk));
            bk->obj_idx = e->own_idx;
        }
        if (bk->len == bk->cap) {
            bk->cap = bk->cap ? bk->cap * 2u : 8u;
            bk->items = (ObjBssItem *)xrealloc(bk->items, bk->cap * sizeof(*bk->items));
        }
        bk->items[bk->len].addr = addr;
        bk->items[bk->len].name = xstrdup(nm);
        bk->items[bk->len].size = e->own_sz;
        bk->items[bk->len].seq = seq++;
        bk->len++;
    }
    fclose(f);

    if (nb > 1u) qsort(buckets, nb, sizeof(*buckets), cmp_obj_bucket);
    for (i = 0; i < nb; i++) {
        ObjBssBucket *bk = &buckets[i];
        if (bk->len >= 2u) {
            size_t path_cap = strlen(outdir) + 48u;
            char *path = (char *)xmalloc(path_cap);
            FILE *out;
            uint64_t cur = 0u;
            qsort(bk->items, bk->len, sizeof(*bk->items), cmp_obj_bss_item);
            snprintf(path, path_cap, "%s/ob%llu.s", outdir, (unsigned long long)bk->obj_idx);
            out = fopen(path, "wb");
            if (!out) die("cannot write per-object bss assembly");
            fputs("\t.section .bss\r\n", out);
            for (j = 0; j < bk->len; j++) {
                uint64_t sz = bk->items[j].size;
                uint64_t al = uninit_align(sz);
                uint64_t nxt = align_up(cur, al);
                if (nxt > cur) {
                    fprintf(out, "\t.space %llu\r\n", (unsigned long long)(nxt - cur));
                    cur = nxt;
                }
                fprintf(
                    out,
                    "\t.globl %s\r\n%s:\r\n\t.space %llu\r\n",
                    bk->items[j].name,
                    bk->items[j].name,
                    (unsigned long long)sz
                );
                cur += sz;
            }
            if (fclose(out) != 0) die("close per-object bss assembly failed");
            printf("%llu\n", (unsigned long long)bk->obj_idx);
            free(path);
        }
        for (j = 0; j < bk->len; j++) free(bk->items[j].name);
        free(bk->items);
    }
    free(buckets);
    free(line);
    symmap_free(&syms);
}

/* ---- PS1 asset formatting & direct retail extraction ---- */

static void normalize_ps1_layout(const char *layout, char *out, size_t cap) {
    if (strncmp(layout, "asm_psx ", 8u) == 0) {
        if (11u + strlen(layout + 8u) >= cap) die("asset layout too long");
        snprintf(out, cap, "asm_dollar %s", layout + 8u);
    } else {
        if (strlen(layout) >= cap) die("asset layout too long");
        snprintf(out, cap, "%s", layout);
    }
}

static void asset(const char *raw_path, const char *out_path, const char *layout) {
    size_t n = 0;
    uint8_t *b = read_file_all(raw_path, &n);
    char l[512];
    normalize_ps1_layout(layout, l, sizeof(l));
    emit_data_array(b, n, l, "compact", out_path);
    free(b);
}

static void extract_ps1_asset(
    const char *exe_path,
    const char *fmt,
    const char *load_hex,
    const char *addr_hex,
    const char *size_str,
    const char *expected_sha,
    const char *layout,
    const char *out_path
) {
    size_t n = 0;
    int is_raw = (strcmp(fmt, "raw") == 0);
    size_t hdr = is_raw ? 0u : 2048u;
    uint8_t *b = read_file_all(exe_path, &n);
    uint64_t taddr = is_raw ? parse_u64(load_hex) : (uint64_t)u32_at(b, n, 24u);
    uint64_t addr = parse_hex_u64(addr_hex);
    uint64_t sz = parse_dec_u64(size_str);
    uint64_t off64;
    char got[65];
    char l[512];

    if (addr < taddr) die("asset address below load address");
    off64 = (uint64_t)hdr + (addr - taddr);
    if (off64 > (uint64_t)n || sz > (uint64_t)n - off64) die("asset slice out of bounds");
    sha256_bytes(b + (size_t)off64, (size_t)sz, got);
    if (!hex_eq_ci(got, expected_sha)) {
        fprintf(stderr, "error: asset %s sha256 %s != %s\n", out_path, got, expected_sha);
        free(b);
        exit(1);
    }
    normalize_ps1_layout(layout, l, sizeof(l));
    emit_data_array(b + (size_t)off64, (size_t)sz, l, "compact", out_path);
    free(b);
}

static void read_u32(const char *file, const char *off) {
    size_t n = 0;
    uint8_t *b = read_file_all(file, &n);
    size_t p = (size_t)parse_u64(off);
    printf("%u\n", (unsigned)u32_at(b, n, p));
    free(b);
}

int main(int argc, char **argv) {
    (void)wr_u16le;
    if (argc >= 2) {
        if (strcmp(argv[1], "read-u32-le") == 0) {
            need_argc(argc, 4, "read-u32-le <file> <offset>");
            read_u32(argv[2], argv[3]);
            return 0;
        }
        if (strcmp(argv[1], "inspect-sn-obj") == 0) {
            need_argc(argc, 3, "inspect-sn-obj <in.obj>");
            inspect_sn(argv[2]);
            return 0;
        }
        if (strcmp(argv[1], "pack-sn-lib") == 0) {
            need_argc(argc, 5, "pack-sn-lib <out.lib> <plain|marked> <spec.tsv>");
            pack_lib(argv[2], argv[3], argv[4]);
            return 0;
        }
        if (strcmp(argv[1], "patch-kit-lib") == 0) {
            need_argc(argc, 6, "patch-kit-lib <kit.lib> <out.lib> <plain|marked> <pmap.tsv>");
            patch_lib(argv[2], argv[3], argv[4], argv[5]);
            return 0;
        }
        if (strcmp(argv[1], "cpe-to-exe") == 0) {
            if (argc != 5 && argc != 6) {
                die("usage: build_tool cpe-to-exe <in.cpe> <out.exe> <marker> [psx-exe|raw]");
            }
            cpe_exe(argv[2], argv[3], argv[4], argc == 6 ? argv[5] : "psx-exe");
            return 0;
        }
        if (strcmp(argv[1], "ecoff-to-exe") == 0) {
            if (argc != 5 && argc != 6) {
                die("usage: build_tool ecoff-to-exe <in.ecoff> <out.exe> <marker> [psx-exe|eco2exe|raw]");
            }
            ecoff_exe(argv[2], argv[3], argv[4], argc == 6 ? argv[5] : "psx-exe");
            return 0;
        }
        if (strcmp(argv[1], "stage-group-archive") == 0) {
            need_argc(argc, 5, "stage-group-archive <src.a> <dst.a> <group>");
            stage_archive(argv[2], argv[3], argv[4]);
            return 0;
        }
        if (strcmp(argv[1], "emit-stated-s") == 0) {
            if (argc != 8 && argc != 9 && argc != 10) {
                die("usage: build_tool emit-stated-s <prog> <lib> <mod> <exe> <stated.tsv> <out.s> [psx-exe|raw] [load_hex]");
            }
            emit_stated(
                argv[2], argv[3], argv[4], argv[5], argv[6], argv[7],
                argc >= 9 ? argv[8] : "psx-exe",
                argc == 10 ? argv[9] : "0"
            );
            return 0;
        }
        if (strcmp(argv[1], "emit-order-sbss-bss") == 0) {
            need_argc(argc, 8, "emit-order-sbss-bss <prog> <all.meta> <inc.meta> <commons.tsv> <bucket_walk> <out.s>");
            emit_order_sbss_bss(argv[2], argv[3], argv[4], argv[5], argv[6], argv[7]);
            return 0;
        }
        if (strcmp(argv[1], "emit-per-object-bss") == 0) {
            need_argc(argc, 6, "emit-per-object-bss <prog> <inc.meta> <commons.tsv> <outdir>");
            emit_per_object_bss(argv[2], argv[3], argv[4], argv[5]);
            return 0;
        }
        if (strcmp(argv[1], "emit-ps1-asset") == 0) {
            need_argc(argc, 5, "emit-ps1-asset <raw> <out> <layout>");
            asset(argv[2], argv[3], argv[4]);
            return 0;
        }
        if (strcmp(argv[1], "extract-ps1-asset") == 0) {
            need_argc(argc, 10, "extract-ps1-asset <exe> <fmt> <load_hex> <addr_hex> <size> <sha256> <layout> <out>");
            extract_ps1_asset(argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8], argv[9]);
            return 0;
        }
    }
    {
        int r = build_tool_common_dispatch(argc, argv);
        if (r >= 0) return r;
    }
    fprintf(
        stderr,
        "usage: build_tool <read-u32-le|inspect-sn-obj|pack-sn-lib|patch-kit-lib|"
        "cpe-to-exe|ecoff-to-exe|stage-group-archive|emit-stated-s|emit-order-sbss-bss|"
        "emit-per-object-bss|emit-ps1-asset|extract-ps1-asset|sha256|verify-sha256|"
        "slice|emit-array> ...\n"
    );
    return 2;
}
