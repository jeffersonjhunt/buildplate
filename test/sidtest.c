/* sidtest.c: the tunes' test. Runs each JOBnn.SID's own code on a 6502, as a .sid player does, and compares every
 * frame it plays with JOBnn.REG, the register writes of tools/sidtrack.py that the tune was made from:
 *
 *   - after each play call, every register of both SIDs;
 *   - in each call, the order of a voice's writes to its control and envelope registers, for a gate that goes off and
 *     on within a frame starts a note that the last values alone don't show;
 *   - once round the song's loop, and into it again: the same frames come back.
 *
 * Each tune must also write nothing but the SIDs, the timer, its own bytes, the zero page and the stack. The longest
 * call is reported, in the 6502's cycles.
 *
 *   make sidtest        (build/sidtest build/sid/JOB01 ...: the names without .SID and .REG)
 *
 * MIT licence: see TRADEMARKS.md. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned char u8;
typedef unsigned short u16;

/* ---- the 6502: its documented instructions, but for decimal mode */

static u8 mem[65536], A, X, Y, S, P;
static u16 PC;
static long cycles;
static const char *fault;
static unsigned own_lo, own_hi;         /* the tune's bytes: from, up to */

enum { FC = 1, FZ = 2, FI = 4, FD = 8, FB = 16, FU = 32, FV = 64, FN = 128 };

struct write { u8 reg, val; };
static struct write wr[256];
static int nwr, timer_lo = -1, timer_hi = -1;

static u8 rd(unsigned a) { return mem[a & 0xFFFF]; }
static unsigned rd16(unsigned a) { return rd(a) | rd(a + 1) << 8; }

static void wt(unsigned a, u8 v)
{
    a &= 0xFFFF;
    if ((a >= 0xD400 && a <= 0xD418) || (a >= 0xD420 && a <= 0xD438)) {
        if (nwr < 256) { wr[nwr].reg = (u8)a; wr[nwr].val = v; nwr++; }
        else fault = "over 256 writes in a call";
    } else if (a == 0xDC04) timer_lo = v;
    else if (a == 0xDC05) timer_hi = v;
    else if (a >= 0x200 && (a < own_lo || a >= own_hi)) fault = "a write outside the tune";
    mem[a] = v;
}

static void nz(u8 v) { P = (u8)((P & ~(FN | FZ)) | (v & FN) | (v ? 0 : FZ)); }
static void push(u8 v) { mem[0x100 + S--] = v; }
static u8 pull(void) { return mem[0x100 + ++S]; }

static void adc(u8 v)
{
    unsigned r = A + v + (P & FC);
    if (P & FD) fault = "decimal mode";
    P = (u8)((P & ~(FC | FV)) | (r > 255 ? FC : 0) | (~(A ^ v) & (A ^ r) & 0x80 ? FV : 0));
    nz(A = (u8)r);
}

static void cmp(u8 r, u8 v) { P = (u8)((P & ~FC) | (r >= v ? FC : 0)); nz((u8)(r - v)); }

static u8 shift(u8 v, int op)           /* 0 ASL, 1 ROL, 2 LSR, 3 ROR */
{
    u8 c = P & FC, out = (u8)(op < 2 ? v >> 7 : v & 1);
    v = (u8)(op < 2 ? v << 1 : v >> 1);
    if (op == 1) v |= c;
    if (op == 3) v |= (u8)(c << 7);
    P = (u8)((P & ~FC) | out);
    nz(v);
    return v;
}

/* One instruction. The opcode is aaabbbcc; the addressing modes follow bbb, but for what is picked out first. */
static void step(void)
{
    u8 op = rd(PC++), aaa = op >> 5, bbb = op >> 2 & 7, cc = op & 3, v;
    unsigned a = 0, base, cross = 0;
    int imm = 0;

    if ((op & 0x1F) == 0x10) {                          /* the branches */
        static const u8 flag[4] = { FN, FV, FC, FZ };
        int taken = !(P & flag[op >> 6]) == !(op & 0x20);
        base = PC + 1;
        cycles += 2;
        if (taken) {
            a = (base + (signed char)rd(PC)) & 0xFFFF;
            cycles += 1 + ((a ^ base) > 0xFF);
            PC = (u16)a;
        } else PC = (u16)base;
        return;
    }
    switch (op) {
    case 0x20: a = rd16(PC); PC++; push(PC >> 8); push((u8)PC); PC = (u16)a; cycles += 6; return;
    case 0x60: PC = pull(); PC |= (u16)(pull() << 8); PC++; cycles += 6; return;
    case 0x4C: PC = (u16)rd16(PC); cycles += 3; return;
    case 0x6C: a = rd16(PC); PC = (u16)(rd(a) | rd((a & 0xFF00) | ((a + 1) & 0xFF)) << 8); cycles += 5; return;
    case 0x48: push(A); cycles += 3; return;
    case 0x08: push(P | FB | FU); cycles += 3; return;
    case 0x68: nz(A = pull()); cycles += 4; return;
    case 0x28: P = pull(); cycles += 4; return;
    case 0x18: P &= ~FC; cycles += 2; return;
    case 0x38: P |= FC; cycles += 2; return;
    case 0x58: P &= ~FI; cycles += 2; return;
    case 0x78: P |= FI; cycles += 2; return;
    case 0xB8: P &= ~FV; cycles += 2; return;
    case 0xD8: P &= ~FD; cycles += 2; return;
    case 0xAA: nz(X = A); cycles += 2; return;
    case 0xA8: nz(Y = A); cycles += 2; return;
    case 0x8A: nz(A = X); cycles += 2; return;
    case 0x98: nz(A = Y); cycles += 2; return;
    case 0xBA: nz(X = S); cycles += 2; return;
    case 0x9A: S = X; cycles += 2; return;
    case 0xE8: nz(++X); cycles += 2; return;
    case 0xC8: nz(++Y); cycles += 2; return;
    case 0xCA: nz(--X); cycles += 2; return;
    case 0x88: nz(--Y); cycles += 2; return;
    case 0xEA: cycles += 2; return;
    }
    if (cc == 3 || (cc == 0 && aaa < 4 && op != 0x24 && op != 0x2C) || (cc == 2 && bbb == 2 && aaa >= 4)
        || (cc == 2 && (bbb == 4 || bbb == 6 || (bbb == 0 && op != 0xA2))) || op == 0x89 || op == 0x9E || op == 0x9C) {
        fault = "an opcode that isn't documented, or BRK or RTI";
        return;
    }

    /* the operand */
    if (cc == 1 && bbb == 0) { base = rd(PC++) + X; a = rd(base & 0xFF) | rd((base + 1) & 0xFF) << 8; cycles += 6; }
    else if (cc == 1 && bbb == 4) {
        base = rd(PC++); base = rd(base) | rd((base + 1) & 0xFF) << 8;
        a = base + Y; cross = (a ^ base) > 0xFF; cycles += 5;
    } else if (bbb == 0 || (cc == 1 && bbb == 2)) { a = PC++; imm = 1; cycles += 2; }
    else if (bbb == 1) { a = rd(PC++); cycles += 3; }
    else if (bbb == 2) { cycles += 2; A = shift(A, aaa); return; }
    else if (bbb == 3) { a = rd16(PC); PC += 2; cycles += 4; }
    else if (bbb == 5) { a = (rd(PC++) + (cc == 2 && (aaa == 4 || aaa == 5) ? Y : X)) & 0xFF; cycles += 4; }
    else {
        u8 i = bbb == 6 || op == 0xBE ? Y : X;
        base = rd16(PC); PC += 2; a = base + i; cross = (a ^ base) > 0xFF; cycles += 4;
    }
    a &= 0xFFFF;

    if (cc == 1) {
        if (aaa == 4) {                                 /* STA: the indexed forms always take the extra cycle */
            if (imm) { fault = "STA #"; return; }
            if (bbb == 4 || bbb == 6 || bbb == 7) cycles++;
            wt(a, A);
            return;
        }
        cycles += cross;
        v = rd(a);
        switch (aaa) {
        case 0: nz(A |= v); break;
        case 1: nz(A &= v); break;
        case 2: nz(A ^= v); break;
        case 3: adc(v); break;
        case 5: nz(A = v); break;
        case 6: cmp(A, v); break;
        case 7: adc((u8)~v); break;
        }
    } else if (cc == 2) {
        if (aaa == 4) wt(a, X);
        else if (aaa == 5) { cycles += cross; nz(X = rd(a)); }
        else {                                          /* a change in memory: two cycles more, and one if indexed */
            cycles += 2 + (bbb == 7);
            v = rd(a);
            if (aaa < 4) v = shift(v, aaa);
            else nz(v = (u8)(aaa == 6 ? v - 1 : v + 1));
            wt(a, v);
        }
    } else {
        if (aaa == 4) { wt(a, Y); return; }
        cycles += cross;
        v = rd(a);
        if (aaa == 1) P = (u8)((P & ~(FN | FV | FZ)) | (v & (FN | FV)) | (A & v ? 0 : FZ));
        else if (aaa == 5) nz(Y = v);
        else if (aaa == 6) cmp(Y, v);
        else if (aaa == 7) cmp(X, v);
    }
}

/* Call the tune at a, A = 0. The cycles it took, with the JSR; -1 and fault if it went wrong. */
static long call(unsigned a)
{
    long from = cycles;
    S = 0xFF;
    push(0xFF);                                         /* its RTS comes back to $0000 */
    push(0xFF);
    A = 0;
    PC = (u16)a;
    nwr = 0;
    while (PC != 0 && !fault) {
        step();
        if (cycles - from > 200000) fault = "a call that never returns";
    }
    return fault ? -1 : cycles - from + 6;
}

/* ---- the comparison */

struct frame { struct write w[64]; int n; };
static struct frame *want;
static int loop_at, loop_end, nframes;

static int read_reg(const char *name)
{
    static char line[1024];
    FILE *f = fopen(name, "r");
    int i = 0;
    if (!f || !fgets(line, sizeof line, f) || sscanf(line, "%d %d %d", &loop_at, &loop_end, &nframes) != 3) return 0;
    want = calloc((size_t)nframes, sizeof *want);
    while (i < nframes && fgets(line, sizeof line, f)) {
        char *p = line;
        unsigned r, v;
        int used;
        while (want[i].n < 64 && sscanf(p, "%x %x%n", &r, &v, &used) == 2) {
            want[i].w[want[i].n].reg = (u8)r;
            want[i].w[want[i].n].val = (u8)v;
            want[i].n++;
            p += used;
        }
        i++;
    }
    fclose(f);
    return i == nframes && loop_at > 0 && loop_end > loop_at && nframes == loop_end + 1;
}

/* A voice's writes to its control and envelope that change them, in order, from all of a frame's. */
static int strikes(const struct write *w, int n, int voice, const u8 *was, struct write *out)
{
    u8 now[0x40];
    int i, k = 0;
    memcpy(now, was, sizeof now);
    for (i = 0; i < n; i++) {
        int r = w[i].reg, v = (r & 0x1F) / 7, in = (r & 0x1F) % 7;
        if ((r & 0x1F) > 20 || (r >> 5) * 3 + v != voice || in < 4 || now[r] == w[i].val) continue;
        now[r] = w[i].val;
        out[k++] = w[i];
    }
    /* AD and SR next to each other say the same either way round. */
    for (i = 0; i + 1 < k; i++)
        if ((out[i].reg & 0x1F) % 7 == 6 && (out[i + 1].reg & 0x1F) % 7 == 5) {
            struct write t = out[i]; out[i] = out[i + 1]; out[i + 1] = t;
        }
    return k;
}

static int test(const char *stem)
{
    static u8 file[70000];
    static char name[512];
    static struct write got_s[256], want_s[256];
    u8 regs[0x40], want_regs[0x40];
    unsigned init, play, load;
    long n, c, worst = 0, total = 0;
    int i, f, calls, worst_at = 0, changes = 0;
    FILE *fp;

    snprintf(name, sizeof name, "%s.REG", stem);
    if (!read_reg(name)) { printf("%s: can't be read\n", name); return 0; }
    snprintf(name, sizeof name, "%s.SID", stem);
    fp = fopen(name, "rb");
    n = fp ? (long)fread(file, 1, sizeof file, fp) : 0;
    if (fp) fclose(fp);
    /* The header: PSID 3, its data at $7C with the load address first, one song, timed by the CIA, NTSC, two 8580s,
     * the second at $D420. */
    if (n < 0x80 || memcmp(file, "PSID\0\3\0\x7C\0\0", 10) || memcmp(file + 14, "\0\1\0\1\0\0\0\1", 8)
        || file[0x76] != 0 || file[0x77] != 0xA8 || file[0x7A] != 0x42) {
        printf("%s: not the .sid header the game's tunes have\n", name);
        return 0;
    }
    init = file[10] << 8 | file[11];
    play = file[12] << 8 | file[13];
    load = file[0x7C] | file[0x7D] << 8;
    n -= 0x7E;
    if (load + n > 0xA000) { printf("%s: reaches $A000, where a C64 has its BASIC\n", name); return 0; }
    for (i = 0; i < 65536; i++) mem[i] = 0xEA;          /* nothing it may count on */
    memcpy(mem + load, file + 0x7E, (size_t)n);
    own_lo = load;
    own_hi = load + (unsigned)n;
    X = Y = 0xEA;
    P = FU | FI;
    fault = 0;
    timer_lo = timer_hi = -1;

    memset(regs, 0xEA, sizeof regs);
    if (call(init) < 0) { printf("%s: init: %s\n", name, fault); return 0; }
    for (i = 0; i < nwr; i++) regs[wr[i].reg & 0x3F] = wr[i].val;
    memset(want_regs, 0, sizeof want_regs);
    for (i = 0; i < 0x40; i++)
        if ((i & 0x1F) < 25 && regs[i]) { printf("%s: init leaves register %02X at %02X\n", name, i, regs[i]); return 0; }
    i = (timer_hi << 8 | timer_lo) + 1;                 /* 1,022,727 Hz / 60 is 17,045.45 */
    if (timer_lo < 0 || timer_hi < 0 || i < 17045 || i > 17046) {
        printf("%s: the timer is not set for 60 calls a second\n", name);
        return 0;
    }

    /* The song, the loop, and the first frames of the loop again. */
    calls = loop_end + 1 + (loop_end - loop_at - 1) + 1 + 100;
    for (f = 0, i = 0; i < calls; i++) {
        u8 was[0x40], want_was[0x40];
        int k, v;
        c = call(play);
        if (c < 0) { printf("%s: frame %d: %s\n", name, i, fault); return 0; }
        total += c;
        if (c > worst) { worst = c; worst_at = i; }
        memcpy(was, regs, sizeof was);
        memcpy(want_was, want_regs, sizeof want_was);
        for (k = 0; k < nwr; k++) regs[wr[k].reg & 0x3F] = wr[k].val;
        for (k = 0; k < want[f].n; k++) want_regs[want[f].w[k].reg] = want[f].w[k].val;
        changes += want[f].n;
        for (k = 0; k < 0x40; k++)
            if ((k & 0x1F) < 25 && regs[k] != want_regs[k]) {
                printf("%s: call %d (frame %d): register $D4%02X is %02X, not %02X\n", name, i, f, k, regs[k], want_regs[k]);
                return 0;
            }
        for (k = 0; k < nwr; k++) wr[k].reg &= 0x3F;
        for (v = 0; v < 6; v++) {
            int a = strikes(wr, nwr, v, was, got_s), b = strikes(want[f].w, want[f].n, v, want_was, want_s);
            if (a != b || memcmp(got_s, want_s, (size_t)a * sizeof *got_s)) {
                printf("%s: call %d (frame %d): voice %d's control and envelope in another order\n", name, i, f, v);
                return 0;
            }
        }
        f = f == loop_end ? loop_at + 1 : f + 1;
    }
    free(want);
    if (changes < calls) { printf("%s: hardly a song: %d writes\n", name, changes); return 0; }
    printf("%s: %d calls right, %d changes; a call takes %ld cycles, %ld at most (call %d)\n", name, calls, changes,
           total / calls, worst, worst_at);
    return 1;
}

int main(int argc, char **argv)
{
    int i, bad = 0;
    if (argc < 2) { printf("sidtest: no tunes given\n"); return 1; }
    for (i = 1; i < argc; i++) bad += !test(argv[i]);
    printf("sidtest: %d tunes passed, %d failed\n", argc - 1 - bad, bad);
    return bad != 0;
}
