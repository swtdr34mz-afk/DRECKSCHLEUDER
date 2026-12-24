/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SAUNA) */
#include "SaunaUi.h"
#include "Metal.h"
#include "BinaryData.h"
#include <cmath>
#include <map>
#include <set>
#include <thread>
#include <atomic>
#include "../SwtdPicture.h"

namespace sui
{
namespace
{
constexpr float PI = 3.14159265f;
struct Store {
    juce::Typeface::Ptr t[3];
    std::map<juce::uint64, juce::Image> knobs;
    Store()
    {
        t[0] = juce::Typeface::createSystemTypefaceFor(BinaryData::MichromaRegular_ttf, BinaryData::MichromaRegular_ttfSize);
        t[1] = juce::Typeface::createSystemTypefaceFor(BinaryData::FiraSansSemiBold_ttf, BinaryData::FiraSansSemiBold_ttfSize);
        t[2] = juce::Typeface::createSystemTypefaceFor(BinaryData::AnonymousProBold_ttf, BinaryData::AnonymousProBold_ttfSize);
    }
};
Store *store = nullptr;
Store &get()
{
    if (store == nullptr)
        store = new Store();
    return *store;
}
struct Rng {
    juce::uint32 s;
    explicit Rng(juce::uint32 seed) : s(seed * 2654435761u + 0x9E3779B9u) { if (!s) s = 1; next(); }
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(s >> 8) / 16777216.0f; }
    float bi() { return next() * 2.0f - 1.0f; }
};
inline juce::uint32 hash2(int x, int y, juce::uint32 s)
{
    juce::uint32 h = (juce::uint32)x * 374761393u + (juce::uint32)y * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
inline float hf(juce::uint32 h) { return (float)(h & 0xffffff) / 16777216.0f; }
float vnoise(float x, float y, juce::uint32 s)
{
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float fx = x - (float)xi, fy = y - (float)yi;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    float a = hf(hash2(xi, yi, s)), b = hf(hash2(xi + 1, yi, s)), c = hf(hash2(xi, yi + 1, s)), d = hf(hash2(xi + 1, yi + 1, s));
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
} // namespace


juce::Font font(Face f, float h) { return juce::Font(juce::FontOptions(get().t[(int)f]).withHeight(h)); }
float textWidth(const juce::Font &f, const juce::String &t)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText(f, t, 0.0f, 0.0f);
    return ga.getBoundingBox(0, -1, true).getWidth();
}

void print(juce::Graphics &g, const juce::String &t, juce::Rectangle<float> r, float size, juce::Justification j, juce::Colour c, float tracking)
{
    auto f = font(Face::wide, size).withExtraKerningFactor(tracking);
    float w = textWidth(f, t);
    if (w > r.getWidth() && w > 0.0f)   /* too long for its place: a little narrower, never cut */
        f = f.withHorizontalScale(juce::jmax(0.78f, r.getWidth() / w));
    g.setColour(c);
    g.setFont(f);
    g.drawText(t, r, j, false);
}

/* ------------------------------------------------------------------------------------- the knob --- */
/* (BA-55's knob, the same glossy seven-lobed Erica knob: traced as a heightfield, the studio in its gloss by Fresnel,
   the lamp upper right, its shadow down and to the left; the pictures made in the background, 36 angles a size) */
namespace
{
constexpr float TWO_PI_ = 6.2831853f;
inline juce::uint32 hashU(juce::uint32 x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
inline float hashF(juce::uint32 x) { return (float)(hashU(x) & 0xffffff) / 16777216.0f; }
struct V3 { float x, y, z; };
inline V3 nrm(V3 v) { float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); return l > 0 ? V3{ v.x / l, v.y / l, v.z / l } : V3{ 0, 0, 1 }; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float sstep(float a, float b, float x) { float t = juce::jlimit(0.0f, 1.0f, (x - a) / (b - a)); return t * t * (3.0f - 2.0f * t); }
const V3 LAMP = nrm({ 0.62f, -0.5f, 0.75f });          /* the lamp, upper right (as the toggles see it) */
const V3 VIEW = nrm({ 0.0f, 0.35f, 1.0f });            /* the eye: above, a little in front (as in a photo) */
constexpr float TILT = 0.35f;                           /* a height z shows this much higher on the screen */

/* the studio the gloss mirrors (sharp edges: gloss shows them as they are): a big window upper right behind the lamp
   with its cross bar, a soft box overhead, a pale wall to the left, the dark desk below */
float room(V3 r)
{
    if (r.z < 0.0f) return 0.025f + 0.05f * (1.0f + r.z);
    const float az = std::atan2(r.y, r.x), el = std::asin(juce::jlimit(-1.0f, 1.0f, r.z));
    float v = 0.05f + 0.08f * (1.0f - r.z);
    auto band = [](float x, float lo, float hi, float w) { return sstep(lo - w, lo + w, x) * (1.0f - sstep(hi - w, hi + w, x)); };
    float da = std::remainder(az - (-0.8f), 6.2831853f);
    float win = band(da, -0.6f, 0.6f, 0.012f) * band(el, 0.08f, 1.05f, 0.012f);
    float bar = band(da, -0.03f, 0.03f, 0.006f) + band(el, 0.55f, 0.6f, 0.006f);
    v += 4.5f * win * (1.0f - juce::jmin(1.0f, bar)) * (0.75f + 0.25f * sstep(0.1f, 1.0f, el));
    v += 3.2f * band(r.x, -0.3f, 0.12f, 0.01f) * band(r.y, -0.62f, -0.12f, 0.01f) * sstep(0.6f, 0.62f, r.z);   /* the soft box */
    float dw = std::remainder(az - 2.9f, 6.2831853f);                                             /* a second window, left */
    v += 2.2f * band(dw, -0.35f, 0.35f, 0.012f) * band(el, 0.12f, 0.6f, 0.012f);
    float dl = std::remainder(az - 2.5f, 6.2831853f);
    v += 0.22f * band(dl, -0.8f, 0.8f, 0.15f) * band(el, 0.0f, 0.6f, 0.1f);
    v += 7.0f * sstep(0.985f, 0.995f, dot(r, LAMP));
    return v;
}

/* the knob: a glossy conical skirt, the seven-lobed cap on it (short, nearly upright sides, a flat top with a small
   rounded edge). Heights in units, R the lobes' tips. */
struct KnobShape {
    float R, Rs, rot;
    float lobe(float phi) const                         /* (from a table: the picture is made fast) */
    {
        static const std::vector<float> T = [] {
            std::vector<float> t(4096);
            for (int i = 0; i < 4096; ++i) {
                float c = 0.5f + 0.5f * std::cos(7.0f * (float)i / 4096.0f * 6.2831853f);
                t[(size_t)i] = 0.79f + 0.21f * std::pow(c, 1.5f);
            }
            return t;
        }();
        int i = (int)((phi - rot) * (4096.0f / 6.2831853f)) & 4095;
        return T[(size_t)i];
    }
    float zSkirtTop() const { return 0.22f * R; }
    float zTop() const { return 0.47f * R; }
    float height(float x, float y, int &mat) const
    {
        const float r = std::sqrt(x * x + y * y), phi = std::atan2(x, -y);
        float z = -1.0f;
        mat = 0;
        const float fe = 0.06f * R;
        if (r < Rs) {                                         /* the skirt: a low cone, its edge rounded */
            float zc = 0.22f * R - 0.17f * R * sstep(0.8f * R, Rs - fe, r);
            if (r > Rs - fe) zc *= std::sqrt(juce::jmax(0.0f, 1.0f - std::pow((r - (Rs - fe)) / fe, 2.0f)));
            z = zc;
            mat = 1;
        }
        const float rho = R * lobe(phi), top = 0.97f * rho, zt = zTop(), zs = zSkirtTop(), f = 0.09f * R;
        if (r < rho) {
            float zb;
            auto dome = [&](float rr) { float q = rr / (0.9f * R); return 0.07f * R * (1.0f - q * q); };
            const float zEdge = zt + dome(top - f);              /* (the top's height where its rounded edge begins) */
            if (r <= top - f) zb = zt + dome(r);
            else if (r <= top) {                          /* the rounded top edge */
                float u = (r - (top - f)) / f;
                zb = zEdge - f * (1.0f - std::sqrt(juce::jmax(0.0f, 1.0f - u * u)));
            } else zb = zs + (zEdge - f - zs) * (rho - r) / (rho - top);
            if (zb > z) { z = zb; mat = 2; }
        }
        return z;
    }
};

/* the picture: one sample a pixel - the height seen at each pixel (the eye's ray found in a few steps, the knob being
   low and seen nearly from above), the slope from the neighbours' heights, the edge smoothed by its distance */
juce::Image renderKnob(float d, float rot, float px)
{
    const float S = d * 1.32f + 18.0f;                    /* (the component's size: the picture fills it) */
    const int N = juce::jmax(8, (int)std::ceil(S * px));
    juce::Image img(juce::Image::ARGB, N, N, true, juce::SoftwareImageType());
    KnobShape k{ d * 0.5f, d * 0.59f, rot };
    const float R = k.R, c = (float)N / px * 0.5f, step = 1.0f / px;
    std::vector<float> H((size_t)(N * N), -1.0f);
    std::vector<unsigned char> M((size_t)(N * N), 0);
    for (int py = 0; py < N; ++py)
        for (int pxl = 0; pxl < N; ++pxl) {
            const float X = ((float)pxl + 0.5f) * step - c, Y = ((float)py + 0.5f) * step - c;
            if (X * X + (Y + 0.1f * R) * (Y + 0.1f * R) > k.Rs * k.Rs * 1.06f) continue;   /* (nothing there) */
            int m;
            float z = k.height(X, Y, m);
            for (int it = 0; it < 3 && m != 0; ++it) {    /* the eye's ray: a point z high shows TILT z higher */
                int m2;
                float z2 = k.height(X, Y + TILT * z, m2);
                if (m2 == 0) break;
                z = z2; m = m2;
            }
            H[(size_t)(py * N + pxl)] = m ? z : -1.0f;
            M[(size_t)(py * N + pxl)] = (unsigned char)m;
        }
    juce::Image::BitmapData bd(img, juce::Image::BitmapData::writeOnly);
    for (int py = 0; py < N; ++py)
        for (int pxl = 0; pxl < N; ++pxl) {
            const float X = ((float)pxl + 0.5f) * step - c, Y = ((float)py + 0.5f) * step - c;
            /* the shadow on the panel, down and to the left */
            float qx = X + 0.14f * R, qy = Y - 0.1f * R;
            float dd = std::sqrt(qx * qx + qy * qy) - k.Rs * 0.98f;
            float edge = c - juce::jmax(std::abs(X), std::abs(Y));
            float sh = 0.7f * std::exp(-juce::jmax(0.0f, dd) / (0.12f * R)) * sstep(0.0f, 7.0f, edge);
            const size_t i = (size_t)(py * N + pxl);
            const int m = M[i];
            if (m == 0) {
                if (sh > 0.004f) bd.setPixelColour(pxl, py, juce::Colour::fromFloatRGBA(0, 0, 0, sh));
                continue;
            }
            auto at = [&](int x, int y) {
                x = juce::jlimit(0, N - 1, x); y = juce::jlimit(0, N - 1, y);
                float h = H[(size_t)(y * N + x)];
                return h < 0.0f ? H[i] : h;
            };
            float gx = (at(pxl + 1, py) - at(pxl - 1, py)) / (2.0f * step);
            float gs = (at(pxl, py + 1) - at(pxl, py - 1)) / (2.0f * step);
            float gy = gs / juce::jmax(0.2f, 1.0f + TILT * gs);   /* (the slope along the panel, not the screen) */
            gx = juce::jlimit(-12.0f, 12.0f, gx); gy = juce::jlimit(-12.0f, 12.0f, gy);
            V3 n = nrm({ -gx, -gy, 1.0f });
            float nv = juce::jmax(0.0f, dot(n, VIEW));
            V3 rr{ 2.0f * nv * n.x - VIEW.x, 2.0f * nv * n.y - VIEW.y, 2.0f * nv * n.z - VIEW.z };
            float F = 0.045f + 0.955f * std::pow(1.0f - nv, 5.0f);
            float diff = juce::jmax(0.0f, dot(n, LAMP));
            const float wy = Y + TILT * H[i];
            float ao = m == 1 ? 0.35f + 0.65f * sstep(0.0f, 0.12f * R, std::sqrt(X * X + wy * wy) - R * 0.8f) : 1.0f;
            float v = (0.008f + 0.025f * diff + (m == 1 ? 0.85f : 1.0f) * F * room(rr)) * ao;
            auto tone = [](float x) { return juce::jlimit(0.0f, 1.0f, x / (1.0f + 0.6f * x) * 1.3f); };
            /* the outline against the panel: smoothed by its distance (the skirt's circle, seen TILT higher) */
            const float ys = Y + TILT * 0.05f * R;
            float a = juce::jlimit(0.0f, 1.0f, (k.Rs - std::sqrt(X * X + ys * ys)) * px + 0.5f);
            float alpha = a + (1.0f - a) * sh, wr = a / juce::jmax(1e-4f, alpha);
            bd.setPixelColour(pxl, py, juce::Colour::fromFloatRGBA(tone(v * 0.97f) * wr, tone(v * 0.98f) * wr, tone(v * 1.02f) * wr, alpha));
        }
    return img;
}

static juce::ThreadPool *pool = nullptr;      /* (made with the first window, ended with the last: no threads in statics) */
static juce::ThreadPool &picturePool() { if (pool == nullptr) pool = new juce::ThreadPool(2); return *pool; }
void releasePool() { if (pool != nullptr) { pool->removeAllJobs(true, 10000); delete pool; pool = nullptr; } }
static std::atomic<int> &pictureGeneration() { static std::atomic<int> g{ 0 }; return g; }

/* the knobs' pictures: made in the background (all 36 angles of a size, two threads), shared by every window; until
   an angle is there, the nearest one made stands in (the first of a size is made at once) */
struct KnobPictures {
    juce::CriticalSection lock;
    std::map<juce::String, juce::Image> made;
    std::set<juce::String> sizesQueued;
    static KnobPictures *&get() { static KnobPictures *k = nullptr; return k; }
    static KnobPictures &instance() { auto *&k = get(); if (k == nullptr) k = new KnobPictures(); return *k; }
    static void release() { auto *&k = get(); if (k) { delete k; k = nullptr; } }
    static juce::String key(float d, float px, int q) { return juce::String(d, 1) + "/" + juce::String(px, 2) + "/" + juce::String(q); }
};
constexpr int KNOB_STEPS = 36;
juce::Image knobPicture(float d, float px, int q)
{
    auto &K = KnobPictures::instance();
    const float period = 2.0f * PI / 7.0f;
    juce::Image found;
    bool queue = false;
    {
        const juce::ScopedLock sl(K.lock);
        auto it = K.made.find(KnobPictures::key(d, px, q));
        if (it != K.made.end()) return it->second;
        for (int o = 1; o <= KNOB_STEPS / 2 && !found.isValid(); ++o)
            for (int sgn : { -1, 1 }) {
                auto j = K.made.find(KnobPictures::key(d, px, ((q + sgn * o) % KNOB_STEPS + KNOB_STEPS) % KNOB_STEPS));
                if (j != K.made.end()) { found = j->second; break; }
            }
        const juce::String sizeKey = juce::String(d, 1) + "/" + juce::String(px, 2);
        if (!K.sizesQueued.count(sizeKey)) { K.sizesQueued.insert(sizeKey); queue = true; }
    }
    if (!found.isValid()) {                               /* (the first of its size: made now) */
        found = renderKnob(d, (float)q * period / (float)KNOB_STEPS, px);
        const juce::ScopedLock sl(K.lock);
        K.made[KnobPictures::key(d, px, q)] = found;
    }
    if (queue)
        for (int a = 0; a < KNOB_STEPS; ++a)
            picturePool().addJob([d, px, a, period] {
                auto &KK = KnobPictures::instance();
                {
                    const juce::ScopedLock sl(KK.lock);
                    if (KK.made.count(KnobPictures::key(d, px, a))) return;
                }
                auto im = renderKnob(d, (float)a * period / (float)KNOB_STEPS, px);
                const juce::ScopedLock sl(KK.lock);
                KK.made[KnobPictures::key(d, px, a)] = im;
                pictureGeneration().fetch_add(1);
            });
    return found;
}


float pixelsPerUnit(juce::Graphics &g)
{
    float s = g.getInternalContext().getPhysicalPixelScaleFactor();
    return s > 2.05f ? 3.0f : s > 1.45f ? 2.0f : 1.5f;
}
} // namespace

int knobGeneration() { return pictureGeneration().load(); }

void paintKnob(juce::Graphics &g, juce::Point<float> c, float d, float angle, juce::uint32 v, bool line)
{
    const float R = d * 0.5f;
    const float rot = angle + (hashF(v * 3u + 1u) - 0.5f) * 0.05f;
    const float period = 2.0f * PI / 7.0f;
    const int STEPS = KNOB_STEPS;
    float m = std::fmod(rot, period);
    if (m < 0)
        m += period;
    /* (rounded up to STEPS means one whole lobe on: the same picture as 0, but the angle must not fall back a lobe) */
    const int qi = juce::roundToInt(m / period * STEPS);
    const int q = qi % STEPS;
    const float qrot = (float)qi * period / (float)STEPS;
    const float px = pixelsPerUnit(g);
    const juce::Image pic = knobPicture(d, px, q);
    const float S = d * 1.32f + 18.0f;
    g.setImageResamplingQuality(juce::Graphics::mediumResamplingQuality);
    g.setOpacity(1.0f);   /* (a knob is solid, whatever colour was set before it) */
    g.drawImage(pic, juce::Rectangle<float>(c.x - S * 0.5f, c.y - S * 0.5f, S, S));
    /* the white line on the flat top (seen TILT higher), each its own paint */
    const float ar = rot - m + qrot;
    const float sx = std::sin(ar), sy = -std::cos(ar);
    const float lift = TILT * 0.52f * R;
    float wear = hashF(v + 5u);
    auto paint = juce::Colour(0xfff3f2ee).interpolatedWith(juce::Colour(0xffd8d2c6), wear * 0.5f);
    const float w = R * 0.085f;
    juce::Path ptr;
    ptr.startNewSubPath(c.x + sx * R * 0.12f, c.y + sy * R * 0.12f - lift);
    ptr.lineTo(c.x + sx * R * 0.74f, c.y + sy * R * 0.74f - lift);
    if (line) {
        g.setColour(juce::Colour(0x50000000));
        g.strokePath(ptr, juce::PathStrokeType(w + 1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::translation(-0.4f, 0.8f));
        g.setColour(paint);
        g.strokePath(ptr, juce::PathStrokeType(w, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
    }
    /* this knob's own: a thumb's smear on the gloss, dust at the foot of the lobes */
    if (hashF(v + 11u) > 0.45f) {
        juce::Point<float> tc(c.x - R * 0.15f + R * 0.3f * hashF(v + 2u), c.y + R * 0.1f - lift);
        juce::ColourGradient tp(juce::Colour(0x0cffffff), tc.x, tc.y, juce::Colour(0x00ffffff), tc.x + R * 0.28f, tc.y, true);
        g.setGradientFill(tp);
        g.fillEllipse(tc.x - R * 0.28f, tc.y - R * 0.28f, R * 0.56f, R * 0.56f);
    }
    const float liftS = TILT * 0.12f * R;
    for (int k = 0; k < 7; ++k) {
        if ((hashU(v * 7u + (juce::uint32)k) & 3u) != 0u)
            continue;
        float va = ar + ((float)k + 0.5f) * period, vr = R * 0.86f;
        g.setColour(juce::Colour(0x40a7a29a));
        g.fillEllipse(c.x + std::sin(va) * vr - 0.6f, c.y - std::cos(va) * vr - liftS - 0.5f, 1.2f, 1.1f);
    }
}

/* ------------------------------------------------------------------------------ the powder coat --- */
/* (HOLYMOLY's coat: a fine satin pebbling made at the pixel density it is shown at, tiling seamlessly, and the lamp
   mirrored in it pixel by pixel - the crowns of the bumps catching it - here with the lamp upper right) */
namespace
{
static std::vector<float> coatHeight(float sc, juce::Random &rnd)
{
    using namespace juce;
    const int T = 512;
    std::vector<float> h((size_t)(T * T), 0.0f);
    const float spacing = jmax(1.6f, 1.05f * sc);
    const int n = (int)((float)T / spacing);
    const float cell = (float)T / (float)n;
    for (int gy = 0; gy < n; gy++)
        for (int gx = 0; gx < n; gx++) {
            float cx = ((float)gx + 0.2f + 0.6f * rnd.nextFloat()) * cell, cy = ((float)gy + 0.2f + 0.6f * rnd.nextFloat()) * cell;
            float rad = cell * (0.42f + 0.18f * rnd.nextFloat()), amp = 0.7f + 0.5f * rnd.nextFloat();
            int x0 = (int)std::floor(cx - rad * 1.8f), x1 = (int)std::ceil(cx + rad * 1.8f);
            int y0 = (int)std::floor(cy - rad * 1.8f), y1 = (int)std::ceil(cy + rad * 1.8f);
            for (int y = y0; y <= y1; y++)
                for (int x = x0; x <= x1; x++) {
                    float dx = ((float)x - cx) / rad, dy = ((float)y - cy) / rad, e = dx * dx + dy * dy;
                    if (e < 3.2f)
                        h[(size_t)(((y % T + T) % T) * T + ((x % T + T) % T))] += amp * std::exp(-e);
                }
        }
    return h;
}

static juce::Image makeCoat(float sc)
{
    using namespace juce;
    const int T = 512;
    Random rnd(7719);
    auto h = coatHeight(sc, rnd);
    Image im = swtd::picture(Image::ARGB, T, T, true);
    Image::BitmapData bd(im, Image::BitmapData::writeOnly);
    const float LX = 0.55f, LY = -0.68f, LZ = 0.48f, ln = std::sqrt(LX * LX + LY * LY + LZ * LZ);
    const float lx = LX / ln, ly = LY / ln, lz = LZ / ln, k = 0.9f;
    const float soft = jlimit(0.55f, 1.0f, sc * 0.5f);   /* (at one pixel a unit the bumps are pixels: quieter) */
    for (int y = 0; y < T; y++)
        for (int x = 0; x < T; x++) {
            float dx = h[(size_t)(y * T + (x + 1) % T)] - h[(size_t)(y * T + (x + T - 1) % T)];
            float dy = h[(size_t)(((y + 1) % T) * T + x)] - h[(size_t)(((y + T - 1) % T) * T + x)];
            float nx = -dx * k, ny = -dy * k, nl = std::sqrt(nx * nx + ny * ny + 1.0f);
            float v = (nx * lx + ny * ly + lz) / nl - lz + (rnd.nextFloat() - 0.5f) * 0.05f;
            /* (a fine satin coat: the grain felt more than seen - never a crinkle or a stone) */
            Colour c = v > 0.0f ? Colour(0xffe8e6e0).withAlpha(soft * jmin(0.04f, v * 0.11f)) : Colours::black.withAlpha(soft * jmin(0.28f, -v * 0.5f));
            bd.setPixelColour(x, y, c);
        }
    return im;
}

/* the studio lamp mirrored in the powder coat, worked out per pixel of the sheet at the coat tile's own density (so
 * every bump of the coat is the bump that catches it): the lamp a soft box up to the left, a little above the panel;
 * the eye in front of it at a desk's distance. Each point mirrors the way between the two (its half vector); the
 * coat's satin top blurs the box into a broad soft patch (a wide lobe), and inside it the crowns of the coat's bumps
 * turned to that way catch more of it than the hollows - the structure shows in the light, as on a real coat.
 * Dielectric: the reflection is the lamp's own white, not the coat's colour. Premultiplied white, over the coat */
static juce::Image makeGlint(float tileSc, int W, int H)
{
    using namespace juce;
    const int T = 512;
    Random rnd(7719);
    auto h = coatHeight(tileSc, rnd);
    std::vector<float> nxs((size_t)(T * T)), nys((size_t)(T * T));
    const float k = 0.9f;
    for (int y = 0; y < T; y++)
        for (int x = 0; x < T; x++) {
            nxs[(size_t)(y * T + x)] = -(h[(size_t)(y * T + (x + 1) % T)] - h[(size_t)(y * T + (x + T - 1) % T)]) * k;
            nys[(size_t)(y * T + x)] = -(h[(size_t)(((y + 1) % T) * T + x)] - h[(size_t)(((y + T - 1) % T) * T + x)]) * k;
        }
    Image im = swtd::picture(Image::ARGB, W, H, true);
    Image::BitmapData bd(im, Image::BitmapData::writeOnly);
    const float Wf = (float)W, Hf = (float)H;
    /* (the lamp: up left, a little in front, about half the sheet's width above it; the eye: in front, above the
     *  middle, a panel's width and a half away - all in the sheet's own pixels) */
    const float D = 1.5f * Wf, Ex = 0.5f * Wf, Ey = 0.5f * Hf + D * 0.36f, Ez = D;
    /* (the lamp placed where the flat sheet mirrors it at the left side, by the logo: P mirrored about the sheet along
     *  the eye's line, a third of the way to the eye's height) */
    const float Px = 0.86f * Wf, Py = 0.3f * Hf, t = 0.36f;   /* (SAUNA: the lamp upper right, as BA-55) */
    const float Lx = Px - t * (Ex - Px), Ly = Py - t * (Ey - Py), Lz = t * Ez;
    auto nrm3 = [](float &x, float &y, float &z) { float l = std::sqrt(x * x + y * y + z * z); x /= l; y /= l; z /= l; };
    const int nThreads = jlimit(1, 8, (int)std::thread::hardware_concurrency());
    std::vector<std::thread> th;
    for (int t = 0; t < nThreads; t++)
        th.emplace_back([&, t] {
            for (int y = t; y < H; y += nThreads) {
                for (int x = 0; x < W; x++) {
                    float lx = Lx - x, ly = Ly - y, lz = Lz, vx = Ex - x, vy = Ey - y, vz = Ez;
                    nrm3(lx, ly, lz); nrm3(vx, vy, vz);
                    float hx = lx + vx, hy = ly + vy, hz = lz + vz;
                    nrm3(hx, hy, hz);
                    /* the satin top: a broad lobe round the flat sheet's mirror way */
                    float macro = std::pow(jmax(0.0f, hz), 60.0f);
                    if (macro < 0.004f) continue;
                    /* the bumps: their own normals tilt the lobe; crowns towards the half vector brighter */
                    size_t ti = (size_t)((y % T) * T + (x % T));
                    float nx = nxs[ti], ny = nys[ti], nz = 1.0f;
                    nrm3(nx, ny, nz);
                    float nh = jmax(0.0f, nx * hx + ny * hy + nz * hz);
                    float micro = std::pow(nh, 70.0f) / jmax(0.02f, std::pow(hz, 70.0f));   /* (relative to the flat: >1 on a crown) */
                    float fres = 0.04f + 0.96f * std::pow(1.0f - jmax(0.0f, vz), 5.0f);
                    float a = macro * (0.12f + 0.07f * jlimit(0.0f, 2.5f, micro)) * (0.8f + 4.0f * fres);
                    a = jlimit(0.0f, 0.30f, a);
                    if (a < 0.003f) continue;
                    uint8 A = (uint8)(a * 255.0f);
                    auto *p = bd.getPixelPointer(x, y);
                    p[0] = (uint8)(A * 0.98f); p[1] = A; p[2] = A; p[3] = A;   /* (B, G, R, A: the lamp a hair warm) */
                }
            }
        });
    for (auto &t : th) t.join();
    return im;
}

std::map<int, juce::Image> *coatCache = nullptr;
std::map<juce::int64, juce::Image> *glintCache = nullptr;
} // namespace

void powderCoat(juce::Graphics &g, juce::Rectangle<float> r, float sc, juce::Colour base, bool fill)
{
    using namespace juce;
    if (coatCache == nullptr) coatCache = new std::map<int, Image>();
    if (glintCache == nullptr) glintCache = new std::map<juce::int64, Image>();
    if (fill) {
    g.setColour(base);
    g.fillRect(r);
    }
    Random rnd(1923);   /* the coat thicker and thinner in large soft patches */
    for (int i = 0; i < (int)(r.getWidth() * r.getHeight() / 30000.0f); i++) {
        float x = r.getX() + rnd.nextFloat() * r.getWidth(), y = r.getY() + rnd.nextFloat() * r.getHeight();
        float s = 40.0f + rnd.nextFloat() * 180.0f;
        Colour c = rnd.nextFloat() < 0.5f ? base.brighter(0.25f) : base.darker(0.35f);
        ColourGradient cg(c.withAlpha(0.10f), x, y, c.withAlpha(0.0f), x + s, y, true);
        g.setGradientFill(cg);
        g.fillEllipse(x - s, y - s, s * 2.0f, s * 2.0f);
    }
    {
        int key = jlimit(4, 32, (int)std::lround(sc * 4.0f));
        auto it = coatCache->find(key);
        if (it == coatCache->end())
            it = coatCache->emplace(key, makeCoat((float)key / 4.0f)).first;
        Graphics::ScopedSaveState ss(g);
        g.reduceClipRegion(r.toNearestInt());
        float k = 4.0f / (float)key;
        g.setFillType(FillType(it->second, AffineTransform::scale(k).translated(r.getX(), r.getY())));
        g.fillRect(r);
        const int W = (int)std::ceil(r.getWidth() / k), H = (int)std::ceil(r.getHeight() / k);
        const juce::int64 gk = ((juce::int64)key << 40) | ((juce::int64)W << 20) | (juce::int64)H;
        auto gi = glintCache->find(gk);
        if (gi == glintCache->end()) {
            glintCache->clear();
            gi = glintCache->emplace(gk, makeGlint((float)key / 4.0f, W, H)).first;
        }
        g.drawImageTransformed(gi->second, AffineTransform::scale(k).translated(r.getX(), r.getY()));
    }
    /* the light across the sheet: brighter toward the lamp (upper right), falling away to the lower left */
    g.setGradientFill(ColourGradient(Colours::white.withAlpha(0.05f), r.getRight(), r.getY(), Colours::black.withAlpha(0.20f), r.getX(), r.getBottom(), false));
    g.fillRect(r);
}

void dial(juce::Graphics &g, juce::Point<float> c, float d, bool numbers)
{
    /* the ring: seven short arcs between the numbers, as printed on the original */
    const float r = d * 0.62f;
    g.setColour(col::print.withAlpha(0.92f));
    for (int i = 0; i < 6; i++) {
        float a0 = -0.75f * PI + 1.5f * PI * ((float)i + 0.22f) / 6.0f, a1 = -0.75f * PI + 1.5f * PI * ((float)i + 0.78f) / 6.0f;
        juce::Path p;
        p.addCentredArc(c.x, c.y, r, r, 0.0f, a0, a1, true);
        g.strokePath(p, juce::PathStrokeType(1.1f));
    }
    if (!numbers)
        return;
    auto f = font(Face::wide, d * 0.12f);
    g.setFont(f);
    for (int i = 0; i <= 6; i++) {
        float a = -0.75f * PI + 1.5f * PI * (float)i / 6.0f, rr = r + d * 0.11f;
        g.drawText(juce::String(i), juce::Rectangle<float>(c.x + std::sin(a) * rr - 8, c.y - std::cos(a) * rr - 6, 16, 12),
                   juce::Justification::centred, false);
    }
}

void ledDot(juce::Graphics &g, juce::Point<float> c, float r, float lit, juce::Colour on)
{
    lit = juce::jlimit(0.0f, 1.0f, lit);
    g.setColour(juce::Colour(0xff0a0a0a));
    g.fillEllipse(c.x - r - 1.2f, c.y - r - 1.2f, 2 * r + 2.4f, 2 * r + 2.4f);
    auto off = on.withMultipliedBrightness(0.22f).withMultipliedSaturation(0.8f);
    if (lit > 0.02f) {   /* the glow, inside its own little box */
        juce::ColourGradient glow(on.withAlpha(0.45f * lit), c.x, c.y, on.withAlpha(0.0f), c.x + r * 3.2f, c.y, true);
        g.setGradientFill(glow);
        g.fillEllipse(c.x - r * 3.2f, c.y - r * 3.2f, r * 6.4f, r * 6.4f);
    }
    juce::ColourGradient body(off.interpolatedWith(juce::Colours::white, 0.9f * lit).interpolatedWith(on, lit * 0.3f), c.x + r * 0.25f, c.y - r * 0.3f,
                              off.interpolatedWith(on, lit), c.x + r, c.y + r, true);
    g.setGradientFill(body);
    g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour(juce::Colour(0x70ffffff));
    g.fillEllipse(c.x - r * 0.05f, c.y - r * 0.65f, r * 0.55f, r * 0.4f);
}

void key(juce::Graphics &g, juce::Rectangle<float> r, float lit, bool down, juce::uint32 seed, juce::Colour led)
{
    Rng rv(seed);
    auto b = r.reduced(r.getWidth() * 0.08f);
    /* the hole: dark, a soft shadow */
    g.setColour(juce::Colour(0xff0b0c0d));
    g.fillRoundedRectangle(b.expanded(2.0f), 2.5f);
    auto cap = b.reduced(1.5f).translated(rv.bi() * 0.4f, (down ? 1.0f : 0.0f) + rv.bi() * 0.3f);
    /* the cap: black, a satin top, a lit upper edge (the lamp is left and above) */
    juce::ColourGradient top(juce::Colour(0xff2a2b2d), cap.getRight(), cap.getY(), juce::Colour(0xff121314), cap.getX(), cap.getBottom(), false);
    g.setGradientFill(top);
    g.fillRoundedRectangle(cap, 2.0f);
    g.setColour(juce::Colour(0x38ffffff));
    g.drawLine(cap.getX() + 2, cap.getY() + 0.6f, cap.getRight() - 2, cap.getY() + 0.6f, 0.8f);
    g.setColour(juce::Colour(0x26ffffff));
    g.drawLine(cap.getRight() - 0.6f, cap.getY() + 2, cap.getRight() - 0.6f, cap.getBottom() - 2, 0.7f);
    /* the step between its two halves, as on the original keys */
    float mid = cap.getY() + cap.getHeight() * 0.42f;
    g.setColour(juce::Colour(0x66000000));
    g.drawLine(cap.getX() + 1, mid, cap.getRight() - 1, mid, 1.0f);
    g.setColour(juce::Colour(0x16ffffff));
    g.drawLine(cap.getX() + 1, mid + 1.0f, cap.getRight() - 1, mid + 1.0f, 0.7f);
    /* wear: the middle of the lower half rubbed smooth, a grain of dust */
    g.setColour(juce::Colour(0x0cffffff).withAlpha(0.03f + 0.05f * rv.next()));
    g.fillEllipse(cap.getCentreX() - cap.getWidth() * 0.25f, mid + cap.getHeight() * 0.15f, cap.getWidth() * 0.5f, cap.getHeight() * 0.3f);
    ledDot(g, {cap.getCentreX(), cap.getY() + cap.getHeight() * 0.21f}, juce::jmax(2.0f, cap.getWidth() * 0.1f), lit, led);
}

void oledGlass(juce::Graphics &g, juce::Rectangle<float> r)
{
    /* smoked glass: a soft, edgeless streak of the lamp from the left, brighter at the top, the bezel's shadow below */
    juce::ColourGradient streak(juce::Colour(0x10ffffff), r.getRight(), r.getY(), juce::Colour(0x00ffffff), r.getRight() - r.getWidth() * 0.55f, r.getBottom(), false);
    g.setGradientFill(streak);
    g.fillRect(r);
    juce::ColourGradient top(juce::Colour(0x0affffff), r.getX(), r.getY(), juce::Colour(0x00ffffff), r.getX(), r.getY() + r.getHeight() * 0.35f, false);
    g.setGradientFill(top);
    g.fillRect(r);
    juce::ColourGradient shade(juce::Colour(0x00000000), r.getX(), r.getBottom() - r.getHeight() * 0.2f, juce::Colour(0x50000000), r.getX(), r.getBottom(), false);
    g.setGradientFill(shade);
    g.fillRect(r);
}
Resources::~Resources()
{
    releasePool();
    sr_metal::release();   /* (the footswitches' pictures) */
    KnobPictures::release();
    delete coatCache;
    coatCache = nullptr;
    delete glintCache;
    glintCache = nullptr;
    delete store;
    store = nullptr;
    juce::Typeface::clearTypefaceCache();
    juce::ImageCache::releaseUnusedImages();
}
} // namespace sui
