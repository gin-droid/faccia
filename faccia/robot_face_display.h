// Collega la faccia al firmware XiaoZhi: emozioni dal server, stato e volume della voce.
#ifndef ROBOT_FACE_DISPLAY_H
#define ROBOT_FACE_DISPLAY_H

#include <atomic>
#include <cstdlib>
#include <memory>
#include <vector>

#include "application.h"
#include "codecs/es8311_audio_codec.h"
#include "display/lcd_display.h"
#include "lvgl_theme.h"
#include "robot_face.h"

// Volume (0..1000) dell'audio che sta uscendo dall'altoparlante; -1 = nessun dato nuovo.
inline std::atomic<int> g_voice_level{-1};

// Codec audio originale, che in piu' misura il volume ogni 20 ms per muovere la bocca.
class LipSyncAudioCodec : public Es8311AudioCodec {
public:
    using Es8311AudioCodec::Es8311AudioCodec;

    void OutputData(std::vector<int16_t>& data) override {
        const size_t step = output_sample_rate() / 50;
        for (size_t pos = 0; pos < data.size(); pos += step) {
            const size_t end = std::min(pos + step, data.size());
            int64_t sum = 0;
            for (size_t i = pos; i < end; i++) sum += std::abs((int)data[i]);
            // Media di circa 5000 = voce piena.
            const int level = (int)(sum / (int64_t)(end - pos)) * 1000 / 5000;
            g_voice_level.store(level > 1000 ? 1000 : level, std::memory_order_relaxed);
            chunk_.assign(data.begin() + pos, data.begin() + end);
            Es8311AudioCodec::OutputData(chunk_);
        }
    }

private:
    std::vector<int16_t> chunk_;
};

class RobotFaceDisplay : public SpiLcdDisplay {
public:
    using SpiLcdDisplay::SpiLcdDisplay;

    void SetupUI() override {
        if (setup_ui_called_) return;
        // Sempre tema scuro: la faccia e' bianca su nero.
        if (auto* dark = LvglThemeManager::GetInstance().GetTheme("dark")) {
            current_theme_ = dark;
        }
        SpiLcdDisplay::SetupUI();
        DisplayLockGuard lock(this);
        lv_obj_add_flag(emoji_box_, LV_OBJ_FLAG_HIDDEN);
        face_ = std::make_unique<RobotFace>(lv_screen_active());
        // Sotto le barre di stato e dei sottotitoli, sopra lo sfondo.
        lv_obj_move_to_index(face_->obj(), lv_obj_get_index(emoji_box_));
        timer_ = lv_timer_create(OnTimer, 33, this);
    }

    bool SetEmotion(const char* emotion) override {
        DisplayLockGuard lock(this);
        return face_ != nullptr && face_->SetEmotion(emotion);
    }

    void SetTheme(Theme* theme) override {
        auto* dark = LvglThemeManager::GetInstance().GetTheme("dark");
        SpiLcdDisplay::SetTheme(dark != nullptr ? dark : theme);
    }

    void SetPreviewImage(std::unique_ptr<LvglImage> image) override {
        const bool showing = image != nullptr;
        SpiLcdDisplay::SetPreviewImage(std::move(image));
        DisplayLockGuard lock(this);
        if (emoji_box_ != nullptr) lv_obj_add_flag(emoji_box_, LV_OBJ_FLAG_HIDDEN);
        if (face_) face_->SetHidden(showing);
    }

private:
    static void OnTimer(lv_timer_t* timer) {
        static_cast<RobotFaceDisplay*>(lv_timer_get_user_data(timer))->Tick();
    }

    void Tick() {
        auto& app = Application::GetInstance();
        auto mode = RobotFace::Mode::kIdle;
        switch (app.GetDeviceState()) {
            case kDeviceStateListening: mode = RobotFace::Mode::kListening; break;
            case kDeviceStateSpeaking:
            case kDeviceStateNotifying: mode = RobotFace::Mode::kSpeaking; break;
            case kDeviceStateConnecting:
            case kDeviceStateActivating:
            case kDeviceStateUpgrading: mode = RobotFace::Mode::kThinking; break;
            default: break;
        }
        face_->SetMode(mode);

        const int fresh = g_voice_level.exchange(-1, std::memory_order_relaxed);
        if (fresh >= 0) {
            level_ = fresh;
            stale_ = 0;
        } else if (++stale_ > 3) {
            level_ = 0;  // audio finito: chiudi la bocca
        }
        face_->Tick(app.IsVoiceDetected(), level_ / 1000.0f);
    }

    std::unique_ptr<RobotFace> face_;
    lv_timer_t* timer_ = nullptr;
    int level_ = 0;
    int stale_ = 0;
};

#endif  // ROBOT_FACE_DISPLAY_H
