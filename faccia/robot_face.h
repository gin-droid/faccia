// Faccia animata: due occhi bianchi arrotondati e una bocca, su schermo nero 320x240.
// Dipende solo da LVGL 9. Tutti i metodi vanno chiamati con il lock di LVGL preso.
#ifndef ROBOT_FACE_H
#define ROBOT_FACE_H

#include <lvgl.h>
#include <src/misc/cache/instance/lv_image_cache.h>

#include <algorithm>
#include <cmath>
#include <cstring>

class RobotFace {
public:
    enum class Mode { kIdle, kListening, kThinking, kSpeaking };

    // ------------------------------------------------------------------
    // MISURE DELLA FACCIA A RIPOSO: cambiale per personalizzare lo stile
    // ------------------------------------------------------------------
    static constexpr float kEyeW = 56;         // larghezza occhio
    static constexpr float kEyeH = 82;         // altezza occhio
    static constexpr float kEyeRadius = 21;    // arrotondamento degli angoli
    static constexpr float kEyeGap = 74;       // distanza di ogni occhio dal centro
    static constexpr float kEyeY = 106;        // altezza degli occhi sullo schermo
    static constexpr float kMouthY = 156;      // altezza della bocca
    static constexpr float kMouthStroke = 10;  // spessore della bocca
    static constexpr uint32_t kColor = 0xFFFFFF;
    static constexpr uint32_t kSleepAfterMs = 3 * 60 * 1000;  // si addormenta dopo 3 minuti

    struct Eye {
        float w = kEyeW, h = kEyeH;
        float dy = 0;
        float lid = 0;     // palpebra superiore: 0 aperta, 1 chiusa
        float tilt = 0;    // px: >0 arrabbiato, <0 triste
        float smile = 0;   // taglio curvo dal basso, occhio che ride: 0..1
    };
    struct Pose {
        Eye l, r;
        float gaze_x = 0, gaze_y = 0;
        float mw = 44;     // larghezza bocca
        float curve = 9;   // px: >0 sorriso, <0 broncio
        float open = 0;    // px: apertura della bocca
        float skew = 0;    // px: >0 angolo destro piu alto
        float wave = 0;    // px: bocca ondulata
        float mdy = 0;
    };

    explicit RobotFace(lv_obj_t* parent) {
        obj_ = lv_obj_create(parent);
        lv_obj_remove_style_all(obj_);
        lv_obj_set_size(obj_, LV_HOR_RES, LV_VER_RES);
        lv_obj_remove_flag(obj_, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_flag(obj_, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(obj_, OnDraw, LV_EVENT_DRAW_MAIN, this);
        last_activity_ = lv_tick_get();
        next_blink_ = last_activity_ + 2000;
        next_gaze_ = last_activity_ + 3000;
        SetEmotion("neutral");
        cur_ = target_;
    }

    lv_obj_t* obj() const { return obj_; }

    void SetHidden(bool hidden) {
        if (hidden) {
            lv_obj_add_flag(obj_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_remove_flag(obj_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    // Restituisce false se il nome non e' un'emozione conosciuta (mostra "neutral").
    bool SetEmotion(const char* name) {
        Pose p;
        bool heart = false, tears = false, known = true;
        auto is = [name](const char* s) { return name != nullptr && strcmp(name, s) == 0; };
        auto both = [&p](Eye e) { p.l = p.r = e; };

        if (is("neutral")) {
        } else if (is("happy")) {
            both({60, 74, 0, 0, 0, 0.42f});
            p.mw = 60; p.curve = 17;
        } else if (is("laughing") || is("funny")) {
            both({64, 62, 4, 0, 0, 0.60f});
            p.mw = 58; p.curve = 8; p.open = 30;
        } else if (is("delicious")) {
            both({62, 64, 2, 0, 0, 0.56f});
            p.mw = 52; p.curve = 12; p.open = 12;
        } else if (is("sad")) {
            both({54, 72, 6, 0.20f, -22, 0});
            p.mw = 42; p.curve = -13; p.mdy = 6;
        } else if (is("crying")) {
            both({54, 66, 4, 0.26f, -24, 0});
            p.mw = 44; p.curve = -15; p.mdy = 6; tears = true;
        } else if (is("angry")) {
            both({58, 74, 2, 0.26f, 26, 0});
            p.mw = 42; p.curve = -9; p.mdy = 4;
        } else if (is("loving")) {
            both({76, 72, 0, 0, 0, 0}); heart = true;
            p.mw = 50; p.curve = 14; p.mdy = 6;
        } else if (is("kissy")) {
            p.l = {58, 62, 4, 0, 0, 0.58f}; p.r = {56, 78, 0, 0, 0, 0};
            p.mw = 18; p.curve = 0; p.open = 7;
        } else if (is("embarrassed")) {
            both({52, 58, 6, 0.10f, -12, 0});
            p.gaze_x = -14; p.gaze_y = 8; p.mw = 40; p.curve = 0; p.wave = 4;
        } else if (is("surprised")) {
            both({64, 98, -8, 0, 0, 0});
            p.mw = 26; p.curve = 0; p.open = 18; p.mdy = 8;
        } else if (is("shocked")) {
            both({70, 106, -10, 0, 0, 0});
            p.mw = 38; p.curve = 0; p.open = 30; p.mdy = 8;
        } else if (is("thinking")) {
            p.l = {54, 66, 0, 0.12f, 0, 0}; p.r = {54, 80, -6, 0, 0, 0};
            p.gaze_x = 18; p.gaze_y = -16; p.mw = 28; p.curve = 0; p.skew = 5;
        } else if (is("confused")) {
            p.l = {58, 90, -4, 0, 0, 0}; p.r = {50, 58, 6, 0.14f, 8, 0};
            p.mw = 44; p.curve = 0; p.wave = 5;
        } else if (is("winking")) {
            p.r = {62, 10, 8, 0, 0, 0};
            p.mw = 54; p.curve = 14; p.skew = 6;
        } else if (is("cool")) {
            both({64, 72, 0, 0.42f, 0, 0});
            p.mw = 48; p.curve = 7; p.skew = 9;
        } else if (is("confident")) {
            both({58, 78, 0, 0.22f, 10, 0});
            p.mw = 54; p.curve = 12; p.skew = 7;
        } else if (is("relaxed")) {
            both({62, 48, 8, 0, 0, 0.72f});
            p.mw = 48; p.curve = 12;
        } else if (is("sleepy")) {
            both({60, 9, 20, 0, 0, 0});
            p.mw = 22; p.curve = 4; p.mdy = 6;
        } else if (is("silly")) {
            p.l = {64, 96, -6, 0, 0, 0}; p.r = {50, 54, 8, 0, 0, 0};
            p.mw = 52; p.curve = 9; p.open = 16; p.skew = 6;
        } else if (is("cancel") || is("warning") || is("cloud_off")) {
            // Avvisi di sistema: faccia perplessa, il testo resta nella barra in basso.
            return SetEmotion("confused");
        } else {
            known = false;
        }
        target_ = p;
        heart_ = heart;
        tears_ = tears;
        sleepy_ = is("sleepy");
        is_neutral_ = is("neutral") || !known;
        last_activity_ = lv_tick_get();
        if (sleeping_) sleeping_ = false;
        dirty_ = true;
        return known;
    }

    void SetMode(Mode mode) {
        if (mode == mode_) return;
        mode_ = mode;
        last_activity_ = lv_tick_get();
        sleeping_ = false;
    }

    // voice: l'utente sta parlando. level: volume (0..1) dell'audio in uscita.
    void Tick(bool voice, float level) {
        const uint32_t now = lv_tick_get();
        const float dt = std::min(100u, (unsigned)(now - last_tick_)) / 33.0f;
        last_tick_ = now;

        if (mode_ != Mode::kIdle) last_activity_ = now;
        if (mode_ == Mode::kIdle && is_neutral_ && now - last_activity_ > kSleepAfterMs) {
            sleeping_ = true;
        }

        Pose t = target_;
        const bool closed = sleepy_ || sleeping_ || heart_;
        if (sleeping_) {
            t.l = t.r = {60, 9, 20, 0, 0, 0};
            t.mw = 22; t.curve = 4; t.mdy = 6 + 2 * std::sin(now / 900.0f);
        } else if (mode_ == Mode::kIdle && is_neutral_) {
            // A riposo ogni tanto si guarda intorno.
            if ((int32_t)(now - next_gaze_) >= 0) {
                const bool center = idle_gx_ != 0 || idle_gy_ != 0;
                idle_gx_ = center ? 0 : (float)Rand(-18, 18);
                idle_gy_ = center ? 0 : (float)Rand(-8, 8);
                next_gaze_ = now + (center ? Rand(2500, 6000) : Rand(700, 1600));
            }
            t.gaze_x += idle_gx_;
            t.gaze_y += idle_gy_;
        } else if (mode_ == Mode::kListening && is_neutral_) {
            // Ascolta: occhi attenti, che si allargano quando sente la voce.
            const float k = voice ? 1.13f : 1.04f;
            t.l.h *= k; t.r.h *= k;
            t.l.w *= voice ? 1.06f : 1; t.r.w *= voice ? 1.06f : 1;
            t.mw = 30; t.curve = 6;
        } else if (mode_ == Mode::kThinking && is_neutral_) {
            t.gaze_x = 16 * std::sin(now / 420.0f);
            t.gaze_y = -14;
            t.mw = 24; t.curve = 0;
        }

        // Labiale: la bocca segue il volume reale della voce.
        level = std::clamp(level, 0.0f, 1.0f);
        level_ += (level - level_) * (level > level_ ? 0.65f : 0.35f);
        if (level_ < 0.02f) level_ = 0;
        if (mode_ == Mode::kSpeaking) {
            t.open = std::max(t.open * 0.35f, 0.0f) + level_ * 38;
            t.mw = t.mw * (1 - 0.18f * level_) + 4;
            t.curve *= 1 - 0.5f * level_;
        }

        // Battito delle palpebre, con un doppio battito ogni tanto.
        if (!closed && (int32_t)(now - next_blink_) >= 0) {
            blink_start_ = now;
            next_blink_ = now + (Rand(0, 5) == 0 ? 260 : Rand(2200, 5500));
        }
        float blink = 1;
        const uint32_t b = now - blink_start_;
        if (blink_start_ != 0 && b < 180 && !closed) {
            blink = std::fabs(1 - b / 90.0f);
        }

        const float k = 1 - std::pow(0.68f, dt);
        const float km = 1 - std::pow(0.42f, dt);  // la bocca e' piu rapida
        Blend(cur_.l, t.l, k);
        Blend(cur_.r, t.r, k);
        cur_.gaze_x += (t.gaze_x - cur_.gaze_x) * k;
        cur_.gaze_y += (t.gaze_y - cur_.gaze_y) * k;
        cur_.mw += (t.mw - cur_.mw) * km;
        cur_.curve += (t.curve - cur_.curve) * km;
        cur_.open += (t.open - cur_.open) * km;
        cur_.skew += (t.skew - cur_.skew) * k;
        cur_.wave += (t.wave - cur_.wave) * k;
        cur_.mdy += (t.mdy - cur_.mdy) * k;
        blink_ = blink;
        tear_ = tears_ ? (now % 1400) / 1400.0f : -1;

        Refresh();
    }

private:
    // Quello che viene disegnato, gia' arrotondato ai pixel: se non cambia, non si ridisegna.
    struct EyeDraw {
        int cx, cy, w, h, lid, tilt, smile, tear;
        bool heart;
        bool operator==(const EyeDraw& o) const {
            return cx == o.cx && cy == o.cy && w == o.w && h == o.h && lid == o.lid &&
                   tilt == o.tilt && smile == o.smile && tear == o.tear && heart == o.heart;
        }
    };
    struct MouthDraw {
        int cx, cy, w, curve, open, skew, wave;
        bool operator==(const MouthDraw& o) const {
            return cx == o.cx && cy == o.cy && w == o.w && curve == o.curve && open == o.open &&
                   skew == o.skew && wave == o.wave;
        }
    };

    static int Round(float v) { return (int)std::lround(v); }
    static int Rand(int lo, int hi) { return (int)lv_rand(0, hi - lo) + lo; }

    static void Blend(Eye& c, const Eye& t, float k) {
        c.w += (t.w - c.w) * k;
        c.h += (t.h - c.h) * k;
        c.dy += (t.dy - c.dy) * k;
        c.lid += (t.lid - c.lid) * k;
        c.tilt += (t.tilt - c.tilt) * k;
        c.smile += (t.smile - c.smile) * k;
    }

    EyeDraw MakeEye(const Eye& e, int side) const {
        EyeDraw d;
        d.cx = Round(LV_HOR_RES / 2 + side * kEyeGap + cur_.gaze_x);
        d.w = Round(e.w);
        const float full = e.h;
        const float h = std::max(8.0f, full * blink_);
        d.cy = Round(kEyeY + e.dy + cur_.gaze_y);
        d.h = Round(h);
        d.lid = Round(e.lid * h);
        d.tilt = Round(e.tilt * h / std::max(1.0f, full));
        d.smile = Round(e.smile * h);
        d.tear = tear_ < 0 ? -1 : Round(std::fmod(tear_ + (side > 0 ? 0.45f : 0), 1.0f) * 56);
        d.heart = heart_;
        return d;
    }

    static lv_area_t Box(const EyeDraw& d) {
        lv_area_t a = {d.cx - d.w / 2 - 6, d.cy - d.h / 2 - 6, d.cx + d.w / 2 + 6,
                       d.cy + d.h / 2 + 6};
        if (d.tear >= 0) a.y2 += 68;
        return a;
    }
    static lv_area_t Box(const MouthDraw& d) {
        const int m = (int)kMouthStroke / 2 + 3 + std::abs(d.curve) + std::abs(d.skew) + d.wave;
        return {d.cx - d.w / 2 - 8, d.cy - m, d.cx + d.w / 2 + 8, d.cy + m + d.open};
    }

    template <typename T>
    void Update(T& shown, const T& next) {
        if (!dirty_ && shown == next) return;
        lv_area_t a = Box(shown), b = Box(next);
        shown = next;
        lv_obj_invalidate_area(obj_, &a);
        lv_obj_invalidate_area(obj_, &b);
    }

    void Refresh() {
        Update(eye_[0], MakeEye(cur_.l, -1));
        Update(eye_[1], MakeEye(cur_.r, 1));
        MouthDraw m;
        m.cx = Round(LV_HOR_RES / 2 + cur_.gaze_x * 0.5f);
        m.cy = Round(kMouthY + cur_.mdy + cur_.gaze_y * 0.5f);
        m.w = Round(cur_.mw);
        m.curve = Round(cur_.curve);
        m.open = Round(cur_.open);
        m.skew = Round(cur_.skew);
        m.wave = Round(cur_.wave);
        if (dirty_ || !(mouth_ == m)) {
            Update(mouth_, m);
            RenderMouth();
        }
        dirty_ = false;
    }

    static void Rect(lv_layer_t* layer, int x1, int y1, int x2, int y2, int radius,
                     lv_color_t color) {
        lv_draw_rect_dsc_t dsc;
        lv_draw_rect_dsc_init(&dsc);
        dsc.bg_color = color;
        dsc.radius = radius;
        lv_area_t a = {x1, y1, x2, y2};
        lv_draw_rect(layer, &dsc, &a);
    }

    static void Line(lv_layer_t* layer, float x1, float y1, float x2, float y2, int width,
                     lv_color_t color, bool round) {
        lv_draw_line_dsc_t dsc;
        lv_draw_line_dsc_init(&dsc);
        dsc.color = color;
        dsc.width = width;
        dsc.round_start = round;
        dsc.round_end = round;
        dsc.p1.x = (lv_value_precise_t)x1;
        dsc.p1.y = (lv_value_precise_t)y1;
        dsc.p2.x = (lv_value_precise_t)x2;
        dsc.p2.y = (lv_value_precise_t)y2;
        lv_draw_line(layer, &dsc);
    }

    static void DrawEye(lv_layer_t* layer, const EyeDraw& d, int side) {
        const lv_color_t fg = lv_color_hex(kColor), bg = lv_color_black();
        const int x1 = d.cx - d.w / 2, x2 = x1 + d.w - 1;
        const int y1 = d.cy - d.h / 2, y2 = y1 + d.h - 1;

        if (d.heart && d.h > 24) {
            // Cuore: due cerchi e un triangolo.
            const int r = d.w * 27 / 100;
            const int ly = y1 + r;
            Rect(layer, d.cx - 2 * r, ly - r, d.cx, ly + r, LV_RADIUS_CIRCLE, fg);
            Rect(layer, d.cx, ly - r, d.cx + 2 * r, ly + r, LV_RADIUS_CIRCLE, fg);
            lv_draw_triangle_dsc_t t;
            lv_draw_triangle_dsc_init(&t);
            t.color = fg;
            const int off = r * 70 / 100;
            t.p[0].x = d.cx - r - off; t.p[0].y = ly + off;
            t.p[1].x = d.cx + r + off; t.p[1].y = ly + off;
            t.p[2].x = d.cx;           t.p[2].y = ly + off + r + off + 3;
            lv_draw_triangle(layer, &t);
            Rect(layer, d.cx - off, ly - off / 3, d.cx + off, ly + off + 1, 0, fg);
            return;
        }

        const int radius = std::min({(int)kEyeRadius, d.w / 2, d.h / 2});
        Rect(layer, x1, y1, x2, y2, radius, fg);

        if (d.smile > 1) {
            const int r = d.w * 80 / 100;
            const int top = y2 - d.smile;
            Rect(layer, d.cx - r, top, d.cx + r, top + 2 * r, LV_RADIUS_CIRCLE, bg);
        }
        if (d.lid > 1 || std::abs(d.tilt) > 1) {
            // Palpebra: una linea nera molto spessa il cui bordo inferiore taglia l'occhio.
            const int width = 70;
            const float inner = d.tilt / 2.0f;  // lato verso il naso piu basso se tilt > 0
            const float yl = y1 + d.lid + (side < 0 ? -inner : inner);
            const float yr = y1 + d.lid + (side < 0 ? inner : -inner);
            const float slope = (yr - yl) / d.w;
            const float len = std::sqrt(1 + slope * slope);
            const float nx = slope / len * width / 2, ny = -1 / len * width / 2;
            const float ext = 14;
            Line(layer, x1 - ext + nx, yl - ext * slope + ny, x2 + ext + nx,
                 yr + ext * slope + ny, width, bg, false);
        }
        if (d.tear >= 0) {
            const int ty = y2 + 4 + d.tear;
            const int tx = d.cx + side * d.w / 5;
            Rect(layer, tx - 5, ty - 4, tx + 5, ty + 8, LV_RADIUS_CIRCLE, fg);
        }
    }

    // Disegna la bocca in una piccola maschera con bordi sfumati (A8), una volta per variazione.
    void RenderMouth() {
        const MouthDraw& d = mouth_;
        const lv_area_t box = Box(d);
        const int w = std::min<int>(box.x2 - box.x1 + 1, kMaskW);
        const int h = std::min<int>(box.y2 - box.y1 + 1, kMaskH);
        const float r = kMouthStroke / 2;
        const float half = std::max(0.5f, d.w / 2.0f - r);
        // Contorno superiore e inferiore della bocca, campionati ogni mezzo pixel.
        const int n = std::min((int)std::ceil(half * 4), kMaskW * 2 - 1);
        for (int i = 0; i <= n; i++) {
            const float u = -1 + 2.0f * i / n;  // da -1 (sinistra) a 1 (destra)
            const float y = d.cy + d.curve * (0.5f - u * u) - d.skew * 0.5f * u +
                            d.wave * std::sin(u * 6.3f);
            top_[i] = y;
            bottom_[i] = y + d.open * std::sqrt(std::max(0.0f, 1 - u * u));
        }
        // Ogni colonna e' coperta da un "pennello" rotondo che scorre sul contorno.
        constexpr int kSub = 3;
        for (int x = 0; x < w; x++) {
            float lo[kSub], hi[kSub];
            for (int k = 0; k < kSub; k++) {
                const float px = box.x1 + x + (k + 0.5f) / kSub - (d.cx - half);
                const float to_index = n / (2 * half);
                const int i1 = std::max(0, (int)std::ceil((px - r) * to_index));
                const int i2 = std::min(n, (int)std::floor((px + r) * to_index));
                lo[k] = 1e6f;
                hi[k] = -1e6f;
                for (int i = i1; i <= i2; i++) {
                    const float dx = i / to_index - px;
                    const float dy = std::sqrt(std::max(0.0f, r * r - dx * dx));
                    lo[k] = std::min(lo[k], top_[i] - dy);
                    hi[k] = std::max(hi[k], bottom_[i] + dy);
                }
            }
            for (int y = 0; y < h; y++) {
                const float py = box.y1 + y;
                float cover = 0;
                for (int k = 0; k < kSub; k++) {
                    cover += std::max(0.0f, std::min(py + 1, hi[k]) - std::max(py, lo[k]));
                }
                mask_[y * w + x] = (uint8_t)(cover * 255 / kSub);
            }
        }
        lv_image_cache_drop(&mask_dsc_);
        mask_dsc_.header.magic = LV_IMAGE_HEADER_MAGIC;
        mask_dsc_.header.cf = LV_COLOR_FORMAT_A8;
        mask_dsc_.header.w = w;
        mask_dsc_.header.h = h;
        mask_dsc_.header.stride = w;
        mask_dsc_.data_size = w * h;
        mask_dsc_.data = mask_;
    }

    void DrawMouth(lv_layer_t* layer) {
        lv_draw_image_dsc_t dsc;
        lv_draw_image_dsc_init(&dsc);
        dsc.src = &mask_dsc_;
        dsc.recolor = lv_color_hex(kColor);
        dsc.recolor_opa = LV_OPA_COVER;
        lv_area_t a = Box(mouth_);
        a.x2 = a.x1 + mask_dsc_.header.w - 1;
        a.y2 = a.y1 + mask_dsc_.header.h - 1;
        lv_draw_image(layer, &dsc, &a);
    }

    static bool Overlaps(const lv_area_t& a, const lv_area_t& b) {
        return a.x1 <= b.x2 && b.x1 <= a.x2 && a.y1 <= b.y2 && b.y1 <= a.y2;
    }

    static void OnDraw(lv_event_t* e) {
        auto* self = static_cast<RobotFace*>(lv_event_get_user_data(e));
        lv_layer_t* layer = lv_event_get_layer(e);
        const lv_area_t clip = layer->_clip_area;
        if (Overlaps(clip, Box(self->eye_[0]))) DrawEye(layer, self->eye_[0], -1);
        if (Overlaps(clip, Box(self->eye_[1]))) DrawEye(layer, self->eye_[1], 1);
        if (Overlaps(clip, Box(self->mouth_))) self->DrawMouth(layer);
    }

    lv_obj_t* obj_ = nullptr;
    Pose target_, cur_;
    EyeDraw eye_[2] = {};
    MouthDraw mouth_ = {};
    static constexpr int kMaskW = 112, kMaskH = 128;
    uint8_t mask_[kMaskW * kMaskH] = {};
    float top_[kMaskW * 2] = {}, bottom_[kMaskW * 2] = {};
    lv_image_dsc_t mask_dsc_ = {};
    Mode mode_ = Mode::kIdle;
    bool dirty_ = true, heart_ = false, tears_ = false, sleepy_ = false;
    bool sleeping_ = false, is_neutral_ = true;
    float idle_gx_ = 0, idle_gy_ = 0, level_ = 0, blink_ = 1, tear_ = -1;
    uint32_t last_tick_ = 0, last_activity_ = 0, next_blink_ = 0, next_gaze_ = 0;
    uint32_t blink_start_ = 0;
};

#endif  // ROBOT_FACE_H
