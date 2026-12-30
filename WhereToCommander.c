/* Where To, Commander?  -  a launcher for Mass Effect Legendary Edition, by Carolina Jones with Claude (Anthropic).
   Unofficial fan project. Plain Win32 C: no runtime, no image or sound files; every pixel and note is made in code.

   The released .exe was built with clang and lld-link. MinGW-w64 should also work, but is untested:
     windres WhereToCommander.rc -O coff -o res.o
     gcc -O2 -mwindows WhereToCommander.c res.o -o WhereToCommander.exe -lgdi32 -lwinmm                        */
#define UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <math.h>

/* ---- name, credits, and the levels used when the ini doesn't say otherwise -------- */
#define APP_NAME "Where To, Commander?"
#define VERSION  "1.7"
enum { AMBIENCE = 50, EFFECTS = 75 };
static const int MIX[5] = { 60, 50, 130, 100, 10 };                       /* drone, rumble, pad, strings, wind */

/* ---- what each button runs ------------------------------------------------------- */
static const struct { const WCHAR *ini, *exe; const char *year, *title, *mark; float r, a; } GAME[4] = {
  { L"ME1", L"ME1\\Binaries\\Win64\\MassEffect1.exe",          "2183 CE", "MASS EFFECT", "1",  196, 4.05f },
  { L"ME2", L"ME2\\Binaries\\Win64\\MassEffect2.exe",          "2185 CE", "MASS EFFECT", "2",  128, 2.75f },
  { L"ME3", L"ME3\\Binaries\\Win64\\MassEffect3.exe",          "2186 CE", "MASS EFFECT", "3",  188, 1.30f },
  { L"LMP", L"LMP\\Binaries\\Win64\\MassEffectMultiplayer.exe", "2186 CE", "MULTIPLAYER", "MP", 205, 1.95f },   /* ME3Tweaks' multiplayer: only shown if it's there */
};                                                              /* r, a: place on the map */
#define SWITCHES L"-NoHomeDir -SeekFreeLoadingPCConsole -Subtitles 20 "  /* then the language, which each game spells its own way */

/* Codes for ME1, for ME2, and for ME3 and LMP: first with the language's own voices, then with English ones. */
static const struct { const char *name, *tag; const WCHAR *ini, *code[2][3]; } LANG[8] = {
  { "ENGLISH",  "EN", L"INT", { { L"INT",  L"INT", L"INT" }, { L"INT", L"INT", L"INT" } } },
  { "FRENCH",   "FR", L"FRA", { { L"FR",   L"FRA", L"FRA" }, { L"FE",  L"FRE", L"FRE" } } },
  { "GERMAN",   "DE", L"DEU", { { L"DE",   L"DEU", L"DEU" }, { L"GE",  L"DEE", L"DEE" } } },
  { "ITALIAN",  "IT", L"ITA", { { L"IT",   L"ITA", L"ITA" }, { L"IE",  L"ITE", L"ITE" } } },
  { "SPANISH",  "ES", L"ESN", { { L"ES",   L"ESN", L"ESN" }, { L"ES",  L"ESN", L"ESN" } } },   /* these four have few or no voices */
  { "POLISH",   "PL", L"POL", { { L"PLPC", L"POL", L"POL" }, { L"PL",  L"POE", L"POL" } } },   /* of their own */
  { "RUSSIAN",  "RU", L"RUS", { { L"RA",   L"RUS", L"RUS" }, { L"RU",  L"RUS", L"RUS" } } },
  { "JAPANESE", "JA", L"JPN", { { L"JA",   L"JPN", L"JPN" }, { L"JA",  L"JPN", L"JPN" } } },
};

/* ---- layout, in units of a 960 x 540 window -------------------------------------- */
enum { VW = 960, VH = 540, BX = 40, BY = 138, BW = 336,                        /* buttons   */
       GX0 = 376, GY0 = 60, GX1 = 960, GY1 = 452,                              /* galaxy    */
       CELL = 4, LW = VW / CELL, LH = VH / CELL, STARS = 11000,
       CLOSE = 10, ABOUT = 11, MUTE = 12, TONGUE = 13 };                       /* the small buttons, after the games in hit() */
static int games = 3, BH = 88, STEP = 104;                                     /* four shorter ones fit the same space */
static const float CX = 664, CY = 252, TILT = .46f, ROLL = -.20f, RMAX = 262;

typedef struct { float r, g, b; } RGBF;
static const RGBF HOLO = { 92, 190, 255 }, ICE = { 214, 238, 255 }, EMBER = { 255, 132, 48 }, RED = { 226, 42, 46 };

static HWND wnd;  static HANDLE proc;
static int W, H, sel, heard, down = -1, launched = -1, hidden, closeAfter, front, muted, about, panelWas, lang, english, over, wine, floating, alpha;
static float S = 1, lit[4], spin, topLit[4], aboutLit, bedGain;
static DWORD last, launchTime, launchWait, startTime, frontTime, fadeTime;
static DWORD *fb, *bg;                       /* frame, and the part of it that never moves */
static float *acc, *low, *tmp;               /* galaxy light: full size, and low-res glow  */
static unsigned char tone[2048];
static struct { float x, y, z, r, g, b; } star[STARS];
static WCHAR path[4][MAX_PATH], args[4][512], ini[MAX_PATH], line[1024], cwd[MAX_PATH];
static int found[4], own[4], lacks[4];       /* game there; has its own Args= line; hasn't the chosen language */
static unsigned char known[4][8][2];         /* language files looked for so far: 0 not yet, 1 there, 2 not */

/* ---- small helpers --------------------------------------------------------------- */
static unsigned seed = 2183;
static float rnd(void)   { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.f; }
static float gauss(void) { return (rnd() + rnd() + rnd() + rnd() - 2) * 1.73f; }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float mixf(float a, float b, float t) { return a + (b - a) * t; }
static RGBF mixc(RGBF a, RGBF b, float t) { RGBF c = { mixf(a.r,b.r,t), mixf(a.g,b.g,t), mixf(a.b,b.b,t) }; return c; }
static WCHAR *put(WCHAR *d, const WCHAR *end, const WCHAR *s) { while (*s && d < end - 1) *d++ = *s++; *d = 0; return d; }

/* ---- drawing: everything is a distance to a line, so it is sharp at any size ------ */
static void blend(int x, int y, RGBF c, float a) {
  if ((unsigned)x >= (unsigned)W || (unsigned)y >= (unsigned)H || a <= .002f) return;
  if (a > 1) a = 1;
  DWORD *p = fb + y * W + x, v = *p;
  int r = (v >> 16) & 255, g = (v >> 8) & 255, b = v & 255;
  r += (int)((c.r - r) * a); g += (int)((c.g - g) * a); b += (int)((c.b - b) * a);
  *p = (DWORD)(r << 16 | g << 8 | b);
}
static float segdist(float px, float py, const float *s) {
  float dx = s[2] - s[0], dy = s[3] - s[1], l = dx * dx + dy * dy;
  float t = l > 0 ? clampf(((px - s[0]) * dx + (py - s[1]) * dy) / l, 0, 1) : 0;
  dx = px - s[0] - t * dx; dy = py - s[1] - t * dy;
  return sqrtf(dx * dx + dy * dy);
}
/* n line segments drawn as one shape: hw = half width, glow = halo radius (both in units) */
static void strokes(const float *s, int n, float hw, RGBF c, float a, float glow) {
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, m;
  for (int i = 0; i < n * 4; i += 2) {
    if (s[i] < x0) x0 = s[i];  if (s[i] > x1) x1 = s[i];
    if (s[i+1] < y0) y0 = s[i+1];  if (s[i+1] > y1) y1 = s[i+1];
  }
  hw *= S; glow *= S; m = hw + glow + 1;
  for (int y = (int)(y0 - m); y <= (int)(y1 + m); y++)
    for (int x = (int)(x0 - m); x <= (int)(x1 + m); x++) {
      float d = 1e9f;
      for (int i = 0; i < n; i++) { float e = segdist(x + .5f, y + .5f, s + i * 4); if (e < d) d = e; }
      float k = clampf(hw + .5f - d, 0, 1);
      if (glow > 0 && d < hw + glow) { float g = 1 - (d - hw) / glow; if (g > 1) g = 1; g *= g * .28f; if (g > k) k = g; }
      blend(x, y, c, k * a);
    }
}
static void seg(float x0, float y0, float x1, float y1, float hw, RGBF c, float a, float glow) {
  float s[4] = { x0 * S, y0 * S, x1 * S, y1 * S };  strokes(s, 1, hw, c, a, glow);
}
/* box with its top-right and bottom-left corners cut */
static void panel(float x, float y, float w, float h, float cut, RGBF c, float a, float fade) {
  float x0 = x * S, y0 = y * S, x1 = (x + w) * S, y1 = (y + h) * S, k = cut * S;
  for (int j = (int)y0; j <= (int)y1; j++)
    for (int i = (int)x0; i <= (int)x1; i++) {
      float px = i + .5f, py = j + .5f, d = x0 - px, e;
      if ((e = px - x1) > d) d = e;  if ((e = y0 - py) > d) d = e;  if ((e = py - y1) > d) d = e;
      if ((e = ((px - x1) - (py - y0) + k) * .7071f) > d) d = e;
      if ((e = ((x0 - px) + (py - y1) + k) * .7071f) > d) d = e;
      float v = a * mixf(1, fade, (px - x0) / (x1 - x0));
      if (((int)(py / S) & 3) == 0) v *= .72f;                       /* faint scan lines */
      blend(i, j, c, v * clampf(.5f - d, 0, 1));
    }
}
static void outline(float x, float y, float w, float h, float k, float hw, RGBF c, float a, float glow) {
  float X = x + w, Y = y + h;
  seg(x, y, X - k, y, hw, c, a, glow);  seg(X - k, y, X, y + k, hw, c, a, glow);  seg(X, y + k, X, Y, hw, c, a, glow);
  seg(X, Y, x + k, Y, hw, c, a, glow);  seg(x + k, Y, x, Y - k, hw, c, a, glow);  seg(x, Y - k, x, y, hw, c, a, glow);
}

/* ---- lettering: pen strokes on a grid 12 units high, points written as hex x,y ---- */
static const char *const GLYPH[] = {
  "A0c 02 20 60 82 8c;07 87", "B06 66 84 82 60 00 0c 6c 8a 88 66", "C82 60 20 02 0a 2c 6c 8a", "D00 60 82 8a 6c 0c 00",
  "E80 00 0c 8c;06 66", "F80 00 0c;06 66", "G82 60 20 02 0a 2c 6c 8a 87 57", "H00 0c;80 8c;06 86", "I00 0c",
  "J80 8a 6c 2c 0a", "K00 0c;80 26 8c;06 26", "L00 0c 8c", "M0c 00 57 a0 ac", "N0c 00 8c 80", "O20 60 82 8a 6c 2c 0a 02 20",
  "P0c 00 60 82 85 67 07", "Q20 60 82 8a 6c 2c 0a 02 20;59 8c", "R0c 00 60 82 84 66 06;46 8c", "S82 60 20 02 04 26 66 88 8a 6c 2c 0a",
  "T00 80;40 4c", "U00 0a 2c 6c 8a 80", "V00 4c 80", "W00 2c 55 8c a0", "X00 8c;80 0c", "Y00 46 80;46 4c", "Z00 80 0c 8c",
  "020 60 82 8a 6c 2c 0a 02 20", "103 30 3c", "202 20 60 82 84 66 26 08 0c 8c", "302 20 60 82 84 66 36;66 88 8a 6c 2c 0a",
  "400 07 87;80 8c", "580 00 06 66 88 8a 6c 2c 0a", "682 60 20 02 0a 2c 6c 8a 88 66 06", "700 80 82 4c",
  "820 60 82 84 66 26 04 02 20;26 08 0a 2c 6c 8a 88 66", "986 26 04 02 20 60 82 8a 6c 2c 0a",
  "-17 77", "_0c 8c", "=14 74;18 78", ".0b 0c", ",1b 0e", ":03 04;09 0a", "/0c 60", "\\00 6c", "?02 20 60 82 84 66 46 48;4b 4c",
  "'00 03", "(30 03 09 3c", ")00 33 39 0c", "+46 4a;28 68", "!00 08;0b 0c", 0 };
static int hexv(char c) { return c <= '9' ? c - '0' : c - 'a' + 10; }
static int glyph(char ch, float *s, float x, float y, float u, float *wide) {   /* -> segment count */
  int n = 0, m = 0;
  if (ch >= 'a' && ch <= 'z') ch -= 32;
  *wide = ch == ' ' ? 5 : 0;
  for (const char *const *g = GLYPH; *g; g++) if (**g == ch) {
    float px = 0, py = 0; int pen = 0;
    for (const char *p = *g + 1; *p; ) {
      if (*p == ';') { pen = 0; p++; continue; }
      if (*p == ' ') { p++; continue; }
      int gx = hexv(p[0]), gy = hexv(p[1]); p += 2;
      float qx = (x + gx * u) * S, qy = (y + gy * u) * S;
      if (gx > m) m = gx;
      if (pen && n < 16) { s[n*4] = px; s[n*4+1] = py; s[n*4+2] = qx; s[n*4+3] = qy; n++; }
      px = qx; py = qy; pen = 1;
    }
    *wide = (float)m;  break;
  }
  return n;
}
/* y = top of capitals, cap = their height; right != 0 aligns to x from the left. Returns width. */
static float text(const char *t, float x, float y, float cap, float gap, float hw, RGBF c, float a, float glow, int right) {
  float s[64], w, u = cap / 12, tot = 0;
  for (const char *p = t; *p; p++) { glyph(*p, s, 0, 0, u, &w); tot += (w + gap) * u; }
  tot -= gap * u;
  if (right) x -= tot;
  if (a > 0) for (const char *p = t; *p; p++) {
    int n = glyph(*p, s, x, y, u, &w);
    if (n) strokes(s, n, hw, c, a, glow);
    x += (w + gap) * u;
  }
  return tot;
}

/* ---- the map --------------------------------------------------------------------- */
static void project(float x, float y, float z, float *X, float *Y) {     /* disc -> window */
  static float c, s; if (c == 0) { c = cosf(ROLL); s = sinf(ROLL); }
  y = y * TILT - z;
  *X = CX + x * c - y * s;  *Y = CY + x * s + y * c;
}
static float hash(int x, int y) { unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return ((h ^ (h >> 16)) & 0xffffff) / 16777216.f; }
static float noise(float x, float y) {
  int i = (int)x, j = (int)y; float u = x - i, v = y - j; u *= u * (3 - 2 * u); v *= v * (3 - 2 * v);
  return mixf(mixf(hash(i, j), hash(i+1, j), u), mixf(hash(i, j+1), hash(i+1, j+1), u), v);
}
static float cloud(float x, float y) { float v = 0, a = .5f; for (int k = 0; k < 5; k++) { v += a * noise(x, y); x = x * 2.03f + 17; y = y * 2.03f + 31; a *= .5f; } return v; }
static float sample(const float *p, float x, float y) {                  /* smooth lookup in a LW x LH x 3 map */
  int i = (int)x, j = (int)y; if (i > LW - 2) i = LW - 2;  if (j > LH - 2) j = LH - 2;
  float u = x - i, v = y - j; p += (j * LW + i) * 3;
  return mixf(mixf(p[0], p[3], u), mixf(p[LW*3], p[LW*3+3], u), v);
}
static void node(int i, float *x, float *y) { project(GAME[i].r * cosf(GAME[i].a), GAME[i].r * sinf(GAME[i].a), 0, x, y); }

static void makeStars(void) {
  for (int i = 0; i < 2048; i++) tone[i] = (unsigned char)(255 * (1 - expf(-i / 256.f)));
  for (int i = 0; i < STARS; i++) {
    float r, a, z, k, warm; RGBF c;
    if (i < STARS / 5) {                                                 /* the bulge */
      r = fabsf(gauss()) * 34;  a = rnd() * 6.2832f;  z = gauss() * 12 * expf(-r / 46);  warm = 1;  k = .10f + rnd() * .16f;
    } else {                                                             /* two strong arms, two weak */
      int arm = rnd() < .70f ? (rnd() < .5f ? 0 : 2) : (rnd() < .5f ? 1 : 3);
      float t = powf(rnd(), .72f);
      r = 24 + t * (RMAX - 24);
      a = arm * 1.5708f + logf(r / 24) * 2.05f + gauss() * (.17f + .16f * rnd());
      r += gauss() * 9;  z = gauss() * 3.4f;  warm = clampf(1 - t * 2.6f, 0, 1);
      k = (.12f + .55f * rnd() * rnd()) * mixf(1, .55f, t);
    }
    c = mixc(mixc(ICE, HOLO, rnd()), (RGBF){ 255, 196, 140 }, warm);
    if (warm < .4f && rnd() < .055f) { c = mixc(EMBER, RED, rnd()); k *= 2.1f; }   /* star-forming knots */
    star[i].x = r * cosf(a);  star[i].y = r * sinf(a);  star[i].z = z;
    star[i].r = c.r / 255 * k;  star[i].g = c.g / 255 * k;  star[i].b = c.b / 255 * k;
  }
}
static void makeBackground(void) {
  for (int j = 0; j < LH; j++) for (int i = 0; i < LW; i++) {            /* nebula: cold on the left, hot on the right */
    float x = i / (float)LH, y = j / (float)LH, *p = low + (j * LW + i) * 3;
    float n = cloud(x * 2.3f + 3, y * 2.3f + 7), m = cloud(x * 3.1f + 40 + n * 1.6f, y * 3.1f + 11 + n);
    float d = clampf(m * 2.6f - .85f, 0, 1), side = clampf((x - .55f - y * .35f + (n - .5f) * .9f) * 1.15f, 0, 1);
    RGBF c = mixc((RGBF){ 18, 74, 128 }, (RGBF){ 120, 22, 30 }, side);
    float edge = .35f + .65f * clampf(fabsf(x - .9f) * .9f + fabsf(y - .5f) * .7f, 0, 1);
    d *= d * edge;
    p[0] = 4 + c.r * d;  p[1] = 7 + c.g * d;  p[2] = 14 + c.b * d;
  }
  for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
    float u = x / S / CELL, v = y / S / CELL, q = rnd();                 /* q: dither, so gradients don't band */
    int r = (int)(sample(low, u, v) + q), g = (int)(sample(low + 1, u, v) + q), b = (int)(sample(low + 2, u, v) + q);
    fb[y * W + x] = (DWORD)(r << 16 | g << 8 | b);
  }
  for (int i = 0; i < 420; i++) {                                        /* distant stars */
    float x = rnd() * VW, y = rnd() * VH, k = rnd(); k *= k * k;
    if (x > 815 && y > 20 && y < 58) continue;                            /* not among the small buttons */
    seg(x, y, x, y, .28f + k * .5f, mixc(HOLO, ICE, rnd()), .22f + k * .7f, k > .55f ? 5 : 0);
  }
  static const float ring[4] = { 70, 136, 202, RMAX + 14 };              /* range rings and bearings */
  for (int k = 0; k < 4; k++) for (int i = 0; i < 180; i++) {
    float a = i * .0349066f, b = a + .0349066f, x, y, X, Y, on = k == 3 ? ((i / 15) % 3 ? .34f : .75f) : .20f;
    project(ring[k] * cosf(a), ring[k] * sinf(a), 0, &x, &y);  project(ring[k] * cosf(b), ring[k] * sinf(b), 0, &X, &Y);
    seg(x, y, X, Y, .45f, HOLO, on, 0);
    if (k == 3 && i % 5 == 0) { float o = i % 15 ? 5 : 11; project((ring[k] + o) * cosf(a), (ring[k] + o) * sinf(a), 0, &X, &Y); seg(x, y, X, Y, .45f, HOLO, .5f, 0); }
    if (k == 3 && i % 15 == 0) { project(70 * cosf(a), 70 * sinf(a), 0, &X, &Y); seg(x, y, X, Y, .4f, HOLO, .10f, 0); }
  }
  memcpy(bg, fb, (size_t)W * H * 4);
}
static void blur(float *p, int n, int step, int count, int next) {       /* box blur, radius 2 cells */
  for (int c = 0; c < count; c++, p += next) for (int k = 0; k < 3; k++) {
    float *q = p + k, sum = 0;
    for (int i = 0; i < n; i++) tmp[i] = q[i * step];
    for (int i = -2; i < n; i++) { if (i + 2 < n) sum += tmp[i + 2]; if (i - 3 >= 0) sum -= tmp[i - 3]; if (i >= 0) q[i * step] = sum * .2f; }
  }
}
static void galaxy(float zoom, float fade, float nx, float ny) {
  int x0 = (int)(GX0 * S), x1 = (int)(GX1 * S), y0 = (int)(GY0 * S), y1 = (int)(GY1 * S), w = x1 - x0, h = y1 - y0;
  int R = (int)ceilf(S);  float co = cosf(spin), si = sinf(spin), rad = S < 1 ? 1 : S;
  memset(acc, 0, (size_t)w * h * 12);  memset(low, 0, LW * LH * 12);
  for (int i = 0; i < STARS; i++) {
    float X, Y, r = star[i].r * fade, g = star[i].g * fade, b = star[i].b * fade;
    project(star[i].x * co - star[i].y * si, star[i].x * si + star[i].y * co, star[i].z, &X, &Y);
    if (zoom > 1) { X = nx + (X - nx) * zoom; Y = ny + (Y - ny) * zoom; }
    if (X < GX0 + 1 || X > GX1 - 1 || Y < GY0 + 1 || Y > GY1 - 1) continue;
    float edge = clampf((X - GX0) / 60, 0, 1) * clampf((Y - GY0) / 40, 0, 1) * clampf((GY1 - Y) / 40, 0, 1);  r *= edge; g *= edge; b *= edge;
    float *q = low + ((int)(Y / CELL) * LW + (int)(X / CELL)) * 3;  q[0] += r; q[1] += g; q[2] += b;
    X = X * S - x0 - .5f;  Y = Y * S - y0 - .5f;
    for (int v = (int)Y - R + 1; v <= (int)Y + R; v++) for (int u = (int)X - R + 1; u <= (int)X + R; u++) {
      float k = (1 - fabsf(u - X) / rad) * (1 - fabsf(v - Y) / rad);
      if (k <= 0 || fabsf(u - X) >= rad || (unsigned)u >= (unsigned)w || (unsigned)v >= (unsigned)h) continue;
      float *p = acc + (v * w + u) * 3;  k *= 1.5f;  p[0] += r * k; p[1] += g * k; p[2] += b * k;
    }
  }
  for (int k = 0; k < 2; k++) { blur(low, LW, 3, LH, LW * 3); blur(low, LH, LW * 3, LW, 3); }
  for (int y = 0; y < h; y++) {
    DWORD *d = fb + (y + y0) * W + x0;  float *p = acc + y * w * 3, *row = tmp;
    float inv = 1 / (S * CELL), u = x0 * inv - .5f, v = (y + y0) * inv - .5f;  int j = (int)v;
    const float *a = low + j * LW * 3, *b = j < LH - 1 ? a + LW * 3 : a;
    for (int i = 0; i < LW * 3; i++) row[i] = mixf(a[i], b[i], v - j) * .62f;
    for (int x = 0; x < w; x++, d++, p += 3, u += inv) {
      int o[3], i = (int)u;  float f = u - i;  if (i > LW - 2) { i = LW - 2; f = 1; }
      const float *q = row + i * 3;
      for (int k = 0; k < 3; k++) { int t = (int)((p[k] + q[k] + (q[k+3] - q[k]) * f) * 256); o[k] = tone[t > 2047 ? 2047 : t]; }
      if (!(o[0] | o[1] | o[2])) continue;
      int r = (*d >> 16) & 255, g = (*d >> 8) & 255, b = *d & 255;                          /* screen blend */
      *d = (DWORD)((r + o[0] * (255 - r) / 255) << 16 | (g + o[1] * (255 - g) / 255) << 8 | (b + o[2] * (255 - b) / 255));
    }
  }
}

/* ---- the three small buttons, and the About panel -------------------------------- */
static void topButtons(void) {
  text(LANG[lang].tag, 814.5f, 33.5f, 11, 3, .8f, mixc(HOLO, EMBER, topLit[3]), .95f, 4 * topLit[3], 1);   /* same gap as the others */
  RGBF c = mixc(HOLO, EMBER, topLit[2]);  float g = 4 * topLit[2], a = muted ? .5f : .95f;
  static const float SPK[7][2] = { { 840, 36 }, { 843.5f, 36 }, { 848.5f, 31.5f }, { 848.5f, 46.5f }, { 843.5f, 42 }, { 840, 42 }, { 840, 36 } };
  for (int i = 0; i < 6; i++) seg(SPK[i][0], SPK[i][1], SPK[i+1][0], SPK[i+1][1], .8f, c, a, g);
  if (muted) { RGBF x = { 255, 92, 88 };  seg(852.5f, 36, 858.5f, 42, .9f, x, 1, g);  seg(858.5f, 36, 852.5f, 42, .9f, x, 1, g); }
  else for (int i = 0; i < 2; i++) {                                      /* sound waves */
    float x = 852.f + 3.5f * i, h = 2.6f + 2.6f * i;
    seg(x, 39 - h, x + 1.6f, 39, .8f, c, a, g);  seg(x + 1.6f, 39, x, 39 + h, .8f, c, a, g);
  }
  c = mixc(HOLO, EMBER, topLit[1]);  g = 4 * topLit[1];                   /* i */
  seg(884, 32.4f, 884, 32.8f, 1.2f, c, .95f, g);  seg(881.5f, 37, 884, 37, .8f, c, .95f, g);
  seg(884, 37, 884, 45.5f, .8f, c, .95f, g);  seg(881, 45.5f, 887, 45.5f, .8f, c, .95f, g);
  c = mixc(HOLO, EMBER, topLit[0]);  g = 4 * topLit[0];                   /* x */
  seg(914.5f, 33.5f, 925.5f, 44.5f, .8f, c, .95f, g);  seg(925.5f, 33.5f, 914.5f, 44.5f, .8f, c, .95f, g);
}
enum { PX = 190, PY = 100, PW = 580, PH = 340 };                          /* both panels */
static void panelBack(float k) {
  const float X = PX, Y = PY, B = PW, D = PH;
  for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) blend(x, y, (RGBF){ 2, 5, 10 }, .62f * k);
  panel(X, Y, B, D, 24, (RGBF){ 5, 13, 24 }, .92f * k, 1);  panel(X, Y, B, D, 24, (RGBF){ 22, 70, 112 }, .42f * k, .3f);
  outline(X, Y, B, D, 24, .7f, HOLO, .9f * k, 7);
  seg(X + 1.5f, Y + 14, X + 1.5f, Y + D - 40, 1.5f, EMBER, k, 0);
}
static void aboutPanel(float k) {
  const float Y = PY, L = PX + 40, R = PX + PW - 40;  float cap = 36, w;
  panelBack(k);
  w = text(APP_NAME, 0, 0, cap, 5, 0, ICE, 0, 0, 0);  if (w > R - L) cap *= (R - L) / w;
  text(APP_NAME, L, Y + 66 - cap, cap, 5, 1.5f, ICE, k, 10, 0);
  text("VERSION " VERSION, R, Y + 273, 14, 4.6f, .9f, EMBER, k, 0, 1);
  text("LAUNCHER FOR MASS EFFECT LEGENDARY EDITION", L, Y + 88, 11, 4.4f, .7f, HOLO, k, 0, 0);
  seg(L, Y + 116, R, Y + 116, .5f, HOLO, .5f * k, 0);
  text("CONCEPT, DIRECTION AND SOUND MIX", L, Y + 136, 11, 4.4f, .7f, HOLO, k, 0, 0);
  text("CAROLINA JONES", L, Y + 156, 19, 4.6f, 1.1f, ICE, k, 0, 0);
  text("CODE, GRAPHICS AND SOUND", L, Y + 196, 11, 4.4f, .7f, HOLO, k, 0, 0);
  text("CLAUDE, BY ANTHROPIC", L, Y + 216, 19, 4.6f, 1.1f, ICE, k, 0, 0);
  seg(L, Y + 258, R, Y + 258, .5f, HOLO, .5f * k, 0);
  text("UNOFFICIAL FAN PROJECT", L, Y + 276, 11, 4.4f, .7f, HOLO, k, 0, 0);
  text("NOT MADE OR ENDORSED BY EA OR BIOWARE", L, Y + 296, 11, 4.4f, .7f, HOLO, k, 0, 0);
}

static int has(int l) {                                                  /* does any game have it? Yes, until we know otherwise */
  for (int g = 0; g < 4; g++) if (found[g] && (known[g][l][0] != 2 || (!g && known[0][l][1] != 2))) return 1;
  return !l;
}
static int langAt(float x, float y) {                                    /* 0-7 a language, 8 the voices switch, or -1 */
  int c = (int)((x - (PX + 40)) / 258), n = (int)((y - (PY + 98)) / 36);
  if (x < PX + 40 || x >= PX + PW - 40) return -1;
  if (y >= PY + 98 && y < PY + 98 + 4 * 36) return c * 4 + n;
  return y >= PY + 262 && y < PY + 292 ? 8 : -1;
}
static int voicesDiffer(void) {                                          /* does the switch change anything for this language? */
  for (int g = 0; g < 3; g++) if (LANG[lang].code[0][g] != LANG[lang].code[1][g] && (found[g] || (g == 2 && found[3]))) return 1;
  return 0;
}
static void langPanel(float k) {
  const float Y = PY, L = PX + 40, R = PX + PW - 40;  int on = english || !voicesDiffer(), can = voicesDiffer();
  panelBack(k);
  text("LANGUAGE", L, Y + 32, 24, 5, 1.3f, ICE, k, 8, 0);
  text("FOR ALL THE GAMES", R, Y + 45, 11, 4.4f, .7f, HOLO, k, 0, 1);
  seg(L, Y + 78, R, Y + 78, .5f, HOLO, .5f * k, 0);
  for (int i = 0; i < 8; i++) {
    float x = L + (i / 4) * 258, y = Y + 98 + (i % 4) * 36, a = (has(i) ? 1 : .4f) * k;  RGBF c = i == lang ? EMBER : HOLO;
    if (i == lang) { panel(x, y, 242, 30, 9, (RGBF){ 150, 62, 18 }, .5f * k, .35f);  outline(x, y, 242, 30, 9, .6f, EMBER, .95f * k, 5); }
    else if (i == over && has(i)) outline(x, y, 242, 30, 9, .5f, HOLO, .7f * k, 0);
    text(LANG[i].name, x + 14, y + 8.5f, 13, 4.6f, .9f, i == lang ? ICE : mixc(HOLO, ICE, has(i) ? .6f : 0), a, 0, 0);
    text(has(i) ? LANG[i].tag : "NOT INSTALLED", x + 228, y + (has(i) ? 9.5f : 11), has(i) ? 11 : 8, 4.4f, .6f, c, a, 0, 1);
  }
  seg(L, Y + 250, R, Y + 250, .5f, HOLO, .5f * k, 0);
  { float a = (can ? 1 : .4f) * k, y = Y + 270;  RGBF c = can && over == 8 ? EMBER : HOLO;
    outline(L + 1, y, 14, 14, 0, .6f, c, a, 0);
    if (on) { seg(L + 4, y + 7, L + 7, y + 10.5f, 1.1f, EMBER, a, 3);  seg(L + 7, y + 10.5f, L + 12, y + 3.5f, 1.1f, EMBER, a, 3); }
    text("ENGLISH VOICES", L + 28, y + .5f, 13, 4.6f, .9f, mixc(HOLO, ICE, .6f), a, 0, 0);
    if (can) y += 3, text("SUBTITLES AND MENUS IN", R - 9 - text(LANG[lang].name, R, y, 8, 4.4f, .55f, HOLO, a, 0, 1), y, 8, 4.4f, .55f, HOLO, a, 0, 1);
    else text("THE ONLY VOICES THERE ARE", R, y + 3, 8, 4.4f, .55f, HOLO, a, 0, 1); }
  text("CLICK ANYWHERE ELSE TO CLOSE", L, Y + 308, 8, 4.4f, .55f, HOLO, .75f * k, 0, 0);
  { char a[48] = "ENGLISH FOR ";  int n = 12;                            /* the games that don't have it */
    for (int g = 0; g < 4; g++) if (lacks[g]) { if (n > 12) a[n++] = ' ';  for (int j = 0; j < 3; j++) a[n++] = (char)GAME[g].ini[j]; }
    a[n] = 0;  if (n > 12) text(a, R, Y + 308, 8, 4.4f, .55f, EMBER, k, 0, 1); }
}

/* ---- one frame ------------------------------------------------------------------- */
static void render(void) {
  float nx, ny, t = launched < 0 ? 0 : clampf((last - launchTime) / 1400.f, 0, 1);
  int cur = launched < 0 ? sel : launched;
  memcpy(fb, bg, (size_t)W * H * 4);
  node(cur, &nx, &ny);
  galaxy(1 + t * t * t * 9, 1 - t * t * .8f, nx, ny);

  for (int i = 0; i < games; i++) {                                      /* destinations on the map */
    float x, y, k = lit[i], q = 7 + 5 * k;  RGBF c = mixc(HOLO, EMBER, k);
    node(i, &x, &y);
    seg(x, y - 3, x + 3, y, .7f, c, .95f, 3);  seg(x + 3, y, x, y + 3, .7f, c, .95f, 3);
    seg(x, y + 3, x - 3, y, .7f, c, .95f, 3);  seg(x - 3, y, x, y - 3, .7f, c, .95f, 3);
    for (int m = 0; m < 4; m++) {                                        /* target brackets */
      float a = m & 1 ? 1.f : -1.f, b = m & 2 ? 1.f : -1.f, e = 4 + 1 * k;
      seg(x + a * q, y + b * q, x + a * (q - e), y + b * q, .6f, c, .45f + .55f * k, 0);
      seg(x + a * q, y + b * q, x + a * q, y + b * (q - e), .6f, c, .45f + .55f * k, 0);
    }
    if (k > .02f) {                                                      /* line from its button */
      float by = BY + i * STEP + BH / 2.f, dy = y - by, ax = BX + BW + 6.f, ex = x - 18 * k, dir = dy < 0 ? -1.f : 1.f;
      float yy = y + (fabsf(dy) < 18 ? 0 : -dir * 14), bx = ex - fabsf(yy - by);
      if (bx < ax + 12) bx = ax + 12;
      seg(ax, by, mixf(ax, bx, k), by, .6f, EMBER, .85f * k, 4);
      if (k > .5f) { float m = k * 2 - 1; seg(bx, by, mixf(bx, ex, m), mixf(by, yy, m), .6f, EMBER, .85f * k, 4); }
    }
  }

  text("LEGENDARY EDITION", BX + 14, 46, 8, 5, .55f, HOLO, .95f, 0, 0);
  seg(BX + 1, 46, BX + 1, 54, 1.5f, RED, 1, 0);
  text("WHERE TO, COMMANDER?", BX, 72, 17, 4.6f, .95f, ICE, 1, 7, 0);

  for (int i = 0; i < games; i++) {
    float y = (float)(BY + i * STEP), k = lit[i], dim = found[i] ? 1 : .45f, top = (BH - 38) / 2.f, cap = games > 3 ? 36 : 46;
    int press = down == i || launched == i;  RGBF c = mixc(HOLO, EMBER, k);
    panel(BX, y, BW, BH, 16, mixc((RGBF){ 22, 70, 112 }, press ? (RGBF){ 214, 96, 30 } : (RGBF){ 146, 60, 22 }, k), .55f + .2f * k, .35f);
    outline(BX, y, BW, BH, 16, .5f + .3f * k, c, .55f + .45f * k, 7 * k);
    seg(BX + 1.5f, y + 10, BX + 1.5f, y + BH - 26, 1.5f, c, .5f + .5f * k, 0);
    text(GAME[i].title, BX + 24, y + top, 17, 4.4f, .5f + .55f, mixc(ICE, (RGBF){ 255, 255, 255 }, k), dim, 0, 0);
    text(launched == i ? "LAUNCHING" : found[i] ? GAME[i].year : "NOT FOUND", BX + 24, y + top + 29, 9, 5, .6f, found[i] ? c : mixc((RGBF){ 255, 92, 88 }, ICE, k), 1, 0, 0);
    float edge = BX + BW - 24;                                           /* centre 1 over 2 and 3; MP keeps to the right edge */
    if (i < 3) edge -= (text("2", 0, 0, cap, 0, 0, c, 0, 0, 0) - text(GAME[i].mark, 0, 0, cap, 0, 0, c, 0, 0, 0)) / 2;
    text(GAME[i].mark, edge, y + (BH - cap) / 2, cap, i > 2 ? 6 : 0, 2.4f, mixc(HOLO, (RGBF){ 255, 255, 255 }, k), (.55f + .45f * k) * dim, 9 * k, 1);
  }

  if (!(found[0] | found[1] | found[2] | found[3])) {
    text("NO GAMES FOUND", 924, 458, 9, 5, .6f, (RGBF){ 255, 92, 88 }, 1, 0, 1);
    text("PUT THIS IN THE FOLDER THAT HOLDS ME1, ME2 AND ME3", 924, 476, 7.5f, 4.6f, .5f, HOLO, .9f, 0, 1);
  } else {                                                               /* what the selected button will run */
    char a[96]; float y = 458;  const WCHAR *p = path[cur], *b = p;
    for (; *p; p++) if (*p == '\\') b = p + 1;
    int n = 0; while (*b && n < 95) a[n++] = (char)(*b < 127 ? *b : '?'), b++;  a[n] = 0;
    text(a, 924, y, 9, 5, .6f, found[cur] ? EMBER : (RGBF){ 255, 92, 88 }, 1, 0, 1);  y += 18;
    p = args[cur];                                                       /* then its switches, wrapped */
    while (*p && y < 520) {
      float used = 0;  char row[96];  n = 0;
      while (*p) {
        const WCHAR *e = p + 1; int m = n;
        while (*e && !(*e == '-' && e[-1] == ' ')) e++;
        for (const WCHAR *q = p; q < e && m < 95; q++) row[m++] = (char)(*q < 127 ? *q : '?');
        row[m] = 0;  used = text(row, 0, 0, 7.5f, 4.6f, 0, HOLO, 0, 0, 0);
        if (n && used > 400) break;
        n = m;  p = e;
      }
      row[n] = 0;  while (n && row[n-1] == ' ') row[--n] = 0;
      text(row, 924, y, 7.5f, 4.6f, .5f, HOLO, .9f, 0, 1);  y += 15;
    }
  }
  text(games > 3 ? "1-4 OR ENTER TO LAUNCH" : "1-3 OR ENTER TO LAUNCH", BX, 484, 7.5f, 4.6f, .5f, HOLO, .75f, 0, 0);
  text("ESC TO QUIT", BX, 499, 7.5f, 4.6f, .5f, HOLO, .75f, 0, 0);

  topButtons();
  if (aboutLit > .01f) { if (panelWas == 2) langPanel(aboutLit); else aboutPanel(aboutLit); }
}

/* ---- sound: synthesised here, nothing recorded or sampled ------------------------- */
enum { RATE = 44100, CHUNK = RATE / 10, QUEUE = 5, MOVE = 0, SELECT = 1 };
static HWAVEOUT bed, voice[2];               /* the background, and two players that take turns for button sounds */
static WAVEHDR bedHdr[QUEUE], voiceHdr[2];
static short bedPcm[QUEUE][CHUNK * 2], *fx[2];
static int bedVol, fxVol, bedNext, voiceNext, soundOn, away;             /* away: how many ticks another app has been in front */
static HANDLE feeder;  static volatile int feeding;
static const int FXLEN[2] = { RATE * 9 / 10, RATE * 48 / 10 };

static float osc(float *ph, float f) { *ph += f / RATE;  if (*ph >= 1) *ph -= 1;  return sinf(*ph * 6.2831853f); }
static float saw(float *ph, float f) {                                   /* with its corner rounded off, so it doesn't alias */
  float d = f / RATE, p = *ph + d, v;  if (p >= 1) p -= 1;  *ph = p;  v = 2 * p - 1;
  if (p < d) { p /= d;  v -= 2 * p - p * p - 1; } else if (p > 1 - d) { p = (p - 1) / d;  v -= p * p + 2 * p + 1; }
  return v;
}
static float band(float *st, float in, float f, float q) { st[0] += f * st[1];  st[1] += f * (in - st[0] - q * st[1]);  return st[1]; }
static float low_(float *st, float in, float hz, float q) { band(st, in, 6.2831853f * hz / RATE, q);  return st[0]; }
static float hitEnv(float t, float attack, float decay) { return t < 0 ? 0 : (t < attack ? t / attack : 1) * expf(-t / decay); }
static float ease(float t, float a, float b) { t = clampf((t - a) / (b - a), 0, 1);  return t * t * (3 - 2 * t); }
static short pcm(float x) { x = clampf(x, -1.5f, 1.5f);  return (short)((x - x * x * x * .148148f) * 32000); }

/* Reverb: eight echoes feeding each other, their lengths swaying slightly so the tail shimmers instead of ringing. */
typedef struct { float line[8][4096], lp[8], keep[8], ap[2][3][1024], sway[2], damp; unsigned n; } ROOM;
static const int ECHO[8] = { 1433, 1601, 1867, 2053, 2251, 2399, 2617, 2797 };
static void roomInit(ROOM *r, float seconds, float damp) {
  memset(r, 0, sizeof *r);  r->damp = damp;  r->sway[1] = .25f;
  for (int k = 0; k < 8; k++) r->keep[k] = expf(-6.9078f * ECHO[k] / (seconds * RATE));
}
static void room(ROOM *r, float a, float b, float *out) {
  static const int P[2][3] = { { 149, 331, 577 }, { 163, 307, 613 } };
  float in[2] = { a, b }, d[8], sum = 0, m[4];  unsigned n = r->n++;
  for (int ch = 0; ch < 2; ch++) for (int k = 0; k < 3; k++) {           /* smear the input first */
    float *z = r->ap[ch][k], y = z[(n - (unsigned)P[ch][k]) & 1023] - .6f * in[ch];  z[n & 1023] = in[ch] + .6f * y;  in[ch] = y;
  }
  m[0] = osc(&r->sway[0], .31f) * 7;  m[1] = osc(&r->sway[1], .23f) * 7;  m[2] = -m[0];  m[3] = -m[1];
  for (int k = 0; k < 8; k++) {
    float at = ECHO[k] + 8 + m[k & 3];  unsigned i = (unsigned)at;  float f = at - i;
    float x = r->line[k][(n - i) & 4095] * (1 - f) + r->line[k][(n - i - 1) & 4095] * f;
    r->lp[k] += (x - r->lp[k]) * r->damp;  sum += d[k] = r->lp[k] * r->keep[k];
  }
  for (int k = 0; k < 8; k++) r->line[k][n & 4095] = in[k & 1] + d[k] - sum * .25f;
  out[0] = (d[0] - d[2] + d[4] - d[6]) * .35f + in[0] * .22f;  out[1] = (d[1] - d[3] + d[5] - d[7]) * .35f + in[1] * .22f;
}

typedef struct { float comb[2][4][2048], ap[2][2][1024], lp[2][4]; unsigned n; } HALL;
static void hall(HALL *r, float a, float b, float *out) {                /* the background's own reverb: even on long notes */
  static const int C[4] = { 1557, 1693, 1811, 1949 }, P[2] = { 571, 353 };
  for (int ch = 0; ch < 2; ch++) {
    float x = ch ? b : a, sum = 0;
    for (int k = 0; k < 4; k++) {
      float *d = &r->comb[ch][k][r->n % (unsigned)(C[k] + ch * 31)], *l = &r->lp[ch][k];
      *l += (*d - *l) * .62f;  sum += *d;  *d = x + *l * .88f;
    }
    for (int k = 0; k < 2; k++) { float *d = &r->ap[ch][k][r->n % (unsigned)(P[k] + ch * 17)], y = *d - .5f * sum;  *d = sum + .5f * y;  sum = y; }
    out[ch] = sum * .25f;
  }
  r->n++;
}

/* The background never loops. Five layers, each with its own level under [Mix] in the ini, read again every second so
   the balance can be set by ear while it plays. */
enum { DRONE, RUMBLE, PAD, STRINGS, WIND, LAYERS };
static void bedFill(short *out) {
  static const WCHAR *const NAME[LAYERS] = { L"Drone", L"Rumble", L"Pad", L"Strings", L"Wind" };
  static const float LOW[4][3] = { { 36.71f, .05f, .059f }, { 73.42f, .13f, .043f }, { 110, .08f, .071f }, { 146.83f, .05f, .037f } };
  static const float NOTE[9] = { 146.83f, 174.61f, 220, 261.63f, 293.66f, 329.63f, 440, 523.25f, 659.26f };
  static const float HIGH[4] = { 1174.66f, 1318.51f, 1760, 2093 };
  static HALL space;  static int wait;
  static float set[LAYERS], lev[LAYERS], vol, volSet, ph[4][2], air[2][2], deep[2][4], sweep, swell1, swell2, open, gT = 3, gF, gPh, gPan, gAge = 9;
  static struct { float t, len, f, amp, pan, ph, s[3], l[2], r[2]; } v[5];
  float target = away < 12 && launched < 0 && !muted ? 1.f : 0.f;        /* not at once: a click can take the focus away for a moment */
  if (target == 0 && bedGain == 0) { memset(out, 0, CHUNK * 4);  wait = 0;  return; }
  if (--wait < 0) {
    wait = 9;  volSet = clampf(GetPrivateProfileIntW(L"Launcher", L"Ambience", AMBIENCE, ini) * .01f, 0, 3);
    for (int k = 0; k < LAYERS; k++) set[k] = clampf(GetPrivateProfileIntW(L"Mix", NAME[k], MIX[k], ini) * .01f, 0, 4);
    if (bedGain == 0) { vol = volSet;  memcpy(lev, set, sizeof lev); }
  }
  for (int i = 0; i < CHUNK; i++) {
    const float dt = 1.f / RATE;  float L = 0, R = 0, l = 0, r = 0, w[2], n[3];             /* L, R dry;  l, r into the reverb */
    for (int k = 0; k < LAYERS; k++) lev[k] += (set[k] - lev[k]) * dt * 5;
    vol += (volSet - vol) * dt * 5;
    if ((sweep  += dt / 19) >= 1) sweep  -= 1;   if ((swell1 += dt / 13) >= 1) swell1 -= 1;
    if ((swell2 += dt / 29) >= 1) swell2 -= 1;   if ((open   += dt / 47) >= 1) open   -= 1;

    for (int k = 0; k < 4; k++) {                                        /* drone: near-equal pairs, so it drifts by itself */
      float a = osc(&ph[k][0], LOW[k][0]), b = osc(&ph[k][1], LOW[k][0] + LOW[k][2]);
      L += (a + .5f * b) * LOW[k][1] * lev[DRONE];  R += (b + .5f * a) * LOW[k][1] * lev[DRONE];
    }

    for (int k = 0; k < 3; k++) n[k] = rnd() - .5f;                      /* noise: one shared, one for each side */
    { float tide = 8 * swell1 * (1 - swell1) - 1, roll = 8 * swell2 * (1 - swell2) - 1;                 /* -1 .. 1, slow */
      float f = 6.2831853f * (168 + 22 * roll) / RATE, g = (1 + .28f * tide + .16f * roll) * lev[RUMBLE] * 2.2f;
      for (int ch = 0; ch < 2; ch++) {                                   /* rumble: noise in a hump around 170 Hz */
        float x = band(deep[ch] + 2, band(deep[ch], n[0] * .7f + n[1 + ch] * .7f, f, .7f), f, .7f) * g;
        if (ch) { R += x;  r += x * .25f; } else { L += x;  l += x * .25f; }
      } }

    float bright = 4 * open * (1 - open);
    for (int k = 0; k < 5; k++) {                                        /* pad: slow swells, with strings shadowing each one */
      if ((v[k].t += dt) >= v[k].len) {
        int m = 0, again = 1;
        while (again) { m = (int)(rnd() * 9);  again = 0;  for (int j = 0; j < 5; j++) if (j != k && v[j].f == NOTE[m]) again = 1; }
        v[k].f = NOTE[m];  v[k].amp = .15f * sqrtf(200 / NOTE[m]);  v[k].pan = .2f + .6f * rnd();
        v[k].t = v[k].len == 0 ? -1.6f * k : 0;  v[k].len = 8 + rnd() * 7;
      }
      if (v[k].t < 0) continue;
      float e = v[k].t / v[k].len;  e = 4 * e * (1 - e);
      if ((v[k].ph += v[k].f * dt) >= 1) v[k].ph -= 1;
      float x = sinf(v[k].ph * 6.2831853f), c = cosf(v[k].ph * 6.2831853f), g = e * e * v[k].amp;
      x = (x + .50f * x * c + .10f * x * (3 - 4 * x * x)) * g * lev[PAD];
      l += x * (1 - v[k].pan);  r += x * v[k].pan;
      float a = saw(&v[k].s[0], v[k].f), b = saw(&v[k].s[1], v[k].f * 1.0041f), d = saw(&v[k].s[2], v[k].f * .9957f);
      float hz = 260 + (240 + 1300 * bright) * e;  g *= lev[STRINGS] * .42f;
      l += low_(v[k].l, a * .7f + b, hz, 1.3f) * g * (1 - v[k].pan);  r += low_(v[k].r, a * .7f + d, hz, 1.3f) * g * v[k].pan;
    }
    if ((gT -= dt) <= 0) { gT = 5 + rnd() * 6;  gF = HIGH[(int)(rnd() * 4)];  gPan = rnd();  gAge = 0; }      /* a rare glint */
    { float x = osc(&gPh, gF) * hitEnv(gAge, .012f, .42f) * .05f * lev[PAD];  gAge += dt;  l += x * (1 - gPan);  r += x * gPan; }
    L += l * .6f;  R += r * .6f;

    { float f = 6.2831853f * (520 + 330 * (8 * fabsf(sweep - .5f) * (1 - fabsf(sweep - .5f)) - 1)) / RATE, g = lev[WIND] * .20f;   /* wind */
      L += band(air[0], n[1], f, .9f) * g;  R += band(air[1], n[2], f, .9f) * g; }

    hall(&space, l, r, w);
    bedGain = clampf(target > bedGain ? bedGain + dt / 2.5f : bedGain - dt / .7f, 0, 1);
    float g = bedGain * bedGain * vol * .16f;
    *out++ = pcm((L + w[0] * .9f) * g);  *out++ = pcm((R + w[1] * .9f) * g);
  }
}
static short *makeFx(int id) {
  static ROOM space;
  int n = FXLEN[id];  float p[24] = { 0 }, nz[2][2] = { { 0 } }, sw[2][2] = { { 0 } }, w[2], g = fxVol * .01f;
  short *pcm16 = VirtualAlloc(0, (size_t)n * 4, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE), *o = pcm16;
  if (!o) return 0;
  roomInit(&space, id == SELECT ? 5.5f : 1.6f, id == SELECT ? .5f : .75f);
  for (int i = 0; i < n; i++) {
    float t = i / (float)RATE, L, R, wet, end = clampf((n - i) / (id == SELECT ? 48000.f : 12000.f), 0, 1);
    if (id == MOVE) {                                                    /* a tiny click, and the room it happens in */
      L = osc(p, 2349) * hitEnv(t, .0006f, .0060f) * .20f + osc(p + 1, 1397) * hitEnv(t, .0008f, .0045f) * .08f + (rnd() - .5f) * hitEnv(t, .0003f, .0012f) * .10f;
      R = L;  wet = .75f;
    } else {                                                             /* a hollow struck tone blooms, then the deep swells up under it */
      static const float TONE[2][2] = { { 220, .185f }, { 146.83f, .105f } }, PART[4] = { 1, .30f, .13f, .05f };
      float x = 0, y = 0, sag = .82f * expf(-t * t / .55f) + .18f * expf(-t / .9f), deep = ease(t, .15f, 1.35f) * (1 - ease(t, 1.5f, 4.2f));
      for (int k = 0; k < 2; k++) for (int h = 0; h < 4; h++) {          /* odd harmonics only: 1, 3, 5, 7 */
        float f = TONE[k][0] * (2 * h + 1), a = TONE[k][1] * PART[h] * (h ? ease(t, 0, .16f + .13f * h) * expf(-t / .75f) * 1.6f : clampf(t / .018f, 0, 1) * sag);
        int q = (k * 4 + h) * 2;
        x += a * osc(p + q, f * .9988f);  y += a * osc(p + q + 1, f * 1.0012f);
      }
      float a = saw(p + 16, 73.42f), b = saw(p + 17, 73.42f * 1.006f), c = saw(p + 18, 73.42f * .9935f), hz = 110 + 170 * deep;
      L = x + deep * (low_(sw[0], a + b, hz, 1.2f) * .070f + band(nz[0], rnd() - .5f, .020f, .7f) * .24f);
      R = y + deep * (low_(sw[1], a + c, hz, 1.2f) * .070f + band(nz[1], rnd() - .5f, .020f, .7f) * .24f);
      wet = .55f;
    }
    room(&space, L, R, w);
    *o++ = pcm((L + w[0] * wet) * g * end);  *o++ = pcm((R + w[1] * wet) * g * end);
  }
  return pcm16;
}
static void play(int id) {
  int v = voiceNext;  WAVEHDR *h = voiceHdr + v;
  if (!voice[v] || !fx[id]) return;
  voiceNext ^= 1;
  waveOutReset(voice[v]);
  if (h->lpData) waveOutUnprepareHeader(voice[v], h, sizeof *h);
  memset(h, 0, sizeof *h);  h->lpData = (LPSTR)fx[id];  h->dwBufferLength = (DWORD)FXLEN[id] * 4;
  waveOutPrepareHeader(voice[v], h, sizeof *h);  waveOutWrite(voice[v], h, sizeof *h);
}
static void soundPump(void) {                                            /* top up the background queue, half a second deep */
  for (int i = 0; bed && i < QUEUE && !(bedHdr[bedNext].dwFlags & WHDR_INQUEUE); i++) {
    bedFill(bedPcm[bedNext]);
    if (waveOutWrite(bed, &bedHdr[bedNext], sizeof(WAVEHDR))) break;
    bedNext = (bedNext + 1) % QUEUE;
  }
}
/* The background has a thread to itself. Whatever holds the window up, such as macOS switching apps, can't make it run dry. */
static DWORD WINAPI feed(LPVOID unused) { (void)unused;  while (feeding) { soundPump();  Sleep(20); }  return 0; }
static void soundOpen(void) {
  WAVEFORMATEX wf = { WAVE_FORMAT_PCM, 2, RATE, RATE * 4, 4, 16, 0 };
  soundOn = 1;  bedNext = 0;  bedGain = 0;
  for (int i = 0; i < 2 && fxVol > 0; i++) if (waveOutOpen(&voice[i], WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL)) voice[i] = 0;
  for (int i = 0; i < 2 && fxVol > 0; i++) if (!fx[i]) fx[i] = makeFx(i);
  if (bedVol <= 0 || waveOutOpen(&bed, WAVE_MAPPER, &wf, 0, 0, CALLBACK_NULL)) { bed = 0; return; }
  for (int i = 0; i < QUEUE; i++) {
    memset(&bedHdr[i], 0, sizeof(WAVEHDR));  bedHdr[i].lpData = (LPSTR)bedPcm[i];  bedHdr[i].dwBufferLength = CHUNK * 4;
    waveOutPrepareHeader(bed, &bedHdr[i], sizeof(WAVEHDR));
  }
  feeding = 1;  feeder = CreateThread(0, 0, feed, 0, 0, 0);
}
static void soundClose(void) {                                           /* leave the audio device free for the game */
  if (feeder) { feeding = 0;  WaitForSingleObject(feeder, INFINITE);  CloseHandle(feeder);  feeder = 0; }
  for (int i = 0; i < 2; i++) if (voice[i]) {
    waveOutReset(voice[i]);  if (voiceHdr[i].lpData) waveOutUnprepareHeader(voice[i], &voiceHdr[i], sizeof(WAVEHDR));
    waveOutClose(voice[i]);  voice[i] = 0;  memset(&voiceHdr[i], 0, sizeof(WAVEHDR));
  }
  if (bed) {
    waveOutReset(bed);  for (int i = 0; i < QUEUE; i++) waveOutUnprepareHeader(bed, &bedHdr[i], sizeof(WAVEHDR));
    waveOutClose(bed);  bed = 0;
  }
  soundOn = 0;
}

/* ---- controller: d-pad or left stick to move, A (Cross) to launch ----------------- */
enum { UP = 1, DOWN = 2, PRESS = 4 };
typedef struct { DWORD packet; WORD buttons; BYTE lt, rt; short lx, ly, rx, ry; } XPAD;       /* = XINPUT_STATE */
static int padWas = UP | DOWN | PRESS;                                   /* anything already held must be let go first */
static int padRead(DWORD now) {
  static DWORD (WINAPI *xget)(DWORD, XPAD *);  static int ready, on, cross[4];  static DWORD scanned;
  int held = 0, y = 0, look = !ready || now - scanned > 2000;            /* empty slots are slow to ask: every 2 s */
  if (!ready) {
    static const WCHAR *const dll[3] = { L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll" };
    for (int i = 0; i < 3 && !xget; i++) { HMODULE m = LoadLibraryW(dll[i]); if (m) xget = (DWORD (WINAPI *)(DWORD, XPAD *))(void *)GetProcAddress(m, "XInputGetState"); }
    ready = 1;
  }
  if (look) scanned = now;
  for (int i = 0; i < 4; i++) if (xget && (look || (on >> i & 1))) {      /* Xbox pads, and any that Wine presents as one */
    XPAD x;  memset(&x, 0, sizeof x);
    if (xget((DWORD)i, &x)) { on &= ~(1 << i); continue; }
    on |= 1 << i;  held |= (x.buttons & 1 ? UP : 0) | (x.buttons & 2 ? DOWN : 0) | (x.buttons & 0x1000 ? PRESS : 0);
    if (fabsf((float)x.ly) > fabsf((float)y)) y = x.ly;
  }
  for (int i = 0; i < 4; i++) {                                           /* Sony pads passed through as they are (Wine 10 on) */
    if (look) {
      JOYCAPSW c;  memset(&c, 0, sizeof c);  cross[i] = 0;
      if (!joyGetDevCapsW((UINT)i, &c, sizeof c)) {
        int sony = c.wMid == 0x054C && c.wNumButtons >= 13;               /* its own button order: Square, Cross, ... */
        cross[i] = sony ? 2 : on & 15 ? 0 : 1;                            /* any other: only if XInput saw nothing */
      }
    }
    if (cross[i]) {
      JOYINFOEX j;  memset(&j, 0, sizeof j);  j.dwSize = sizeof j;  j.dwFlags = JOY_RETURNALL;
      if (joyGetPosEx((UINT)i, &j)) continue;
      if (j.dwPOV <= 4500 || (j.dwPOV >= 31500 && j.dwPOV < 36000)) held |= UP;
      if (j.dwPOV >= 13500 && j.dwPOV <= 22500) held |= DOWN;
      if (j.dwButtons & (DWORD)cross[i]) held |= PRESS;
      int v = 32767 - (int)j.dwYpos;  if (fabsf((float)v) > fabsf((float)y)) y = v;
    }
  }
  if (y >  (padWas & UP   ? 9000 : 18000)) held |= UP;
  if (y < -(padWas & DOWN ? 9000 : 18000)) held |= DOWN;
  return held;
}

/* ---- finding and starting the games ---------------------------------------------- */
static int there(int g, const WCHAR *a, const WCHAR *b, const WCHAR *c) { /* is this file in the game's CookedPCConsole folder? */
  static WCHAR f[MAX_PATH + 64];  WCHAR *e = f, *const end = f + MAX_PATH + 64;
  if (!found[g]) return 0;
  e = put(e, end, path[g]);
  for (const WCHAR *q = GAME[g].exe; *q; q++) e--;                       /* back to the folder that holds the games */
  e = put(e, end, GAME[g].ini);  e = put(e, end, L"\\BioGame\\CookedPCConsole\\");
  e = put(e, end, a);  e = put(e, end, b);  put(e, end, c);
  return GetFileAttributesW(f) != INVALID_FILE_ATTRIBUTES;
}
static int look(int g, int l, int v) {
  unsigned char *k = &known[g][l][v];
  if (!*k) *k = (g ? there(g, L"BIOGame_", LANG[l].ini, L".tlk") : there(0, L"Startup_", LANG[l].code[v][0], L".pcc")) ? 1 : 2;
  return *k == 1;
}
static void lookAhead(void) {                                            /* one file at a time, so opening the panel never has to wait */
  static int n;                                                          /* for a slow disk                                           */
  for (; n < 64; n++) {
    int g = n >> 4, l = n >> 1 & 7, v = n & 1;
    if (l && found[g] && !(g && v) && !known[g][l][v]) { look(g, l, v);  return; }
  }
}
static const WCHAR *langCode(int g, int l) {                             /* what to ask a game for, or 0 if it doesn't have it */
  if (!l) return L"INT";
  if (g) return look(g, l, 0) ? LANG[l].code[english][g < 2 ? g : 2] : 0;
  for (int v = 0; v < 2; v++) {                                          /* ME1 has separate files for the two kinds of voices */
    if (look(0, l, english ^ v)) return LANG[l].code[english ^ v][0];
  }
  return 0;
}
static void setLang(void) {                                              /* a game without the language starts in English */
  for (int g = 0; g < 4; g++) if (!own[g]) {
    const WCHAR *c = langCode(g, lang);  lacks[g] = found[g] && !c;  WCHAR *e = args[g], *const end = e + 512;
    e = put(e, end, SWITCHES);  e = put(e, end, g < 2 ? L"-OVERRIDELANGUAGE=" : L"-language=");  put(e, end, c ? c : L"INT");
  }
}
static void findGames(void) {
  WCHAR root[MAX_PATH], def[MAX_PATH], *e, *s;
  GetModuleFileNameW(0, root, MAX_PATH);
  WCHAR *dot = 0;
  for (e = s = root; *e; e++) { if (*e == '\\') s = e, dot = 0;  if (*e == '.') dot = e; }
  if (dot) *dot = 0;
  put(put(ini, ini + MAX_PATH, root), ini + MAX_PATH, L".ini");          /* same name as the .exe, whatever it is called */
  *s = 0;
  put(def, def + MAX_PATH, root);
  GetPrivateProfileStringW(L"Launcher", L"Root", L"", root, MAX_PATH, ini);
  closeAfter = GetPrivateProfileIntW(L"Launcher", L"CloseOnLaunch", 0, ini);
  bedVol = GetPrivateProfileIntW(L"Launcher", L"Ambience", AMBIENCE, ini);  if (bedVol > 300) bedVol = 300;
  fxVol  = GetPrivateProfileIntW(L"Launcher", L"Effects",  EFFECTS, ini);   if (fxVol  > 200) fxVol  = 200;
  muted  = GetPrivateProfileIntW(L"Launcher", L"Mute", 0, ini) != 0;
  int fixed = root[0] != 0;  if (!fixed) put(root, root + MAX_PATH, def);
  for (int up = 0; ; up++) {                                             /* our folder, then the ones above it */
    int any = 0;
    for (int in = 1; in >= 0 && !any; in--)                              /* in each, look inside "Game" first: Steam and EA use it */
      for (int i = 0; i < 4; i++) {
        e = put(path[i], path[i] + MAX_PATH, root);
        if (e > path[i] && e[-1] != '\\') e = put(e, path[i] + MAX_PATH, L"\\");
        if (in) e = put(e, path[i] + MAX_PATH, L"Game\\");
        put(e, path[i] + MAX_PATH, GAME[i].exe);
        any |= found[i] = GetFileAttributesW(path[i]) != INVALID_FILE_ATTRIBUTES;
      }
    if (any || fixed || up == 3) break;
    for (e = s = root; *e; e++) if (*e == '\\') s = e;
    if (s == root) break;
    *s = 0;
  }
  if (!GetPrivateProfileIntW(L"Launcher", L"Multiplayer", 1, ini)) found[3] = 0;
  if (found[3]) games = 4, BH = 65, STEP = 77;
  for (int i = 0; i < 4; i++) { GetPrivateProfileStringW(GAME[i].ini, L"Args", L"*", args[i], 512, ini);  own[i] = args[i][0] != '*'; }
  { WCHAR a[8];  GetPrivateProfileStringW(L"Launcher", L"Language", L"INT", a, 8, ini);
    for (int i = 0; i < 8; i++) if ((a[0] & ~32) == LANG[i].ini[0] && (a[1] & ~32) == LANG[i].ini[1] && (a[2] & ~32) == LANG[i].ini[2]) lang = i; }
  english = GetPrivateProfileIntW(L"Launcher", L"EnglishVoices", 0, ini) != 0;
  setLang();
  for (sel = 0; sel < games - 1 && !found[sel]; sel++) ;
  if (!found[sel]) sel = 0;
  heard = sel;
}
/* macOS can put us behind another app's window and won't let us take the focus, so under Wine we float over the others when
   we open or come back, until clicked or a game starts. GetForegroundWindow is no guide: Wine says it's us even when we are
   behind the Finder. */
static void setFloat(int on) {
  if (!wine || on == floating) return;
  floating = on;  SetWindowPos(wnd, on ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}
static void launch(int i) {                                              /* sound and picture first; startGame follows them */
  sel = i;
  if (launched >= 0 || proc || !found[i]) return;
  heard = launched = i;  play(SELECT);  launchTime = GetTickCount();
  launchWait = voice[0] ? 4900 : 1400;                                   /* the select sound, or just the rush into the map */
}
static void startGame(void) {
  static STARTUPINFOW si;  static PROCESS_INFORMATION pi;  WCHAR *e = line, *const end = line + 1024;  int i = launched;
  soundClose();                                                          /* under Wine, ME3 can go silent if ours is still open */
  e = put(e, end, L"\"");  e = put(e, end, path[i]);  e = put(e, end, L"\" ");  put(e, end, args[i]);
  put(cwd, cwd + MAX_PATH, path[i]);
  for (WCHAR *p = e = cwd; *p; p++) if (*p == '\\') e = p;
  *e = 0;                                                                /* same as the "cd ...\Win64" step */
  si.cb = sizeof si;
  if (!CreateProcessW(path[i], line, 0, 0, FALSE, 0, 0, cwd, &si, &pi)) {
    WCHAR msg[64], *m = put(msg, msg + 64, L"Windows would not start the game. Error ");
    DWORD err = GetLastError(), div = 1;
    launched = -1;  padWas = UP | DOWN | PRESS;
    while (err / div > 9) div *= 10;
    for (; div; div /= 10) *m++ = (WCHAR)('0' + err / div % 10);
    *m = 0;  MessageBoxW(wnd, msg, path[i], MB_ICONWARNING);
    return;
  }
  setFloat(0);
  CloseHandle(pi.hThread);  proc = pi.hProcess;  startTime = frontTime = GetTickCount();
}
static void appear(int how) {                                            /* draw it all first, then let tick dissolve it in */
  alpha = 0;  fadeTime = 0;  SetLayeredWindowAttributes(wnd, 0, 0, LWA_ALPHA);
  render();  ShowWindow(wnd, how);  SetTimer(wnd, 1, 15, 0);
}
static void gameClosed(void) {
  CloseHandle(proc);  proc = 0;  launched = -1;  down = -1;  last = GetTickCount();  padWas = UP | DOWN | PRESS;
  if (hidden) {                                                          /* come back; only take focus after a real session */
    int real = last - startTime > 15000;
    hidden = 0;
    if (real) setFloat(1);
    appear(real ? SW_SHOW : SW_SHOWNA);
    if (real) SetForegroundWindow(wnd);
  }
}

/* ---- window ---------------------------------------------------------------------- */
static int hit(int px, int py) {                                         /* a game, CLOSE, ABOUT, MUTE, TONGUE, or -1 */
  float x = px / S, y = py / S;
  if (x >= 786 && x < 938 && y >= 21 && y < 57) return TONGUE - (int)((x - 794) / 36);
  if (x >= BX && x < BX + BW) for (int i = 0; i < games; i++) if (y >= BY + i * STEP && y < BY + i * STEP + BH) return i;
  return -1;
}
static void mute(void) { muted ^= 1;  WritePrivateProfileStringW(L"Launcher", L"Mute", muted ? L"1" : L"0", ini); }
static void openPanel(int n) {
  if (n == 2 && launched >= 0) return;
  about = panelWas = n;
}
static void pickLang(int l) {                                            /* 0-7 a language, 8 the voices switch */
  if (l == 8 ? !voicesDiffer() : !has(l) || l == lang) return;
  if (l == 8) { english ^= 1;  WritePrivateProfileStringW(L"Launcher", L"EnglishVoices", english ? L"1" : L"0", ini); }
  else { lang = l;  WritePrivateProfileStringW(L"Launcher", L"Language", LANG[l].ini, ini); }
  setLang();  play(MOVE);
}
static void stepLang(int d) { int l = lang;  do l = (l + d + 8) % 8; while (!has(l));  pickLang(l); }
static void tick(void) {
  static int skip;  static float was;
  DWORD now = GetTickCount();  float dt, moved;  POINT p;
  if (hidden) return;
  front = GetForegroundWindow() == wnd;  if (front) frontTime = now;
  away = front ? 0 : away + 1;  if (!feeder) soundPump();                /* only if the thread couldn't be started */
  if (alpha < 255) {
    if (!fadeTime) fadeTime = now;
    alpha = (int)(255 * ease((float)(now - fadeTime), 0, 500));
    SetLayeredWindowAttributes(wnd, 0, (BYTE)alpha, LWA_ALPHA);
    if (alpha == 255) SetTimer(wnd, 1, 33, 0);
  } else if (launched < 0) lookAhead();
  if (front && launched < 0) {                                           /* the pad only counts while we are in front */
    int held = padRead(now), hit = held & ~padWas;  padWas = held;
    if (about) {
      if (hit & PRESS) about = 0;
      else if (about == 2 && (hit & (UP | DOWN))) stepLang(hit & UP ? -1 : 1);
    }
    else {
      if (hit & UP) sel = (sel + games - 1) % games;
      if (hit & DOWN) sel = (sel + 1) % games;
      if (hit & PRESS) launch(sel);
    }
  } else padWas = UP | DOWN | PRESS;
  if (sel != heard) { heard = sel;  play(MOVE);  was = 1; }
  if (launched < 0 && was < .004f && (skip ^= 1) && now - last < 60) return;   /* idle: half rate is plenty for the drift */
  dt = clampf((now - last) / 1000.f, 0, .1f);  last = now;  was = 0;
  spin -= dt * (launched < 0 ? .022f : .022f + clampf((float)(now - launchTime), 0, 1400) * .0009f);
  for (int i = 0; i < games; i++) { moved = (i == (launched < 0 ? sel : launched)) - lit[i];  lit[i] += moved * clampf(dt * 11, 0, 1);  was += fabsf(moved); }
  GetCursorPos(&p);  ScreenToClient(wnd, &p);
  over = about == 2 ? langAt(p.x / S, p.y / S) : -1;
  for (int i = 0; i < 4; i++) { moved = (!about && hit(p.x, p.y) == CLOSE + i) - topLit[i];  topLit[i] += moved * clampf(dt * 14, 0, 1);  was += fabsf(moved); }
  moved = (about > 0) - aboutLit;  aboutLit += moved * clampf(dt * 12, 0, 1);  was += fabsf(moved);
  render();  InvalidateRect(wnd, 0, FALSE);
  if (launched >= 0 && !proc) { if (now - launchTime > launchWait) startGame(); }
  /* Then hide until the game exits, but only once its window has been in front for a moment. macOS lets a game come forward
     only if the active app hands over to it, and ME3 stays silent while it isn't in front. After 30 s, hide regardless. */
  else if (proc && (now - frontTime > 1500 || now - startTime > 30000)) {
    KillTimer(wnd, 1);  hidden = 1;  ShowWindow(wnd, SW_HIDE);  if (closeAfter) DestroyWindow(wnd);
  }
}
static LRESULT CALLBACK proc_(HWND w, UINT m, WPARAM wp, LPARAM lp) {
  int x = (short)LOWORD(lp), y = (short)HIWORD(lp), h;  POINT p = { x, y };
  switch (m) {
  case WM_TIMER:       if (!soundOn && launched < 0) soundOpen();  tick();  return 0;
  case WM_ERASEBKGND:  return 1;
  case WM_PAINT: {
    PAINTSTRUCT ps;  BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB, 0, 0, 0, 0, 0 } };
    HDC dc = BeginPaint(w, &ps);
    SetDIBitsToDevice(dc, 0, 0, W, H, 0, 0, 0, H, fb, &bi, DIB_RGB_COLORS);
    EndPaint(w, &ps);  return 0; }
  case WM_NCHITTEST:   ScreenToClient(w, &p);  return !about && hit(p.x, p.y) < 0 ? HTCAPTION : HTCLIENT;   /* drag by the background */
  case WM_NCLBUTTONDBLCLK: return 0;
  case WM_NCLBUTTONDOWN: setFloat(0);  break;
  case WM_SETCURSOR:   if (LOWORD(lp) == HTCLIENT && (!about || (about == 2 && over >= 0))) { SetCursor(LoadCursorW(0, (LPCWSTR)IDC_HAND)); return 1; } break;
  case WM_MOUSEMOVE:   h = hit(x, y);  if (h >= 0 && h < games && launched < 0 && !about) sel = h;  return 0;
  case WM_LBUTTONDOWN: setFloat(0);  down = about ? 9 : hit(x, y);  SetCapture(w);  return 0;
  case WM_LBUTTONUP:   h = hit(x, y);  ReleaseCapture();
                       if (down == 9) {                                   /* a click closes a panel, unless it's on a language */
                         int l = about == 2 ? langAt(x / S, y / S) : -1;
                         if (l < 0) about = 0; else pickLang(l);
                       }
                       else if (h == down) switch (h) {
                         case CLOSE: DestroyWindow(w); break;   case ABOUT: openPanel(1); break;   case TONGUE: openPanel(2); break;
                         case MUTE: mute(); break;
                         default: if (h >= 0) launch(h);
                       }
                       down = -1;  return 0;
  case WM_KEYDOWN:     setFloat(0);
    if (about == 2 && (wp == VK_DOWN || wp == VK_UP)) stepLang(wp == VK_UP ? -1 : 1);
    else if (about == 2 && wp == VK_SPACE) pickLang(8);
    else if (about) about = 0;
    else if (wp == 'L') openPanel(2);
    else if (wp == VK_ESCAPE) DestroyWindow(w);
    else if (wp == 'M') mute();
    else if (launched < 0) {
      if (wp == VK_DOWN || wp == VK_TAB) sel = (sel + 1) % games;
      else if (wp == VK_UP) sel = (sel + games - 1) % games;
      else if (wp == VK_RETURN || wp == VK_SPACE) launch(sel);
      else if (wp >= '1' && wp < '1' + (WPARAM)games) launch((int)wp - '1');
      else if (wp >= VK_NUMPAD1 && wp < VK_NUMPAD1 + (WPARAM)games) launch((int)wp - VK_NUMPAD1);
    }
    return 0;
  case WM_APP:         if (!hidden && launched < 0) setFloat(1);  return 0;                    /* started a second time */
  case WM_DESTROY:     soundClose();  PostQuitMessage(0);  return 0;
  }
  return DefWindowProcW(w, m, wp, lp);
}

static int alreadyRunning(void) {                                        /* one at a time: bring the first one forward instead */
  HWND w;
  CreateMutexW(0, FALSE, L"WhereToCommander.running");                   /* let go when we exit, however that happens */
  if (GetLastError() != ERROR_ALREADY_EXISTS) return 0;
  w = FindWindowW(L"WhereToCommander", 0);                               /* none yet if it is still starting: nothing to do */
  if (w && IsWindowVisible(w)) { SetForegroundWindow(w);  PostMessageW(w, WM_APP, 0, 0); }
  else if (w) MessageBoxW(0, L"The launcher is already running. It comes back when you leave the game.", L"Where To, Commander?", 0);
  return 1;
}
int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show) {
  WNDCLASSEXW wc = { sizeof wc };  RECT wa;  HDC dc = GetDC(0);  int pct, n;
  (void)prev; (void)cmd; (void)show;
  if (alreadyRunning()) return 0;
  findGames();
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
  pct = GetPrivateProfileIntW(L"Launcher", L"Scale", 0, ini);            /* 0 = follow the display's DPI */
  S = pct > 0 ? pct / 100.f : GetDeviceCaps(dc, LOGPIXELSX) / 96.f;
  ReleaseDC(0, dc);
  if (S * VW > wa.right - wa.left) S = (wa.right - wa.left) / (float)VW;
  if (S * VH > wa.bottom - wa.top) S = (wa.bottom - wa.top) / (float)VH;
  S = clampf(S, .5f, 4);
  W = (int)(VW * S);  H = (int)(VH * S);  n = W * H;
  { char *m = VirtualAlloc(0, (size_t)n * 20 + LW * LH * 12 + 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!m) return 1;
    fb = (DWORD *)m;  bg = fb + n;  acc = (float *)(bg + n);  low = acc + (size_t)n * 3;  tmp = low + LW * LH * 3; }   /* tmp: one map row or column */
  makeStars();  makeBackground();

  wc.lpfnWndProc = proc_;  wc.hInstance = inst;  wc.lpszClassName = L"WhereToCommander";
  wc.hCursor = LoadCursorW(0, (LPCWSTR)IDC_ARROW);
  wc.hIcon   = LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE | LR_SHARED);
  wc.hIconSm = LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, 16, 16, LR_SHARED);
  if (!RegisterClassExW(&wc)) return 1;
  wine = floating = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != 0;
  wnd = CreateWindowExW(WS_EX_APPWINDOW | WS_EX_LAYERED | (floating ? WS_EX_TOPMOST : 0), wc.lpszClassName, L"Where To, Commander?", WS_POPUP | WS_SYSMENU,
                        wa.left + (wa.right - wa.left - W) / 2, wa.top + (wa.bottom - wa.top - H) / 2, W, H, 0, 0, inst, 0);
  if (!wnd) return 1;
  last = GetTickCount();  lit[sel] = 1;
  appear(SW_SHOW);  SetForegroundWindow(wnd);

  for (;;) {                                                             /* sleep until a message, or the game closing */
    MSG m;
    while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) {
      if (m.message == WM_QUIT) return 0;
      TranslateMessage(&m);  DispatchMessageW(&m);
    }
    if (MsgWaitForMultipleObjects(proc ? 1 : 0, &proc, FALSE, INFINITE, QS_ALLINPUT) == WAIT_OBJECT_0 && proc) gameClosed();
  }
}

#ifdef NO_CRT                                                            /* how the supplied exe was built: no startup code */
int _fltused;
void start(void) { ExitProcess((UINT)WinMain(GetModuleHandleW(0), 0, 0, SW_SHOW)); }
#endif
