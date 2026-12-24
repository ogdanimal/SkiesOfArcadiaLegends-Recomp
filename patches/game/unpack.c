/* The game's packed files (AKLZ), unpacked with about a third of the work.
 *
 * Nearly every model, script and battle background on the disc is packed. The game has two readers for them, and
 * both take 128 KB of the file at a time and then unpack it byte by byte: every byte goes out through the loader's
 * fields in memory, into a 4 KB window as well, and the waiting reader calls a function for each byte it takes.
 *
 * - fn_801C6F1C, one piece per call (fn_801C6714, the loader that runs beside the game)
 * - fn_801C74D0, the whole file, waiting for each piece (fn_801C6C7C)
 *
 * unpack_piece does the same work with everything in registers. The window isn't needed: a copy always comes from
 * the last 4096 bytes written, and those are in the file's own memory. Before the start of the file the window
 * holds zeros. The loader's fields are the same as the game's after each piece, except the window's contents and
 * the second byte of a copy (+0x7D), which nothing reads again. unpack_wait asks for the pieces as fn_801C6E14 does. */

typedef unsigned char u8;
typedef unsigned int u32;
typedef int s32;

typedef struct Loader {
  s32 state;      /* 0x00: 4 = done */
  u8 file[0x3C];  /* 0x04: DVDFileInfo */
  u32 _40[2];
  u8* out;      /* 0x48 */
  u32 _4C[3];
  s32 asked;    /* 0x58: bytes of the file read or asked for */
  u8 phase;     /* 0x5C: 6 = the next piece, please */
  u8 step;      /* 0x5D: 1 flag, 2 single byte, 3 / 4 a copy's first / second byte */
  u8 _5E[2];
  s32 size;     /* 0x60: of the packed file */
  s32 taken;    /* 0x64 */
  s32 written;  /* 0x68 */
  s32 pos;      /* 0x6C: place in the piece */
  u8* piece;    /* 0x70 */
  s32 window;   /* 0x74: place in the window */
  u8* _78;      /* the window */
  u8 first;     /* 0x7C: a copy's first byte */
  u8 _7D[3];
  u32 flags;    /* 0x80 */
} Loader;

#define PIECE 0x20000

#ifndef UNPACK_CODE
#define UNPACK_CODE __attribute__((section(".unpack")))
#endif

extern s32 fn_8023AB88(void* file, void* to, s32 length, s32 offset, void* callback, s32 priority); /* DVDReadAsyncPrio */
extern s32 fn_8023CD10(void* file);                                                                  /* DVDGetCommandBlockStatus */
extern void fn_801DBF94(s32);
extern s32 fn_801D168C(void);
extern void fn_801D150C(void);

UNPACK_CODE void unpack_piece(Loader* l) {
  const s32 left = l->size - l->taken;
  const s32 pos = left > 0 ? l->pos & (PIECE - 1) : l->pos;
  const u8* const start = l->piece + pos;
  const u8* const piece_end = l->piece + PIECE;
  const u8* const end = left < PIECE - pos ? start + left : piece_end;
  const u8* in = start;
  u8* const base = l->out;
  u8* out = base + l->written;
  u32 flags = l->flags;
  u32 first = l->first;
  s32 step = l->step;

  if (step == 0)
    return;
  if (step == 2)
    goto single;
  if (step == 3)
    goto copy_first;
  if (step == 4)
    goto copy_second;

  for (;;) {
    flags >>= 1;
    if (!(flags & 0x100)) {
      if (in >= end)
        goto done;
      flags = *in++ | 0xFF00;
      if (in == piece_end) {
        step = flags & 1 ? 2 : 3;
        goto next_piece;
      }
    }
    if (flags & 1) {
    single:
      if (in >= end)
        goto done;
      *out++ = *in++;
    } else {
      u32 second, back;
      s32 count;
      const u8* from;
    copy_first:
      if (in >= end)
        goto done;
      first = *in++;
      if (in == piece_end) {
        step = 4;
        goto next_piece;
      }
    copy_second:
      if (in >= end)
        goto done;
      second = *in++;
      count = (second & 0xF) + 3;
      back = (0xFEE + (u32)(out - base) - (first | (second & 0xF0) << 4)) & 0xFFF;
      if (back == 0)
        back = 0x1000;
      if ((u32)(out - base) < back) {
        /* starts in front of the file: zeros there */
        s32 at = (s32)(out - base) - (s32)back;
        do {
          *out++ = at < 0 ? 0 : base[at];
          at++;
        } while (--count);
      } else {
        from = out - back;
        do
          *out++ = *from++;
        while (--count);
      }
    }
    if (in == piece_end) {
      step = 1;
      goto next_piece;
    }
  }

done:
  l->state = 4;
  step = 0;
  goto keep;
next_piece:
  l->phase = 6;
keep:
  l->step = step;
  l->first = first;
  l->flags = flags;
  l->pos = pos + (s32)(in - start);
  l->taken += (s32)(in - start);
  l->written = (s32)(out - base);
  l->window = (0xFEE + l->written) & 0xFFF;
}

/* in place of fn_801C74D0 (fn_801C6C7C has set the loader up: taken = asked = 0x10, pos = 0, phase = 6, step = 1) */
UNPACK_CODE void unpack_wait(Loader* l) {
  while (l->step != 0) {
    if (l->taken < l->size && (l->pos & (PIECE - 1)) == 0) {
      s32 length = l->asked + PIECE < l->size ? PIECE : l->size - l->asked;
      length = (length + 31) & ~31;
      fn_8023AB88(l->file, l->piece, length, l->asked, 0, 2);
      while (fn_8023CD10(l->file) != 0) {
        fn_801DBF94(0);
        if (fn_801D168C() != -1)
          fn_801D150C();
      }
      l->asked += length;
    }
    unpack_piece(l);
  }
}
