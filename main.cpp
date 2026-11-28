// Neon Race 3D - C++ / SDL2 / OpenGL ES 2.0 (Android + desktop)
#include <SDL.h>
#include <SDL_opengles2.h>
#include <cmath>
#include <vector>
#include <map>
#include <cstdlib>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <string>
using namespace std;
typedef float F;
struct V3 { F x, y, z; };
struct Mt { F m[16]; };

Mt mul(const Mt& a, const Mt& b) {
  Mt r;
  for (int c = 0; c < 4; c++) for (int j = 0; j < 4; j++) {
    F s = 0; for (int k = 0; k < 4; k++) s += a.m[k * 4 + j] * b.m[c * 4 + k];
    r.m[c * 4 + j] = s;
  }
  return r;
}
Mt ident() { Mt r = {}; r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1; return r; }
Mt persp(F fov, F as, F n, F f) {
  Mt r = {}; F t = 1 / tanf(fov / 2);
  r.m[0] = t / as; r.m[5] = t; r.m[10] = (f + n) / (n - f); r.m[11] = -1; r.m[14] = 2 * f * n / (n - f);
  return r;
}
Mt look(V3 e, V3 c) {
  V3 f = {c.x - e.x, c.y - e.y, c.z - e.z};
  F l = sqrtf(f.x * f.x + f.y * f.y + f.z * f.z); f = {f.x / l, f.y / l, f.z / l};
  V3 s = {-f.z, 0, f.x}; l = sqrtf(s.x * s.x + s.z * s.z); s = {s.x / l, 0, s.z / l};
  V3 u = {s.y * f.z - s.z * f.y, s.z * f.x - s.x * f.z, s.x * f.y - s.y * f.x};
  Mt r = ident();
  r.m[0] = s.x; r.m[4] = s.y; r.m[8] = s.z; r.m[1] = u.x; r.m[5] = u.y; r.m[9] = u.z;
  r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
  r.m[12] = -(s.x * e.x + s.y * e.y + s.z * e.z); r.m[13] = -(u.x * e.x + u.y * e.y + u.z * e.z);
  r.m[14] = f.x * e.x + f.y * e.y + f.z * e.z;
  return r;
}

// ---------- geometry batches (pos, normal, color) ----------
typedef vector<F> Buf;
void tri(Buf& B, V3 a, V3 b, V3 c, V3 n, V3 col) {
  V3 p[3] = {a, b, c};
  for (auto& v : p) B.insert(B.end(), {v.x, v.y, v.z, n.x, n.y, n.z, col.x, col.y, col.z});
}
void quad(Buf& B, V3 a, V3 b, V3 c, V3 d, V3 col) {
  V3 u = {b.x - a.x, b.y - a.y, b.z - a.z}, v = {c.x - a.x, c.y - a.y, c.z - a.z};
  V3 n = {u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
  F l = sqrtf(n.x * n.x + n.y * n.y + n.z * n.z) + 1e-6f; n = {n.x / l, n.y / l, n.z / l};
  tri(B, a, b, c, n, col); tri(B, a, c, d, n, col);
}
void box(Buf& B, V3 c, V3 s, F a, V3 col) {
  F ca = cosf(a), sa = sinf(a); V3 p[8];
  for (int i = 0; i < 8; i++) {
    F lx = (i & 1 ? .5f : -.5f) * s.x, ly = (i & 2 ? .5f : -.5f) * s.y, lz = (i & 4 ? .5f : -.5f) * s.z;
    p[i] = {c.x + lx * ca - lz * sa, c.y + ly, c.z + lx * sa + lz * ca};
  }
  static const int f[6][4] = {{0, 1, 3, 2}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 3, 7, 5}};
  for (auto& q : f) quad(B, p[q[0]], p[q[1]], p[q[2]], p[q[3]], col);
}
void rect2(Buf& B, F x0, F y0, F x1, F y1, V3 col) {  // screen coords 0..1, y down
  V3 a = {x0 * 2 - 1, 1 - y0 * 2, 0}, b = {x1 * 2 - 1, 1 - y0 * 2, 0}, c = {x1 * 2 - 1, 1 - y1 * 2, 0}, d = {x0 * 2 - 1, 1 - y1 * 2, 0};
  tri(B, a, b, c, {0, 0, 1}, col); tri(B, a, c, d, {0, 0, 1}, col);
}

// ---------- font, save, audio, particles ----------
F ASP = 1.78f;
static const char* GL_CH = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789$:.-/<> ";
static const char* GS[44] = {"0E11111F111111", "1E11111E11111E", "0E11101010110E", "1E11111111111E", "1F10101E10101F", "1F10101E101010",
  "0E11101711110F", "1111111F111111", "0E04040404040E", "0702020202120C", "11121418141211", "1010101010101F", "111B1515111111",
  "11191513111111", "0E11111111110E", "1E11111E101010", "0E11111115120D", "1E11111E141211", "0F10100E01011E", "1F040404040404",
  "1111111111110E", "11111111110A04", "11111115151B11", "11110A040A1111", "11110A04040404", "1F01020408101F", "0E11131519110E",
  "040C040404040E", "0E11010204081F", "1F02040201110E", "02060A121F0202", "1F101E0101110E", "0608101E11110E", "1F010204080808",
  "0E11110E11110E", "0E11110F01020C", "040F140E051E04", "00040000000400", "00000000000C0C", "0000001F000000", "01010204081010",
  "02040810080402", "08040201020408", "00000000000000"};
int hx(char c) { return c <= '9' ? c - '0' : c - 'A' + 10; }
void text(Buf& B, const char* t, F x, F y, F px, V3 col) {
  for (; *t; t++, x += 6 * px / ASP) {
    const char* g = strchr(GL_CH, toupper(*t)); if (!g) continue;
    const char* r = GS[g - GL_CH];
    for (int j = 0; j < 7; j++) { int v = hx(r[j * 2]) * 16 + hx(r[j * 2 + 1]);
      for (int i = 0; i < 5; i++) if (v >> (4 - i) & 1) rect2(B, x + i * px / ASP, y + j * px, x + (i + 1) * px / ASP, y + (j + 1) * px, col); }
  }
}
struct Save { int money = 800, owned = 1, lv[16][6] = {}; } sv;
string spath;
void saveGame() { FILE* f = fopen(spath.c_str(), "wb"); if (f) { fwrite(&sv, sizeof sv, 1, f); fclose(f); } }
void loadGame() {
  char* p = SDL_GetPrefPath("neonrace", "game"); spath = string(p ? p : "") + "save.dat"; if (p) SDL_free(p);
  FILE* f = fopen(spath.c_str(), "rb"); if (f) { if (fread(&sv, sizeof sv, 1, f) != 1) sv = Save(); fclose(f); }
}
const int PRICE[16] = {0, 600, 1200, 2000, 3200, 5000, 7000, 9500, 12500, 16000, 20000, 25000, 31000, 38000, 46000, 55000};
int UPC(int c, int l) { return (int)(150 * (l + 1) * (1 + .25f * c)); }
volatile F aF = 0, aV = 0, aN = 0;
void audioCb(void*, Uint8* st, int len) {
  static F ph = 0; Sint16* o = (Sint16*)st;
  for (int i = 0; i < len / 2; i++) {
    ph += aF / 22050.f; if (ph > 1) ph -= 1;
    F v = (ph * 2 - 1) * .5f + (ph < .5f ? .25f : -.25f) + aN * ((rand() % 200 - 100) / 100.f) * .5f;
    o[i] = (Sint16)(v * aV * 9000);
  }
}
struct Pt { V3 p, v, c; F l, m, s; };
vector<Pt> PS; Buf SK;
void emit(V3 p, V3 v, V3 c, F l, F s) { if (PS.size() < 400) PS.push_back({p, v, c, l, l, s}); }
// ---------- shader ----------
GLint uM, uL, uF;
GLuint prog;
const char* VS = "attribute vec3 p,n,c;uniform mat4 m;uniform vec3 L;varying vec3 vc;varying float fd;"
                 "void main(){float d=abs(dot(n,L))*.65+.4;vc=c*d;gl_Position=m*vec4(p,1.);fd=gl_Position.w;}";
const char* FS = "precision mediump float;varying vec3 vc;varying float fd;uniform vec3 fogc;"
                 "void main(){gl_FragColor=vec4(mix(vc,fogc,clamp((fd-70.)/260.,0.,1.)),1.);}";
GLuint sh(GLenum t, const char* s) { GLuint h = glCreateShader(t); glShaderSource(h, 1, &s, 0); glCompileShader(h); return h; }
void draw(Buf& B, const Mt& m) {
  if (B.empty()) return;
  glUniformMatrix4fv(uM, 1, 0, m.m);
  for (int i = 0; i < 3; i++) { glEnableVertexAttribArray(i); glVertexAttribPointer(i, 3, GL_FLOAT, 0, 36, B.data() + i * 3); }
  glDrawArrays(GL_TRIANGLES, 0, B.size() / 9);
}

// ---------- game data ----------
struct CarDef { const char* n; V3 col; F acc, top, grip, nit; };
CarDef CARS[16] = {{"Rookie", {.9, .27, .27}, .017, .75, .16, 60}, {"Street", {.24, .63, 1}, .020, .84, .18, 70},
                  {"Drifter", {.98, .78, .16}, .022, .88, .14, 80}, {"Turbo", {.31, .86, .47}, .025, .96, .19, 90},
                  {"Phantom", {.67, .35, 1}, .028, 1.04, .21, 100}, {"Apex", {1, .55, .12}, .032, 1.12, .23, 120},
 {"Viper", {.8, .1, .35}, .034, 1.18, .24, 130}, {"Mirage", {.3, .9, .9}, .036, 1.22, .25, 140}, {"Falcon", {.95, .95, .95}, .037, 1.26, .25, 150},
 {"Cobra", {.1, .5, .2}, .038, 1.30, .26, 160}, {"Raptor", {.35, .35, .4}, .040, 1.34, .27, 170}, {"Titan", {.7, .55, .2}, .041, 1.38, .27, 180},
 {"Spectre", {.5, .2, .8}, .042, 1.42, .28, 190}, {"Nova", {1, .4, .6}, .043, 1.46, .29, 200}, {"Hyper X", {.2, .4, 1}, .044, 1.50, .30, 210},
 {"Omega", {1, .85, .1}, .046, 1.55, .31, 220}};
struct Track { vector<V3> cp; F w; V3 grass, sky; vector<V3> pts; Buf st; };
Track TR[3];
F ang(F d) { return atan2f(sinf(d), cosf(d)); }

void buildTrack(Track& T) {
  int m = T.cp.size(); T.pts.clear(); T.st.clear();
  for (int i = 0; i < m; i++) {
    V3 p0 = T.cp[(i + m - 1) % m], p1 = T.cp[i], p2 = T.cp[(i + 1) % m], p3 = T.cp[(i + 2) % m];
    for (int k = 0; k < 40; k++) {
      F t = k / 40.f, t2 = t * t, t3 = t2 * t;
      auto c = [&](F a, F b, F cc, F d) { return .5f * (2 * b + (cc - a) * t + (2 * a - 5 * b + 4 * cc - d) * t2 + (3 * b - a - 3 * cc + d) * t3); };
      T.pts.push_back({c(p0.x, p1.x, p2.x, p3.x), 0, c(p0.z, p1.z, p2.z, p3.z)});
    }
  }
  int n = T.pts.size(); F w = T.w / 2;
  auto side = [&](int i, F o) {
    V3 p = T.pts[i % n], q = T.pts[(i + 1) % n], r = T.pts[(i + n - 1) % n];
    F tx = q.x - r.x, tz = q.z - r.z, l = sqrtf(tx * tx + tz * tz); tx /= l; tz /= l;
    return V3{p.x - tz * o, 0, p.z + tx * o};
  };
  quad(T.st, {-300, -.05f, -300}, {-300, -.05f, 500}, {500, -.05f, 500}, {500, -.05f, -300}, T.grass);
  for (int i = 0; i < n; i++) {
    V3 a = side(i, w), b = side(i, -w), c = side(i + 1, -w), d = side(i + 1, w);
    F sh2 = (i / 4) % 2 ? .24f : .27f; V3 as = {sh2, sh2, sh2 + .03f};
    a.y = b.y = c.y = d.y = .02f; quad(T.st, a, b, c, d, as);
    V3 cc = (i / 3) % 2 ? V3{.9, .15, .15} : V3{.95, .95, .95};
    V3 a2 = side(i, w + 1.1f), d2 = side(i + 1, w + 1.1f), b2 = side(i, -w - 1.1f), c2 = side(i + 1, -w - 1.1f);
    a2.y = d2.y = b2.y = c2.y = .04f; a.y = d.y = b.y = c.y = .04f;
    quad(T.st, a, a2, d2, d, cc); quad(T.st, b, b2, c2, c, cc);
    if ((i / 4) % 2) { V3 e = side(i, .15f), f = side(i, -.15f), g = side(i + 1, -.15f), h = side(i + 1, .15f); e.y = f.y = g.y = h.y = .05f; quad(T.st, e, f, g, h, {1, .85, .2}); }
    if (i % 14 == 0) for (int s = -1; s <= 1; s += 2) {
      V3 q = side(i, s * (w + 3.5f)); V3 col = (i / 14) % 2 ? V3{1, .2, .7} : V3{.2, .85, 1};
      box(T.st, {q.x, 3, q.z}, {.4f, 6, .4f}, 0, col);
    }
  }
  srand(5);
  for (int k = 0; k < 400 && k < 1000; k++) {
    F x = -60 + rand() % 330, z = -60 + rand() % 260; bool ok = true;
    for (int i = 0; i < n; i += 4) if ((T.pts[i].x - x) * (T.pts[i].x - x) + (T.pts[i].z - z) * (T.pts[i].z - z) < (w + 9) * (w + 9)) { ok = false; break; }
    if (!ok) continue;
    F s = .7f + (rand() % 90) / 100.f;
    box(T.st, {x, s, z}, {.8f * s, 2 * s, .8f * s}, 0, {.3f, .2f, .12f});
    for (int j = 0; j < 3; j++) box(T.st, {x, 2.5f * s + j * 1.8f * s, z}, {(5 - j * 1.4f) * s, 2 * s, (5 - j * 1.4f) * s}, j, {.1f, .35f + j * .08f, .17f});
  }
}

struct Car {
  int ci; F acc, top, grip, nmax, nitro = 0, bf = 1, x, z, a, vx = 0, vz = 0, vf = 0, vl = 0, sa = 0, skill = 1, rot = 0;
  int idx = 0, laps = 0; bool on = true, done = false, hand = false, boost = false, drift = false;
  void step(bool thr, bool brk, F st, bool hd, bool nit) {
    F fx = cosf(a), fz = sinf(a), sx = -fz, sz = fx;
    F f = vx * fx + vz * fz, l = vx * sx + vz * sz;
    boost = nit && nitro > 0 && thr && !hd; if (boost) nitro -= .8f; hand = hd;
    F tp = top * skill * (boost ? 1.35f : 1) * (on ? 1 : .45f);
    if (hd) { f *= .985f; l *= .975f; }  // handbrake = neutral gear, rear wheels locked
    else { if (thr && f < tp) f += acc * (boost ? 1.9f : 1) * 1.6f * max(0.f, 1 - f / tp); l *= 1 - grip * (on ? 1 : .6f); }
    if (brk && !hd) f = f > 0 ? max(0.f, f - .035f * bf) : max(-tp * .3f, f - .008f);
    if (f > tp) f *= .97f;
    f *= .993f; vf = f; vl = l;
    drift = hd && fabsf(l) > .15f && fabsf(f) > .2f; if (drift) nitro = min(nmax, nitro + .5f);
    vx = fx * f + sx * l; vz = fz * f + sz * l;
    a += st * .05f * (1 - .35f * min(1.f, fabsf(f) / 1.2f)) * (hd ? 1.7f : 1) * min(1.f, fabsf(f) / .3f) * (f >= 0 ? 1 : -1);
    x += vx; z += vz;
  }
  void locate(const Track& T) {
    int n = T.pts.size(), b = idx; F bd = 1e18;
    for (int k = -20; k <= 20; k++) {
      int i = (idx + k + n) % n; F d = (T.pts[i].x - x) * (T.pts[i].x - x) + (T.pts[i].z - z) * (T.pts[i].z - z);
      if (d < bd) { bd = d; b = i; }
    }
    if (idx > n * .8 && b < n * .2) laps++; else if (idx < n * .2 && b > n * .8) laps--;
    idx = b; on = bd < (T.w / 2 + .5f) * (T.w / 2 + .5f);
  }
};
void ai(Car& c, const Track& T) {
  int n = T.pts.size(); V3 t = T.pts[(c.idx + (int)(n * .04)) % n], q = T.pts[(c.idx + (int)(n * .095)) % n];
  F d = ang(atan2f(t.z - c.z, t.x - c.x) - c.a), d2 = fabsf(ang(atan2f(q.z - c.z, q.x - c.x) - c.a));
  F lim = c.top * c.skill * (1 - min(.55f, d2 * .9f));
  c.step(c.vf < lim, c.vf > lim * 1.15f, max(-1.f, min(1.f, d * 2.5f)), false, d2 < .08f);
}
void carModel(Buf& B, const Car& c, F spin) {
  V3 col = CARS[c.ci].col, dk = {.07, .07, .08}, gl = {.12, .18, .26}; F a = c.a;
  auto at = [&](F lx, F ly, F lz) { return V3{c.x + lx * cosf(a) - lz * sinf(a), ly, c.z + lx * sinf(a) + lz * cosf(a)}; };
  box(B, at(0, .03f, 0), {5.2f, .02f, 2.7f}, a, {.02f, .03f, .02f}); box(B, at(0, .7f, 0), {4.6f, .6f, 2.1f}, a, col); box(B, at(1.4f, 1, 0), {1.5f, .3f, 1.9f}, a, col);
  box(B, at(-.35f, 1.25f, 0), {2, .62f, 1.7f}, a, gl); box(B, at(-.4f, 1.6f, 0), {1.5f, .1f, 1.6f}, a, col);
  box(B, at(-2.1f, 1.45f, 0), {.5f, .1f, 2.1f}, a, dk); box(B, at(-2.33f, .85f, 0), {.08f, .1f, 1.6f}, a, {1, .1f, .1f});
  for (int s2 = -1; s2 <= 1; s2 += 2) { box(B, at(0, .38f, 1.15f * s2), {3.4f, .14f, .1f}, a, dk); box(B, at(-1.3f, 1.05f, 1.12f * s2), {.5f, .12f, .1f}, a, col);
    for (int w2 = -1; w2 <= 1; w2 += 2) box(B, at(1.45f * w2, .48f, 1.28f * s2), {.5f, .5f, .06f}, a, {.75f, .75f, .8f}); } box(B, at(2.3f, .4f, 0), {.5f, .1f, 2.3f}, a, dk);
  for (int s = -1; s <= 1; s += 2) {
    box(B, at(2.32f, .8f, .7f * s), {.1f, .2f, .5f}, a, {1, 1, .8f}); box(B, at(-2.32f, .85f, .7f * s), {.1f, .2f, .5f}, a, {1, .1f, .1f});
    for (int w = -1; w <= 1; w += 2) box(B, at(1.45f * w, .48f, 1.05f * s), {.96f, .96f, .45f}, a + (w > 0 ? -c.sa * .45f : 0) + sinf(spin) * 0, dk);
  }
}

// ---------- game state ----------
int state = 0, curCar = 0, curTrack = 0, frame = 0;
vector<Car> cars; vector<Car*> fin;
int rt = 0, place = 0, prize = 0, lvl = 0, NL = 3; const int NC = 16; F MW = 200, MH = 130; F camA = 0, camD = 10, shake = 0, fov = 1.1f;
map<SDL_FingerID, pair<F, F>> fingers;
struct Btn { F x0, y0, x1, y1; V3 col; };
Btn BT[6] = {{.02f, .72f, .15f, .97f, {.2, .25, .55}}, {.16f, .72f, .29f, .97f, {.2, .25, .55}}, {.50f, .8f, .62f, .97f, {.75, .5, .1}},
             {.64f, .74f, .77f, .97f, {.72, .2, .2}}, {.82f, .68f, .98f, .97f, {.15, .65, .35}}, {.85f, .42f, .98f, .62f, {.12, .5, .88}}};
bool held(int i) {
  for (auto& f : fingers) if (f.second.first >= BT[i].x0 && f.second.first <= BT[i].x1 && f.second.second >= BT[i].y0 && f.second.second <= BT[i].y1) return true;
  return false;
}
void applyTune(Car& c, int* l) {
  const CarDef& d = CARS[c.ci]; int e = l ? l[0] : 0, t = l ? l[1] : 0, ti = l ? l[2] : 0, n = l ? l[3] : 0, b = l ? l[4] : 0, w = l ? l[5] : 0;
  c.acc = d.acc * (1 + .06f * e + .03f * w); c.top = d.top * (1 + .04f * t + .03f * w); c.grip = d.grip + .012f * ti; c.nmax = c.nitro = d.nit + 20 * n; c.bf = 1 + .25f * b;
}
void startRace() {
  Track& T = TR[curTrack]; int n = T.pts.size(); cars.clear(); fin.clear(); rt = 0; place = 0; SK.clear(); PS.clear(); NL = 3 + lvl; MW = 200; MH = 130;
  int order[4] = {3, 0, 1, 2};
  for (int k = 0; k < 4; k++) {
    int i = order[k], idx = (n - 8 - (i >> 1) * 5 + n) % n; V3 p = T.pts[idx], q = T.pts[(idx + 1) % n];
    F a = atan2f(q.z - p.z, q.x - p.x), o = T.w * .22f * (i % 2 ? 1 : -1);
    Car c; c.ci = k ? rand() % NC : curCar; const CarDef& d = CARS[c.ci];
    int* lv = k ? nullptr : sv.lv[curCar];
    applyTune(c, lv);
    c.x = p.x - sinf(a) * o; c.z = p.z + cosf(a) * o; c.a = a; c.idx = idx; c.skill = k ? .68f + .07f * lvl + (rand() % 14) / 100.f : 1;
    cars.push_back(c);
  }
  camA = cars[0].a; state = 2;
}
void effects(Car& c) {
  F cx = cosf(c.a), sz = sinf(c.a);
  if (c.drift) for (int s2 = -1; s2 <= 1; s2 += 2) {
    V3 r = {c.x - cx * 1.5f - sz * s2, .1f, c.z - sz * 1.5f + cx * s2};
    emit(r, {(rand() % 10 - 5) / 200.f, .04f, (rand() % 10 - 5) / 200.f}, {.7, .7, .75}, 35, .7f);
    if (SK.size() > 58320) SK.erase(SK.begin(), SK.begin() + 29160);
    quad(SK, {r.x - cx * .6f, .06f, r.z - sz * .6f}, {r.x + cx * .6f, .06f, r.z + sz * .6f}, {r.x + cx * .6f - sz * .3f, .06f, r.z + sz * .6f + cx * .3f}, {r.x - cx * .6f - sz * .3f, .06f, r.z - sz * .6f + cx * .3f}, {.05, .05, .06});
  }
  if (c.boost) emit({c.x - cx * 2.6f, .8f, c.z - sz * 2.6f}, {-cx * .2f + (rand() % 10 - 5) / 100.f, 0, -sz * .2f}, {1, .55f + (rand() % 40) / 100.f, .1f}, 14, .9f);
  if (!c.on && fabsf(c.vf) > .2f) emit({c.x, .3f, c.z}, {(rand() % 10 - 5) / 100.f, .06f, (rand() % 10 - 5) / 100.f}, {.4, .33, .2}, 24, .6f);
}
void physics() {
  Track& T = TR[curTrack]; const Uint8* k = SDL_GetKeyboardState(0); bool go = ++rt > 180; Car& p = cars[0];
  bool thr = held(4) || k[SDL_SCANCODE_UP] || k[SDL_SCANCODE_W], brk = held(3) || k[SDL_SCANCODE_DOWN] || k[SDL_SCANCODE_S];
  F st = ((held(1) || k[SDL_SCANCODE_RIGHT] || k[SDL_SCANCODE_D]) ? 1 : 0) - ((held(0) || k[SDL_SCANCODE_LEFT] || k[SDL_SCANCODE_A]) ? 1 : 0);
  bool hd = held(2) || k[SDL_SCANCODE_SPACE], nit = held(5) || k[SDL_SCANCODE_LSHIFT];
  if (!go || p.done) { thr = false; st = 0; hd = nit = false; brk = p.vf > .05f; }
  p.sa += (st - p.sa) * .25f; p.step(thr, brk, p.sa, hd, nit);
  for (size_t i = 1; i < cars.size(); i++) { if (go) ai(cars[i], T); else cars[i].step(0, 0, 0, 0, 0); }
  for (int i = 0; i < 4; i++) for (int j = i + 1; j < 4; j++) {
    F dx = cars[j].x - cars[i].x, dz = cars[j].z - cars[i].z, d = sqrtf(dx * dx + dz * dz);
    if (d > 0 && d < 3.2f) {
      F u = (3.2f - d) / 2 / d; cars[i].x -= dx * u; cars[i].z -= dz * u; cars[j].x += dx * u; cars[j].z += dz * u;
      for (int q : {i, j}) { cars[q].vx *= .96f; cars[q].vz *= .96f; } if (!i) shake = 6;
    }
  }
  shake = max(0.f, shake - 1);
  for (auto& q : PS) { q.p = {q.p.x + q.v.x, q.p.y + q.v.y, q.p.z + q.v.z}; q.l--; }
  PS.erase(remove_if(PS.begin(), PS.end(), [](Pt& q) { return q.l <= 0; }), PS.end());
  for (auto& c : cars) {
    c.locate(T); effects(c);
    if (c.laps > NL && !c.done) { c.done = true; fin.push_back(&c); if (&c == &cars[0]) { place = fin.size(); state = 3; prize = (int)((place == 1 ? 400 : place == 2 ? 250 : place == 3 ? 150 : 80) * (1 + .5f * curTrack + .5f * lvl)); sv.money += prize; saveGame(); } }
  }
}

const int CN = 14; const F CP = 50, CR = 16;
bool park[14][14]; Buf CT; vector<V3> coins;
V3 randCoin() { F a = (1 + rand() % (CN - 1)) * CP, b = 10 + rand() % (int)(CN * CP - 20); return rand() % 2 ? V3{a, 0, b} : V3{b, 0, a}; }
bool solid(F x, F z) {
  if (x < 2 || z < 2 || x > CN * CP - 2 || z > CN * CP - 2) return true;
  F lx = fmodf(x, CP), lz = fmodf(z, CP);
  return lx > CR / 2 - 2 && lx < CP - CR / 2 + 2 && lz > CR / 2 - 2 && lz < CP - CR / 2 + 2 && !park[(int)(x / CP)][(int)(z / CP)];
}
void buildCity() {
  srand(11); Buf& B = CT; F W = CN * CP;
  quad(B, {-150, -.05f, -150}, {-150, -.05f, W + 150}, {W + 150, -.05f, W + 150}, {W + 150, -.05f, -150}, {.08, .15, .08});
  quad(B, {0, 0, 0}, {0, 0, W}, {W, 0, W}, {W, 0, 0}, {.17, .17, .19});
  static const V3 PAL[5] = {{.3, .32, .4}, {.4, .3, .35}, {.25, .35, .45}, {.45, .4, .3}, {.35, .35, .38}};
  for (int i = 0; i < CN; i++) for (int j = 0; j < CN; j++) {
    F x0 = i * CP + CR / 2, z0 = j * CP + CR / 2, bs = CP - CR; park[i][j] = rand() % 7 == 0;
    if (park[i][j]) {
      quad(B, {x0, .05f, z0}, {x0, .05f, z0 + bs}, {x0 + bs, .05f, z0 + bs}, {x0 + bs, .05f, z0}, {.15, .5, .2});
      for (int k = 0; k < 5; k++) { F tx = x0 + 4 + rand() % (int)(bs - 8), tz = z0 + 4 + rand() % (int)(bs - 8); box(B, {tx, 1, tz}, {.8f, 2, .8f}, 0, {.3, .2, .1}); box(B, {tx, 3.5f, tz}, {4, 3, 4}, 0, {.1, .4, .15}); }
      continue;
    }
    box(B, {x0 + bs / 2, .15f, z0 + bs / 2}, {bs, .3f, bs}, 0, {.4, .4, .42});
    for (int a = 0; a < 2; a++) {
      F h = 8 + rand() % 42, bx = x0 + bs / 4 + a * bs / 2; V3 c = PAL[rand() % 5];
      box(B, {bx, .3f + h / 2, z0 + bs / 2}, {bs / 2 - 3, h, bs - 4}, 0, c);
      box(B, {bx, h + .6f, z0 + bs / 2}, {bs / 2 - 2, .6f, bs - 3}, 0, {c.x * 1.4f, c.y * 1.4f, c.z * 1.4f});
      if (rand() % 3 == 0) box(B, {bx, .3f + h * .6f, z0 + bs / 2}, {bs / 2 - 2.6f, .7f, bs - 3.6f}, 0, rand() % 2 ? V3{1, .2, .7} : V3{.2, .9, 1});
    }
  }
  for (int i = 0; i <= CN; i++) for (F t = 4; t < W; t += 14) {
    quad(B, {i * CP - .2f, .02f, t}, {i * CP + .2f, .02f, t}, {i * CP + .2f, .02f, t + 5}, {i * CP - .2f, .02f, t + 5}, {.9, .85, .3});
    quad(B, {t, .02f, i * CP - .2f}, {t + 5, .02f, i * CP - .2f}, {t + 5, .02f, i * CP + .2f}, {t, .02f, i * CP + .2f}, {.9, .85, .3});
  }
}
void startCity() {
  static bool built = false; if (!built) { buildCity(); built = true; }
  cars.clear(); fin.clear(); Car c; c.ci = curCar; applyTune(c, sv.lv[curCar]); c.x = CP * 3; c.z = CP * 3; c.a = 0; cars.push_back(c);
  PS.clear(); SK.clear(); coins.clear(); for (int i = 0; i < 40; i++) coins.push_back(randCoin());
  camA = 0; rt = 999; MW = MH = CN * CP; state = 4;
}
void cityPhysics() {
  Car& p = cars[0]; const Uint8* k = SDL_GetKeyboardState(0);
  bool thr = held(4) || k[SDL_SCANCODE_UP] || k[SDL_SCANCODE_W], brk = held(3) || k[SDL_SCANCODE_DOWN] || k[SDL_SCANCODE_S];
  F st = ((held(1) || k[SDL_SCANCODE_RIGHT] || k[SDL_SCANCODE_D]) ? 1 : 0) - ((held(0) || k[SDL_SCANCODE_LEFT] || k[SDL_SCANCODE_A]) ? 1 : 0);
  bool hd = held(2) || k[SDL_SCANCODE_SPACE], nit = held(5) || k[SDL_SCANCODE_LSHIFT];
  p.sa += (st - p.sa) * .25f; F ox = p.x, oz = p.z; p.step(thr, brk, p.sa, hd, nit);
  if (solid(p.x, p.z)) { p.x = ox; p.z = oz; p.vx *= -.35f; p.vz *= -.35f; shake = 6; }
  p.on = true; effects(p); shake = max(0.f, shake - 1);
  for (auto& c : coins) if (hypotf(c.x - p.x, c.z - p.z) < 4) { sv.money += 100; c = randCoin(); saveGame(); }
  for (auto& q : PS) { q.p = {q.p.x + q.v.x, q.p.y + q.v.y, q.p.z + q.v.z}; q.l--; }
  PS.erase(remove_if(PS.begin(), PS.end(), [](Pt& q) { return q.l <= 0; }), PS.end());
}
int main(int, char**) {
  SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0"); SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
  SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO); loadGame();
  { SDL_AudioSpec sp = {}; sp.freq = 22050; sp.format = AUDIO_S16SYS; sp.channels = 1; sp.samples = 1024; sp.callback = audioCb; SDL_AudioDeviceID ad = SDL_OpenAudioDevice(0, 0, &sp, 0, 0); if (ad) SDL_PauseAudioDevice(ad, 0); }
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  SDL_Window* win = SDL_CreateWindow("Neon Race", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 960, 540,
                                     SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_ALLOW_HIGHDPI);
  SDL_GL_CreateContext(win); SDL_GL_SetSwapInterval(1);
  prog = glCreateProgram(); glAttachShader(prog, sh(GL_VERTEX_SHADER, VS)); glAttachShader(prog, sh(GL_FRAGMENT_SHADER, FS));
  glBindAttribLocation(prog, 0, "p"); glBindAttribLocation(prog, 1, "n"); glBindAttribLocation(prog, 2, "c");
  glLinkProgram(prog); glUseProgram(prog);
  uM = glGetUniformLocation(prog, "m"); uL = glGetUniformLocation(prog, "L"); uF = glGetUniformLocation(prog, "fogc");
  TR[0] = {{{40, 0, 30}, {100, 0, 20}, {160, 0, 30}, {180, 0, 65}, {160, 0, 100}, {100, 0, 110}, {40, 0, 100}, {20, 0, 65}}, 13, {.18, .48, .23}, {.95, .6, .4}};
  TR[1] = {{{30, 0, 25}, {80, 0, 20}, {110, 0, 50}, {150, 0, 25}, {185, 0, 40}, {170, 0, 80}, {135, 0, 65}, {125, 0, 100}, {90, 0, 115}, {50, 0, 110}, {30, 0, 85}, {55, 0, 60}}, 12, {.6, .5, .3}, {1, .7, .4}};
  TR[2] = {{{30, 0, 30}, {90, 0, 25}, {140, 0, 35}, {180, 0, 30}, {190, 0, 70}, {170, 0, 105}, {125, 0, 95}, {90, 0, 115}, {40, 0, 110}, {25, 0, 70}}, 11, {.1, .22, .3}, {.25, .15, .5}};
  for (auto& t : TR) buildTrack(t);
  glEnable(GL_DEPTH_TEST);
  bool run = true; Uint32 last = SDL_GetTicks(); F acc = 0;
  while (run) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_QUIT) run = false;
      if (e.type == SDL_FINGERDOWN || e.type == SDL_FINGERMOTION) fingers[e.tfinger.fingerId] = {e.tfinger.x, e.tfinger.y};
      if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEMOTION) { int w, h; SDL_GetWindowSize(win, &w, &h); if (e.type == SDL_MOUSEBUTTONDOWN || (e.motion.state & 1)) fingers[-1] = {(F)e.button.x / w, (F)e.button.y / h}; }
      if (e.type == SDL_MOUSEBUTTONUP) fingers.erase(-1);
      if (e.type == SDL_FINGERUP) fingers.erase(e.tfinger.fingerId);
      bool tapE = e.type == SDL_FINGERDOWN || e.type == SDL_MOUSEBUTTONDOWN;
      if (tapE) {
        int w, h; SDL_GetWindowSize(win, &w, &h);
        F tx = e.type == SDL_FINGERDOWN ? e.tfinger.x : (F)e.button.x / w, ty = e.type == SDL_FINGERDOWN ? e.tfinger.y : (F)e.button.y / h;
        if (state == 0) state = 1;
        else if (state == 4) { if (tx < .12f && ty > .2f && ty < .28f) { state = 1; fingers.clear(); } }
        else if (state == 1) {
          auto in = [&](F a, F b, F c, F d) { return tx >= a && tx <= c && ty >= b && ty <= d; };
          bool own = sv.owned >> curCar & 1;
          if (in(.02f, .4f, .1f, .6f)) curCar = (curCar + NC - 1) % NC;
          else if (in(.5f, .4f, .58f, .6f)) curCar = (curCar + 1) % NC;
          else if (in(.62f, .06f, .8f, .16f)) curTrack = (curTrack + 1) % 3;
          else if (in(.82f, .06f, .98f, .16f)) lvl = (lvl + 1) % 3;
          else if (in(.62f, .72f, .98f, .84f)) { if (own) startRace(); else if (sv.money >= PRICE[curCar]) { sv.money -= PRICE[curCar]; sv.owned |= 1 << curCar; saveGame(); } }
          else if (in(.62f, .86f, .98f, .96f)) { if (own) startCity(); }
          else for (int i = 0; i < 6; i++) if (in(.62f, .19f + i * .085f, .98f, .265f + i * .085f)) { int& l = sv.lv[curCar][i]; if (own && l < 5 && sv.money >= UPC(curCar, l)) { sv.money -= UPC(curCar, l); l++; saveGame(); } }
        }
        else if (state == 3 && rt > 0) { state = 1; fingers.clear(); }
      }
    }
    Uint32 now = SDL_GetTicks(); acc += min(100u, now - last) / 1000.f; last = now; frame++;
    int W, H; SDL_GL_GetDrawableSize(win, &W, &H); F as = (F)W / H; ASP = as; glViewport(0, 0, W, H);
    Track& T = TR[curTrack]; V3 sky = state == 4 ? V3{.4f, .3f, .55f} : T.sky;
    if (state >= 2) while (acc >= 1 / 60.f) { acc -= 1 / 60.f; if (state == 4) cityPhysics(); else physics(); } else acc = 0;
    if (state >= 2) { Car& p = cars[0]; F f = fabsf(p.vf) / p.top * 6; aF = 50 + fmodf(f, 1.f) * 60 + min(6.f, f) * 8 + (p.boost ? 30 : 0); aV = state != 3 ? .06f + (held(4) ? .05f : 0) + (p.boost ? .04f : 0) : 0; aN = p.drift ? .6f : 0; } else { aV = 0; aN = 0; }
    glClearColor(sky.x, sky.y, sky.z, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUniform3f(uL, .4f, .8f, .45f); glUniform3f(uF, sky.x, sky.y, sky.z);
    if (state >= 2) { Buf G; for (int i = 0; i < 16; i++) { F f = i / 15.f; rect2(G, 0, i * .04f, 1, i * .04f + .045f, {sky.x * (.25f + .75f * f), sky.y * (.25f + .75f * f), sky.z * (.3f + .7f * f)}); } glDisable(GL_DEPTH_TEST); draw(G, ident()); glEnable(GL_DEPTH_TEST); }
    Buf B, H2;
    if (state >= 2) {
      Car& p = cars[0]; camA += ang(p.a - camA) * .1f;
      F d = 9 + fabsf(p.vf) * 4 + (p.boost ? 3 : 0); camD += (d - camD) * .05f;
      F sk = (shake + (p.boost ? 2 : 0)) * .04f, r1 = (rand() % 100 - 50) / 50.f * sk;
      V3 eye = {p.x - cosf(camA) * camD + r1, 3.4f + p.vf * .8f, p.z - sinf(camA) * camD};
      V3 tg = {p.x + cosf(camA) * 5, 1.3f, p.z + sinf(camA) * 5};
      fov += ((1.08f + min(1.f, fabsf(p.vf)) * .12f + (p.boost ? .25f : 0)) - fov) * .08f;
      Mt m = mul(persp(fov, as, .5f, 600), look(eye, tg));
      if (state == 4) draw(CT, m); else draw(T.st, m); draw(SK, m);
      for (auto& c : cars) carModel(B, c, 0);
      if (state == 4) for (auto& q : coins) box(B, {q.x, 1.4f, q.z}, {1.3f, 1.3f, .3f}, frame * .06f, {1, .85f, .1f});
      for (auto& q : PS) { F f = q.l / q.m, z = q.s * (.5f + f), k2 = .4f + .6f * f; box(B, q.p, {z, z, z}, 0, {q.c.x * k2, q.c.y * k2, q.c.z * k2}); }
      draw(B, m);
      // HUD
      rect2(H2, .30f, .03f, .66f, .06f, {.1, .1, .15}); rect2(H2, .30f, .03f, .30f + .36f * p.nitro / p.nmax, .06f, p.boost ? V3{1, .6, .2} : V3{.2, .85, 1});
      F sp = min(1.f, fabsf(p.vf) / (p.top * 1.35f)); rect2(H2, .38f, .62f, .38f + .24f * sp, .66f, {.3f + sp * .7f, .9f - sp * .5f, .2f});
      for (int i = 0; i < (state == 4 ? 0 : max(1, min(3, p.laps))); i++) rect2(H2, .02f + i * .035f, .03f, .045f + i * .035f, .09f, {1, .85, .2});
      int rk = 1; for (auto& c : cars) if (&c != &p && (c.done ? 1 : (c.laps * 1000 + c.idx) > (p.laps * 1000 + p.idx))) rk++;
      for (int i = 0; i < (state == 4 ? 0 : rk); i++) rect2(H2, .02f + i * .035f, .12f, .045f + i * .035f, .17f, {1, .3f, .7f});
      int lights = min(3, rt / 60); if (rt < 240) for (int i = 0; i < 3; i++) rect2(H2, .43f + i * .05f, .2f, .46f + i * .05f, .25f, rt >= 180 ? V3{.2, 1, .3} : (i <= lights ? V3{1, .15, .15} : V3{.25, .1, .1}));
      char tb[32];
      snprintf(tb, 32, "%d", (int)(fabsf(p.vf) * 220)); text(H2, tb, .40f, .70f, .014f, {1, 1, 1}); text(H2, "KMH", .40f, .81f, .006f, {.7f, .7f, .8f});
      text(H2, p.hand || fabsf(p.vf) < .03f ? "N" : p.vf < 0 ? "R" : (string(1, (char)('0' + min(6, 1 + (int)(p.vf / p.top * 6)))).c_str()), .56f, .70f, .014f, {1, .85f, .2f});
      if (state != 4) { snprintf(tb, 32, "LAP %d/%d", max(1, min(NL, p.laps)), NL); text(H2, tb, .16f, .03f, .01f, {1, 1, 1}); }
      if (state != 4) { snprintf(tb, 32, "POS %d/4", rk); text(H2, tb, .16f, .12f, .01f, {1, .4f, .8f}); }
      if (state != 4) { F tm = max(0, rt - 180) / 60.f; snprintf(tb, 32, "%d:%04.1f", (int)(tm / 60), fmodf(tm, 60.f)); text(H2, tb, .02f, .22f, .008f, {.8f, .9f, 1}); }
      if (rt < 240) text(H2, rt >= 180 ? "GO" : rt >= 120 ? "1" : rt >= 60 ? "2" : "3", .45f, .32f, .045f, {1, .85f, .2f});
      if (state == 4) { snprintf(tb, 32, "$%d", sv.money); text(H2, tb, .02f, .03f, .014f, {.5f, 1, .5f}); rect2(H2, .02f, .2f, .12f, .28f, {.4, .15, .15}); text(H2, "MENU", .03f, .225f, .008f, {1, 1, 1}); }
      for (int i = 0; i < (state == 4 ? 0 : (int)T.pts.size()); i += 5) { F mx = .78f + T.pts[i].x / 200 * .2f, my = .03f + T.pts[i].z / 130 * .2f; rect2(H2, mx, my, mx + .006f, my + .01f, {.9, .9, .9}); }
      for (auto& c : cars) { F mx = .78f + c.x / MW * .2f, my = .03f + c.z / MH * .2f; rect2(H2, mx - .006f, my - .01f, mx + .008f, my + .014f, &c == &p ? V3{1, 1, 1} : CARS[c.ci].col); }
      for (int i = 0; i < 6; i++) { V3 c = BT[i].col; if (held(i)) c = {min(1.f, c.x + .3f), min(1.f, c.y + .3f), min(1.f, c.z + .3f)}; rect2(H2, BT[i].x0, BT[i].y0, BT[i].x1, BT[i].y1, c); }
      if (state == 3) { rect2(H2, .3f, .25f, .7f, .7f, {.05, .05, .12}); { const char* pl[] = {"1ST", "2ND", "3RD", "4TH"}; text(H2, pl[place - 1], .36f, .3f, .03f, {1, .85f, .2f}); snprintf(tb, 32, "PRIZE $%d", prize); text(H2, tb, .35f, .55f, .009f, {.5f, 1, .5f}); text(H2, "TAP TO CONTINUE", .35f, .64f, .006f, {1, 1, 1}); } }
    } else {
      F t = frame / 60.f; V3 eye = {cosf(t * .4f) * 11, 4, sinf(t * .4f) * 11};
      Mt pm = persp(1.0f, as, .5f, 600); if (state == 1) pm.m[8] = .3f; Mt m = mul(pm, look(eye, {0, 1.2f, 0}));
      Car c; c.ci = curCar; c.x = 0; c.z = 0; c.a = t * .6f; c.sa = 0;
      quad(B, {-9, 0, -9}, {-9, 0, 9}, {9, 0, 9}, {9, 0, -9}, {.06, .07, .16});
      for (int i = 0; i < 24; i++) { F a = i / 24.f * 6.2832f; box(B, {cosf(a) * 7, .3f, sinf(a) * 7}, {.6f, .3f, .6f}, 0, i % 2 ? V3{1, .2, .7} : V3{.2, .85, 1}); }
      carModel(B, c, 0); draw(B, m);
      if (state == 0) {  // splash: animated neon logo bars
        F k = min(1.f, frame / 120.f);
        { F px = .026f * (.3f + .7f * k), wd = 9 * 6 * px / ASP; V3 rc = {.6f + .4f * sinf(t * 2), .6f + .4f * sinf(t * 2 + 2), .6f + .4f * sinf(t * 2 + 4)};
          text(H2, "NEON RACE", .5f - wd / 2 + .004f, .278f, px, {.25f, .02f, .2f}); text(H2, "NEON RACE", .5f - wd / 2, .27f, px, rc);
          rect2(H2, .5f - wd / 2, .27f + 8 * px + .01f, .5f - wd / 2 + wd * k, .27f + 8 * px + .025f, {.2f, .85f, 1}); }
        if (frame > 150 && frame / 25 % 2) text(H2, "TAP TO START", .3f, .8f, .01f, {1, 1, 1});
        
      } else {
        for (int i = 0; i < NC; i++) rect2(H2, .08f + i * .03f, .93f, .1f + i * .03f, .96f, i == curCar ? CARS[i].col : V3{.2, .2, .3});
        for (int i = 0; i < 3; i++) rect2(H2, .45f + i * .04f, .04f, .47f + i * .04f, .08f, i == curTrack ? V3{1, .85, .2} : V3{.25, .25, .3});
        rect2(H2, .02f, .4f, .1f, .6f, {.2, .25, .55}); rect2(H2, .5f, .4f, .58f, .6f, {.2, .25, .55}); text(H2, "<", .03f, .45f, .02f, {1, 1, 1}); text(H2, ">", .51f, .45f, .02f, {1, 1, 1});
        {
          const CarDef& d = CARS[curCar]; int* lv = sv.lv[curCar]; bool own = sv.owned >> curCar & 1; char tb[48];
          const char* TNm[3] = {"OVAL", "TWISTY", "NEON"}; const char* UN[6] = {"ENGINE", "TURBO", "TIRES", "NITRO", "BRAKES", "WEIGHT"}; const char* SN[4] = {"SPD", "ACC", "GRP", "NIT"};
          text(H2, "NEON RACE", .03f, .04f, .01f, {1, .2f, .7f});
          snprintf(tb, 48, "$%d", sv.money); text(H2, tb, .03f, .13f, .014f, {.5f, 1, .5f});
          snprintf(tb, 48, "CAR %d/%d", curCar + 1, NC); text(H2, tb, .03f, .52f, .007f, {.8f, .8f, .9f});
          text(H2, d.n, .03f, .6f, .016f, d.col); if (!own) text(H2, "LOCKED", .03f, .745f, .008f, {1, .3f, .3f});
          F st4[4] = {d.top * (1 + .04f * lv[1] + .03f * lv[5]) / 1.6f, d.acc * (1 + .06f * lv[0] + .03f * lv[5]) / .05f, (d.grip + .012f * lv[2]) / .32f, (d.nit + 20 * lv[3]) / 260.f};
          for (int i = 0; i < 4; i++) { F y = .8f + i * .042f; text(H2, SN[i], .03f, y, .0055f, {.8f, .8f, .9f}); rect2(H2, .12f, y, .12f + .2f * min(1.f, st4[i]), y + .028f, d.col); }
          rect2(H2, .62f, .06f, .8f, .16f, {.15f, .18f, .4f}); text(H2, TNm[curTrack], .64f, .095f, .008f, {1, 1, 1});
          rect2(H2, .82f, .06f, .98f, .16f, {.4f, .2f, .5f}); snprintf(tb, 48, "LV %d", lvl + 1); text(H2, tb, .84f, .085f, .012f, {1, 1, 1});
          for (int i = 0; i < 6; i++) {
            F y = .19f + i * .085f; bool ok = own && lv[i] < 5 && sv.money >= UPC(curCar, lv[i]);
            rect2(H2, .62f, y, .98f, y + .075f, ok ? V3{.15f, .45f, .3f} : V3{.2f, .2f, .28f}); text(H2, UN[i], .63f, y + .013f, .007f, {1, 1, 1});
            for (int j = 0; j < 5; j++) rect2(H2, .775f + j * .016f, y + .028f, .787f + j * .016f, y + .047f, j < lv[i] ? V3{.2f, .85f, 1} : V3{.1f, .1f, .15f});
            if (lv[i] >= 5) text(H2, "MAX", .87f, y + .02f, .007f, {1, .85f, .2f}); else { snprintf(tb, 48, "$%d", UPC(curCar, lv[i])); text(H2, tb, .87f, y + .02f, .006f, {1, .85f, .2f}); }
          }
          rect2(H2, .62f, .72f, .98f, .84f, own ? V3{.9f, .15f, .5f} : (sv.money >= PRICE[curCar] ? V3{.15f, .6f, .3f} : V3{.3f, .3f, .35f}));
          if (own) text(H2, "START", .64f, .76f, .016f, {1, 1, 1}); else { snprintf(tb, 48, "BUY $%d", PRICE[curCar]); text(H2, tb, .64f, .77f, .009f, {1, 1, 1}); }
          rect2(H2, .62f, .86f, .98f, .96f, own ? V3{.1f, .5f, .6f} : V3{.2f, .2f, .28f}); text(H2, "FREE ROAM CITY", .64f, .895f, .007f, {1, 1, 1});
        }
      }
    }
    glDisable(GL_DEPTH_TEST); draw(H2, ident()); glEnable(GL_DEPTH_TEST);
    SDL_GL_SwapWindow(win);
  }
  SDL_Quit();
  return 0;
}
