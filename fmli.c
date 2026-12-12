#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <ctype.h>

#define MAX_CELLS 65536
#define MAX_SRC   1048576

typedef struct {
    int64_t x, y, z;
    uint64_t raw;
    int bits;
    bool is_signed;
} Register;

typedef struct {
    Register cells[MAX_CELLS];
    size_t count;
    int64_t px, py, pz;
    int64_t xmr, ymr, zmr;
    bool last_cond;
} VM;

static uint64_t bit_mask(int bits) {
    if (bits >= 64) return UINT64_MAX;
    return (1ULL << bits) - 1ULL;
}

static int64_t read_val(const Register *r) {
    uint64_t m = bit_mask(r->bits);
    uint64_t v = r->raw & m;
    if (!r->is_signed || r->bits >= 64) return (int64_t)v;
    uint64_t sign_bit = 1ULL << (r->bits - 1);
    if (v & sign_bit) {
        return (int64_t)(v | ~m);
    }
    return (int64_t)v;
}

static void write_val(Register *r, int64_t val) {
    r->raw = ((uint64_t)val) & bit_mask(r->bits);
}

static int64_t min_val(const Register *r) {
    if (!r->is_signed) return 0;
    if (r->bits >= 64) return INT64_MIN;
    return -(1LL << (r->bits - 1));
}

static int64_t max_val(const Register *r) {
    if (!r->is_signed) {
        if (r->bits >= 64) return (int64_t)UINT64_MAX;
        return (int64_t)bit_mask(r->bits);
    }
    if (r->bits >= 64) return INT64_MAX;
    return (1LL << (r->bits - 1)) - 1LL;
}

static void wipe_reg(Register *r, int bits) {
    r->bits = bits;
    r->raw = 0;
}

static Register *get_reg(VM *vm, int64_t x, int64_t y, int64_t z) {
    for (size_t i = 0; i < vm->count; i++) {
        if (vm->cells[i].x == x && vm->cells[i].y == y && vm->cells[i].z == z) {
            return &vm->cells[i];
        }
    }
    if (vm->count >= MAX_CELLS) {
        fprintf(stderr, "FML Error: Out of 3D register memory.\n");
        exit(1);
    }
    Register *r = &vm->cells[vm->count++];
    r->x = x; r->y = y; r->z = z;
    r->bits = 8;
    r->is_signed = false;
    r->raw = 0;
    return r;
}

static Register *pr(VM *vm) {
    return get_reg(vm, vm->px, vm->py, vm->pz);
}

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

static int64_t parse_index(VM *vm, const char *src, size_t *ip, bool execute_action) {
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

    bool inside_wipe = false;
    for (size_t k = p; k < end; k++) {
        if (src[k] == '.') inside_wipe = true;
    }

    Register *target = get_reg(vm, x, y, z);

    if (inside_wipe) {
        target->raw = 0;
        return 0;
    }

    if (execute_action) {
        skip_ws_and_comments(src, ip);
        char next = src[*ip];
        if (next == '+') {
            write_val(target, read_val(target) + 1);
            (*ip)++;
        } else if (next == '-') {
            write_val(target, read_val(target) - 1);
            (*ip)++;
        } else if (next == '*') {
            target->is_signed = !target->is_signed;
            (*ip)++;
        } else if (next == '.') {
            target->raw = 0;
            (*ip)++;
        }
    }

    return read_val(target);
}

static void parse_paren_expr(VM *vm, const char *src, size_t *ip) {
    (*ip)++;
    int64_t acc = 0;
    char op = '+';
    bool has_lhs = false;
    bool pending_op = false;

    while (src[*ip] && src[*ip] != ')') {
        skip_ws_and_comments(src, ip);
        if (src[*ip] == ')' || !src[*ip]) break;

        if (src[*ip] == '[') {
            int64_t val = parse_index(vm, src, ip, false);
            if (!has_lhs) {
                acc = val;
                has_lhs = true;
            } else {
                switch (op) {
                    case '+': acc += val; break;
                    case '-': acc -= val; break;
                    case '*': acc *= val; break;
                    case '/': acc = (val != 0) ? (acc / val) : 0; break;
                    case '%': acc = (val != 0) ? (acc % val) : 0; break;
                }
                pending_op = false;
            }
        } else if (isdigit((unsigned char)src[*ip])) {
            char *endptr = NULL;
            int64_t num = strtoll(src + *ip, &endptr, 10);
            *ip = (size_t)(endptr - src);
            if (!has_lhs) {
                acc = num;
                has_lhs = true;
            } else {
                switch (op) {
                    case '+': acc += num; break;
                    case '-': acc -= num; break;
                    case '*': acc *= num; break;
                    case '/': acc = (num != 0) ? (acc / num) : 0; break;
                    case '%': acc = (num != 0) ? (acc % num) : 0; break;
                }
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
                acc = val;
                has_lhs = true;
            } else {
                switch (op) {
                    case '+': acc += val; break;
                    case '-': acc -= val; break;
                    case '*': acc *= val; break;
                    case '/': acc = (val != 0) ? (acc / val) : 0; break;
                    case '%': acc = (val != 0) ? (acc % val) : 0; break;
                }
                pending_op = false;
            }
        } else {
            (*ip)++;
        }
    }

    if (pending_op) {
        switch (op) {
            case '+': acc += 0; break;
            case '-': acc -= 0; break;
            case '*': acc *= 0; break;
            case '/': acc = 0; break;
            case '%': acc = 0; break;
        }
    }

    if (src[*ip] == ')') (*ip)++;
    write_val(pr(vm), acc);
}

static int run_fml(const char *src) {
    VM *vm = calloc(1, sizeof(VM));
    if (!vm) {
        fprintf(stderr, "FML Error: Failed to allocate VM memory.\n");
        return 1;
    }

    vm->px = -1;
    vm->py = 0;
    vm->pz = 0;
    get_reg(vm, -1, 0, 0);

    size_t ip = 0;
    bool skipping_else = false;

    while (src[ip]) {
        skip_ws_and_comments(src, &ip);
        if (!src[ip]) break;

        if (skipping_else) {
            if (src[ip] == '?' && src[ip + 1] == '!') {
                ip += 2;
                skipping_else = false;
                while (src[ip]) {
                    if (src[ip] == ',' && src[ip + 1] == ',') {
                        while (src[ip] && src[ip] != '\n') ip++;
                    } else if (src[ip] == '?' && src[ip + 1] == '!') {
                        ip += 2;
                    } else {
                        ip++;
                    }
                }
                break;
            }
            ip++;
            continue;
        }

        if (src[ip] == '$' && src[ip + 1] == '$' && src[ip + 2] == '#') {
            wipe_reg(pr(vm), 64); ip += 3;
        } else if (src[ip] == '$' && src[ip + 1] == '$') {
            wipe_reg(pr(vm), 64); ip += 2;
        } else if (src[ip] == '$' && src[ip + 1] == '#') {
            wipe_reg(pr(vm), 32); ip += 2;
        } else if (src[ip] == '#' && src[ip + 1] == '$') {
            wipe_reg(pr(vm), 4);  ip += 2;
        } else if (src[ip] == '$') {
            wipe_reg(pr(vm), 16); ip += 1;
        } else if (src[ip] == '#') {
            wipe_reg(pr(vm), 8);  ip += 1;
        } else if (src[ip] == '?' && src[ip + 1] == '?') {
            ip += 2;
            skip_ws_and_comments(src, &ip);
            bool cond = (read_val(pr(vm)) == 1);
            vm->last_cond = cond;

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

                if (cond) {
                    vm->px = tx; vm->py = ty; vm->pz = tz;
                    get_reg(vm, tx, ty, tz);
                }
            } else {
                if (cond) {
                    vm->px = -1; vm->py = 0; vm->pz = 0;
                }
            }
        } else if (src[ip] == '?' && src[ip + 1] == '!') {
            ip += 2;
            if (vm->last_cond) {
                skipping_else = true;
            }
        } else if (src[ip] == '(') {
            parse_paren_expr(vm, src, &ip);
        } else if (src[ip] == '[') {
            parse_index(vm, src, &ip, true);
        } else if (src[ip] == ',' && src[ip + 1] == '.') {
            printf("%c", (char)(read_val(pr(vm)) & 0xFF));
            fflush(stdout);
            ip += 2;
        } else if (src[ip] == '.' && src[ip + 1] == ',') {
            printf("%lld\n", (long long)read_val(pr(vm)));
            fflush(stdout);
            ip += 2;
        } else if (src[ip] == ',' && src[ip + 1] == '%') {
            char buf[256];
            int64_t ch = 0;
            fflush(stdout);
            while (fgets(buf, sizeof(buf), stdin)) {
                size_t k = 0;
                while (buf[k] && isspace((unsigned char)buf[k])) k++;
                if (buf[k] != '\0') {
                    ch = (unsigned char)buf[k];
                    break;
                }
            }
            write_val(pr(vm), ch);
            ip += 2;
        } else if (src[ip] == '%') {
            char buf[256];
            int64_t num = 0;
            fflush(stdout);
            while (fgets(buf, sizeof(buf), stdin)) {
                char *endptr = NULL;
                num = strtoll(buf, &endptr, 10);
                if (endptr != buf) break;
            }
            write_val(pr(vm), num);
            ip += 1;
        } else if (src[ip] == ':' && src[ip + 1] == ',') {
            vm->ymr = read_val(pr(vm));
            ip += 2;
        } else if (src[ip] == ';' && src[ip + 1] == ',') {
            vm->zmr = read_val(pr(vm));
            ip += 2;
        } else if (src[ip] == ',') {
            vm->xmr = read_val(pr(vm));
            ip += 1;
        } else if (src[ip] == '!') {
            vm->px += vm->xmr;
            vm->py += vm->ymr;
            vm->pz += vm->zmr;
            get_reg(vm, vm->px, vm->py, vm->pz);
            ip += 1;
        } else if (src[ip] == '*') {
            pr(vm)->is_signed = !pr(vm)->is_signed;
            ip += 1;
        } else if (src[ip] == '<') {
            write_val(pr(vm), min_val(pr(vm)));
            ip += 1;
        } else if (src[ip] == '>') {
            write_val(pr(vm), max_val(pr(vm)));
            ip += 1;
        } else if (src[ip] == '+') {
            write_val(pr(vm), read_val(pr(vm)) + 1);
            ip += 1;
        } else if (src[ip] == '-') {
            write_val(pr(vm), read_val(pr(vm)) - 1);
            ip += 1;
        } else if (src[ip] == '.') {
            write_val(pr(vm), 0);
            ip += 1;
        } else {
            ip += 1;
        }
    }
    Register *vr = get_reg(vm, -1, 0, 0);
    int exit_code = 0;
    if (vr->bits == 16) {
    exit_code = 0;
    } else if (vr->bits == 8) {
        fprintf(stderr, "[FML] Status (#): Try again.\n");
        exit_code = 1;
    } else if (vr->bits == 4) {
        fprintf(stderr, "[FML] Status (#$): Try again and log.\n");
        for (size_t i = 0; i < vm->count; i++) {
            fprintf(stderr, "  R%lld/%lld/%lld = %lld (%d-bit %s)\n",
            (long long)vm->cells[i].x,
            (long long)vm->cells[i].y,
            (long long)vm->cells[i].z,
            (long long)read_val(&vm->cells[i]),
            vm->cells[i].bits,
            vm->cells[i].is_signed ? "signed" : "unsigned");
        }
    exit_code = 2;
    }
    free(vm);
    return exit_code;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <program.fml>\n", argv[0]);
        return 1;
    }

    FILE *f = fopen(argv[1], "rb");
    if (!f) {
        perror("Failed to open FML file");
        return 1;
    }
    char *src = calloc(1, MAX_SRC);
    if (!src) {
        fclose(f);
        return 1;
    }
    size_t n = fread(src, 1, MAX_SRC - 1, f);
    src[n] = '\0';
    fclose(f);
    int code = run_fml(src);
    free(src);
    return code;
}
