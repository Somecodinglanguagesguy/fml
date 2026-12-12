#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <ctype.h>

#define MAX_SRC 1048576

static void skip_ws_and_comments(const char *src, size_t *ip) {
    while (src[*ip]) {
        if (isspace((unsigned char)src[*ip])) {
            (*ip)++;
        } else if (src[*ip] == ',' && src[*ip + 1] == ',') {
            while (src[*ip] && src[*ip] != '\n') (*ip)++;
        } else {
            break;
        }
    }
}

static int64_t eval_coord_axis(const char *s, size_t *p, size_t end) {
    int64_t v = 0;
    while (*p < end && s[*p] != '/') {
        if (s[*p] == '+') v++;
        else if (s[*p] == '-') v--;
        (*p)++;
    }
    return v;
}

static bool has_return_protocol(const char *src) {
    // Strip whitespace and `,,` comments into a normalized token stream
    char *norm = calloc(1, MAX_SRC);
    if (!norm) return false;
    size_t j = 0;
    for (size_t i = 0; src[i]; ) {
        if (isspace((unsigned char)src[i])) {
            i++;
        } else if (src[i] == ',' && src[i + 1] == ',') {
            while (src[i] && src[i] != '\n') i++;
        } else {
            norm[j++] = src[i++];
        }
    }
    norm[j] = '\0';

    bool ok = (strstr(norm, "$*.;,:,")  != NULL) ||
              (strstr(norm, "#*.;,:,")  != NULL) ||
              (strstr(norm, "#$*.;,:,") != NULL) ||
              (strstr(norm, "$*;,:,")   != NULL) ||
              (strstr(norm, "#*;,:,")   != NULL) ||
              (strstr(norm, "#$*;,:,")  != NULL);

    free(norm);
    return ok;
}

static void emit_runtime(FILE *out) {
    fprintf(out,
        "#include <stdio.h>\n"
        "#include <stdlib.h>\n"
        "#include <stdint.h>\n"
        "#include <stdbool.h>\n"
        "#include <string.h>\n"
        "#include <ctype.h>\n\n"
        "#define MAX_CELLS 65536\n\n"
        "typedef struct { int64_t x, y, z; uint64_t raw; int bits; bool is_signed; } Reg;\n"
        "static Reg cells[MAX_CELLS];\n"
        "static size_t cell_count = 0;\n"
        "static int64_t px = -1, py = 0, pz = 0;\n"
        "static int64_t xmr = 0, ymr = 0, zmr = 0;\n\n"
        "static bool last_cond = false;\n"
        "static uint64_t bit_mask(int b) { return (b >= 64) ? UINT64_MAX : ((1ULL << b) - 1ULL); }\n\n"
        "static Reg *get_reg(int64_t x, int64_t y, int64_t z) {\n"
        "    for (size_t i = 0; i < cell_count; i++)\n"
        "        if (cells[i].x == x && cells[i].y == y && cells[i].z == z) return &cells[i];\n"
        "    Reg *r = &cells[cell_count++];\n"
        "    r->x = x; r->y = y; r->z = z; r->bits = 8; r->is_signed = false; r->raw = 0;\n"
        "    return r;\n"
        "}\n\n"
        "static Reg *pr(void) { return get_reg(px, py, pz); }\n\n"
        "static int64_t read_r(const Reg *r) {\n"
        "    uint64_t m = bit_mask(r->bits), v = r->raw & m;\n"
        "    if (!r->is_signed || r->bits >= 64) return (int64_t)v;\n"
        "    uint64_t sb = 1ULL << (r->bits - 1);\n"
        "    return (v & sb) ? (int64_t)(v | ~m) : (int64_t)v;\n"
        "}\n\n"
        "static void write_r(Reg *r, int64_t v) { r->raw = ((uint64_t)v) & bit_mask(r->bits); }\n\n"
        "static int64_t min_r(const Reg *r) {\n"
        "    if (!r->is_signed) return 0;\n"
        "    return (r->bits >= 64) ? INT64_MIN : -(1LL << (r->bits - 1));\n"
        "}\n\n"
        "static int64_t max_r(const Reg *r) {\n"
        "    if (!r->is_signed) return (r->bits >= 64) ? (int64_t)UINT64_MAX : (int64_t)bit_mask(r->bits);\n"
        "    return (r->bits >= 64) ? INT64_MAX : ((1LL << (r->bits - 1)) - 1LL);\n"
        "}\n\n"
        "static int64_t read_num_in(void) {\n"
        "    char buf[256]; int64_t n = 0;\n"
        "    while (fgets(buf, sizeof(buf), stdin)) {\n"
        "        char *e = NULL; n = strtoll(buf, &e, 10);\n"
        "        if (e != buf) break;\n"
        "    }\n"
        "    return n;\n"
        "}\n\n"
        "static int64_t read_chr_in(void) {\n"
        "    char buf[256];\n"
        "    while (fgets(buf, sizeof(buf), stdin)) {\n"
        "        size_t k = 0; while (buf[k] && isspace((unsigned char)buf[k])) k++;\n"
        "        if (buf[k] != '\\0') return (unsigned char)buf[k];\n"
        "    }\n"
        "    return 0;\n"
        "}\n\n"
        "int main(void) {\n"
        "    get_reg(-1, 0, 0);\n"
    );
}

static void compile_paren(FILE *out, const char *src, size_t *ip) {
    (*ip)++;
    fprintf(out, "    { int64_t acc = 0; ");
    char op = '+';
    bool has_lhs = false;
    bool pending_op = false;

    while (src[*ip] && src[*ip] != ')') {
        skip_ws_and_comments(src, ip);
        if (src[*ip] == ')' || !src[*ip]) break;

        if (src[*ip] == '[') {
            (*ip)++;
            size_t start = *ip;
            while (src[*ip] && src[*ip] != ']') (*ip)++;
            size_t end = *ip;
            if (src[*ip] == ']') (*ip)++;
            size_t p = start;
            int64_t x = eval_coord_axis(src, &p, end);
            if (p < end && src[p] == '/') p++;
            int64_t y = eval_coord_axis(src, &p, end);
            if (p < end && src[p] == '/') p++;
            int64_t z = eval_coord_axis(src, &p, end);

            if (!has_lhs) {
                fprintf(out, "acc = read_r(get_reg(%lldLL, %lldLL, %lldLL)); ",
                        (long long)x, (long long)y, (long long)z);
                has_lhs = true;
            } else {
                fprintf(out, "{ int64_t rhs = read_r(get_reg(%lldLL, %lldLL, %lldLL)); ",
                        (long long)x, (long long)y, (long long)z);
                if (op == '+') fprintf(out, "acc += rhs; ");
                else if (op == '-') fprintf(out, "acc -= rhs; ");
                else if (op == '*') fprintf(out, "acc *= rhs; ");
                else if (op == '/') fprintf(out, "acc = (rhs != 0) ? (acc / rhs) : 0; ");
                else if (op == '%') fprintf(out, "acc = (rhs != 0) ? (acc %% rhs) : 0; ");
                fprintf(out, "} ");
                pending_op = false;
            }
        } else if (isdigit((unsigned char)src[*ip])) {
            char *endptr = NULL;
            int64_t num = strtoll(src + *ip, &endptr, 10);
            *ip = (size_t)(endptr - src);
            if (!has_lhs) {
                fprintf(out, "acc = %lldLL; ", (long long)num);
                has_lhs = true;
            } else {
                if (op == '+') fprintf(out, "acc += %lldLL; ", (long long)num);
                else if (op == '-') fprintf(out, "acc -= %lldLL; ", (long long)num);
                else if (op == '*') fprintf(out, "acc *= %lldLL; ", (long long)num);
                else if (op == '/') fprintf(out, "acc = (%lldLL != 0) ? (acc / %lldLL) : 0; ", (long long)num, (long long)num);
                else if (op == '%') fprintf(out, "acc = (%lldLL != 0) ? (acc %% %lldLL) : 0; ", (long long)num, (long long)num);
                pending_op = false;
            }
        } else if (!pending_op && has_lhs && strchr("+-*/%", src[*ip])) {
            op = src[*ip];
            pending_op = true;
            (*ip)++;
        } else if (src[*ip] == '+' || src[*ip] == '-') {
            int64_t val = 0;
            while (src[*ip] == '+' || src[*ip] == '-') {
                if (src[*ip] == '+') val++;
                else val--;
                (*ip)++;
                skip_ws_and_comments(src, ip);
            }
            if (!has_lhs) {
                fprintf(out, "acc = %lldLL; ", (long long)val);
                has_lhs = true;
            } else {
                if (op == '+') fprintf(out, "acc += %lldLL; ", (long long)val);
                else if (op == '-') fprintf(out, "acc -= %lldLL; ", (long long)val);
                else if (op == '*') fprintf(out, "acc *= %lldLL; ", (long long)val);
                else if (op == '/') fprintf(out, "acc = (%lldLL != 0) ? (acc / %lldLL) : 0; ", (long long)val, (long long)val);
                else if (op == '%') fprintf(out, "acc = (%lldLL != 0) ? (acc %% %lldLL) : 0; ", (long long)val, (long long)val);
                pending_op = false;
            }
        } else {
            (*ip)++;
        }
    }

    if (pending_op && (op == '*' || op == '/' || op == '%')) {
        fprintf(out, "acc = 0; ");
    }

    if (src[*ip] == ')') (*ip)++;
    fprintf(out, "write_r(pr(), acc); }\n");
}

static void compile_fml(const char *src, FILE *out) {
    emit_runtime(out);
    size_t ip = 0;
    int open_elses = 0;
    int cond_stack[64];
    int else_depth_stack[64];
    int cond_top = 0;
    int cond_id = 0;

    while (src[ip]) {
        skip_ws_and_comments(src, &ip);
        if (!src[ip]) break;

        if (src[ip] == '$' && src[ip + 1] == '$' && src[ip + 2] == '#') {
            fprintf(out, "    pr()->bits = 64; pr()->raw = 0;\n"); ip += 3;
        } else if (src[ip] == '$' && src[ip + 1] == '$') {
            fprintf(out, "    pr()->bits = 64; pr()->raw = 0;\n"); ip += 2;
        } else if (src[ip] == '$' && src[ip + 1] == '#') {
            fprintf(out, "    pr()->bits = 32; pr()->raw = 0;\n"); ip += 2;
        } else if (src[ip] == '#' && src[ip + 1] == '$') {
            fprintf(out, "    pr()->bits = 4; pr()->raw = 0;\n"); ip += 2;
        } else if (src[ip] == '$') {
            fprintf(out, "    pr()->bits = 16; pr()->raw = 0;\n"); ip += 1;
        } else if (src[ip] == '#') {
            fprintf(out, "    pr()->bits = 8; pr()->raw = 0;\n"); ip += 1;
        } else if (src[ip] == '?' && src[ip + 1] == '?') {
            ip += 2;
            skip_ws_and_comments(src, &ip);
            int id = cond_id++;
            cond_stack[cond_top] = id;
            else_depth_stack[cond_top] = open_elses;
            cond_top++;
            fprintf(out, "    bool cond_%d = (read_r(pr()) == 1);\n", id);
            fprintf(out, "    if (cond_%d) {\n", id);
            if (src[ip] == '[') {
                size_t temp_ip = ip + 1;
                size_t end = temp_ip;
                while (src[end] && src[end] != ']') end++;
                int64_t tx = eval_coord_axis(src, &temp_ip, end);
                if (temp_ip < end && src[temp_ip] == '/') temp_ip++;
                int64_t ty = eval_coord_axis(src, &temp_ip, end);
                if (temp_ip < end && src[temp_ip] == '/') temp_ip++;
                int64_t tz = eval_coord_axis(src, &temp_ip, end);
                ip = (src[end] == ']') ? end + 1 : end;
                fprintf(out, "        px = %lldLL; py = %lldLL; pz = %lldLL; get_reg(px, py, pz);\n",
                (long long)tx, (long long)ty, (long long)tz);
            } else {
                fprintf(out, "        px = -1; py = 0; pz = 0;\n");
            }
        } else if (src[ip] == '?' && src[ip + 1] == '!') {
            ip += 2;
            int id = 0;
            int target_else_depth = 0;
            if (cond_top > 0) {
                cond_top--;
                id = cond_stack[cond_top];
                target_else_depth = else_depth_stack[cond_top];
            }
            while (open_elses > target_else_depth) {
                fprintf(out, "    }\n");
                open_elses--;
            }
            fprintf(out, "    }\n");
            fprintf(out, "    if (!cond_%d) {\n", id);
            open_elses++;
        } else if (src[ip] == '(') {
            compile_paren(out, src, &ip);
        } else if (src[ip] == '[') {
            ip++;
            size_t start = ip;
            while (src[ip] && src[ip] != ']') ip++;
            size_t end = ip;
            if (src[ip] == ']') ip++;

            size_t p = start;
            int64_t x = eval_coord_axis(src, &p, end);
            if (p < end && src[p] == '/') p++;
            int64_t y = eval_coord_axis(src, &p, end);
            if (p < end && src[p] == '/') p++;
            int64_t z = eval_coord_axis(src, &p, end);

            bool inside_wipe = false;
            for (size_t k = start; k < end; k++) {
                if (src[k] == '.') inside_wipe = true;
            }

            if (inside_wipe) {
                fprintf(out, "    get_reg(%lldLL, %lldLL, %lldLL)->raw = 0;\n",
                        (long long)x, (long long)y, (long long)z);
            } else {
                skip_ws_and_comments(src, &ip);
                char next = src[ip];
                if (next == '+') {
                    fprintf(out, "    { Reg *t = get_reg(%lldLL, %lldLL, %lldLL); write_r(t, read_r(t) + 1); }\n",
                            (long long)x, (long long)y, (long long)z);
                    ip++;
                } else if (next == '-') {
                    fprintf(out, "    { Reg *t = get_reg(%lldLL, %lldLL, %lldLL); write_r(t, read_r(t) - 1); }\n",
                            (long long)x, (long long)y, (long long)z);
                    ip++;
                } else if (next == '*') {
                    fprintf(out, "    get_reg(%lldLL, %lldLL, %lldLL)->is_signed ^= 1;\n",
                            (long long)x, (long long)y, (long long)z);
                    ip++;
                } else if (next == '.') {
                    fprintf(out, "    get_reg(%lldLL, %lldLL, %lldLL)->raw = 0;\n",
                            (long long)x, (long long)y, (long long)z);
                    ip++;
                }
            }
        } else if (src[ip] == ',' && src[ip + 1] == '.') {
            fprintf(out, "    putchar((char)(read_r(pr()) & 0xFF)); fflush(stdout);\n");
            ip += 2;
        } else if (src[ip] == '.' && src[ip + 1] == ',') {
            fprintf(out, "    printf(\"%%lld\\n\", (long long)read_r(pr())); fflush(stdout);\n");
            ip += 2;
        } else if (src[ip] == ',' && src[ip + 1] == '%') {
            fprintf(out, "    write_r(pr(), read_chr_in());\n");
            ip += 2;
        } else if (src[ip] == '%') {
            fprintf(out, "    write_r(pr(), read_num_in());\n");
            ip += 1;
        } else if (src[ip] == ':' && src[ip + 1] == ',') {
            fprintf(out, "    ymr = read_r(pr());\n");
            ip += 2;
        } else if (src[ip] == ';' && src[ip + 1] == ',') {
            fprintf(out, "    zmr = read_r(pr());\n");
            ip += 2;
        } else if (src[ip] == ',') {
            fprintf(out, "    xmr = read_r(pr());\n");
            ip += 1;
        } else if (src[ip] == '!') {
            fprintf(out, "    px += xmr; py += ymr; pz += zmr; get_reg(px, py, pz);\n");
            ip += 1;
        } else if (src[ip] == '*') {
            fprintf(out, "    pr()->is_signed ^= 1;\n");
            ip += 1;
        } else if (src[ip] == '<') {
            fprintf(out, "    write_r(pr(), min_r(pr()));\n");
            ip += 1;
        } else if (src[ip] == '>') {
            fprintf(out, "    write_r(pr(), max_r(pr()));\n");
            ip += 1;
        } else if (src[ip] == '+') {
            fprintf(out, "    write_r(pr(), read_r(pr()) + 1);\n");
            ip += 1;
        } else if (src[ip] == '-') {
            fprintf(out, "    write_r(pr(), read_r(pr()) - 1);\n");
            ip += 1;
        } else if (src[ip] == '.') {
            fprintf(out, "    write_r(pr(), 0);\n");
            ip += 1;
        } else {
            ip += 1;
        }
    }
    while (cond_top > 0) {
        fprintf(out, "    }\n");
        cond_top--;
    }
    while (open_elses > 0) {
        fprintf(out, "    }\n");
        open_elses--;
    }
    fprintf(out,
    "    Reg *vr = get_reg(-1, 0, 0);\n"
    "    if (vr->bits == 16) return 0;\n"
    "    if (vr->bits == 8) { fprintf(stderr, \"[FML] Status (#): Try again.\\n\"); return 1; }\n"
    "    if (vr->bits == 4) {\n"
    "        fprintf(stderr, \"[FML] Status (#$): Try again and log.\\n\");\n"
    "        for (size_t i = 0; i < cell_count; i++)\n"
    "            fprintf(stderr, \"  R%%lld/%%lld/%%lld = %%lld (%%d-bit %%s)\\n\",\n"
    "                    (long long)cells[i].x, (long long)cells[i].y, (long long)cells[i].z,\n"
    "                    (long long)read_r(&cells[i]), cells[i].bits,\n"
    "                    cells[i].is_signed ? \"signed\" : \"unsigned\");\n"
    "        return 2;\n"
    "    }\n"
    "    return 0;\n}\n"
    );
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <program.fml> [output_exe]\n", *(argv + 0));
        return 1;
    }

    const char *in_path = *(argv + 1);
    const char *out_exe = (argc >= 3) ? *(argv + 2) : "a.exe";

    FILE *f = fopen(in_path, "rb");
    if (!f) {
        perror("Failed to open FML file");
        return 1;
    }

    char *src = calloc(1, MAX_SRC);
    if (!src) { fclose(f); return 1; }
    size_t n = fread(src, 1, MAX_SRC - 1, f);
    src[n] = '\0';
    fclose(f);

    if (!has_return_protocol(src)) {
        fprintf(stderr, "FML Compile Error: Missing return protocol ($ * . ;, :, , | # * . ;, :, , | #$ * . ;, :, ,).\n");
        free(src);
        return 1;
    }

    FILE *c_out = fopen("_fml_out.c", "wb");
    if (!c_out) {
        perror("Failed to create intermediate C file");
        free(src);
        return 1;
    }

    compile_fml(src, c_out);
    fclose(c_out);
    free(src);

    char cmd[1024];
    snprintf(cmd, sizeof(cmd), "gcc -O2 _fml_out.c -o \"%s\"", out_exe);
    int res = system(cmd);
    if (res != 0) {
        fprintf(stderr, "GCC compilation failed.\n");
        return 1;
    }

    printf("Compiled %s -> %s (and generated _fml_out.c)\n", in_path, out_exe);
    return 0;
}
