// SenseCAP Indicator D1 の画面サイズと文言（実機と PC シミュレータで共用）
#pragma once

namespace board {

constexpr int SCREEN_WIDTH  = 480;
constexpr int SCREEN_HEIGHT = 480;
constexpr bool HAS_RTC = false;   // バッテリー付き RTC がないため、電源を切ると時刻は失われる

constexpr const char* SCHEDULE_FILE     = "/schedule.csv";
constexpr const char* READINGS_FILE     = "/readings.csv";   // 読み上げ用の読み仮名
constexpr const char* AP_NAME           = "SenseCAP_Setup";
constexpr const char* BOOT_TITLE        = "スケジュール";
constexpr const char* CLOCK_NAME        = "時計";
constexpr const char* CLOCK_FAIL_DETAIL = "初期化失敗";
constexpr const char* CLOCK_FALLBACK    = "手動設定を使用";
constexpr const char* NTP_OK_DETAIL     = "同期済み";
constexpr const char* STANDALONE_DESC   = "時刻を手動で設定";
constexpr const char* TIME_OK_LABEL     = "この時刻に設定";

}  // namespace board
