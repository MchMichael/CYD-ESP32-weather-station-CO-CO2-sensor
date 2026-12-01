#include <Display/Display.h>
#include "ui.h"
#include <DataObjects/WeatherData.h>
#include <lvgl.h>
#include "display.hpp"
#include <cstdio>

static LGFX tft;

static const uint16_t screenWidth = 480;
static const uint16_t screenHeight = 320;

static lv_disp_draw_buf_t draw_buf;
static lv_color_t buf[screenWidth * 10];

// New widgets this feature adds, parented onto the SquareLine-generated
// ui_Screen1 rather than editing the generated ui.c/ui.h files directly.
static lv_obj_t* dangerBanner = nullptr;    // FR-003/004/004a "which gas triggered"
static lv_obj_t* dualAlertBanner = nullptr; // FR-017
static lv_obj_t* silenceBtn = nullptr;      // FR-007/SC-005

static volatile bool silenceRequested = false;

namespace {

// Black screen, white text everywhere; color is reserved for status only
// (orange = elevated, red = danger).
const lv_color_t kColorText = lv_color_hex(0xFFFFFF);
const lv_color_t kColorElevated = lv_color_hex(0xF39C12);
const lv_color_t kColorDanger = lv_color_hex(0xE74C3C);

void onSilenceButtonClicked(lv_event_t* e) {
    (void)e;
    silenceRequested = true;
}

lv_color_t colorForLevel(SeverityLevel level) {
    switch (level) {
        case SeverityLevel::NORMAL:   return kColorText;
        case SeverityLevel::ELEVATED: return kColorElevated;
        case SeverityLevel::DANGER:   return kColorDanger;
    }
    return kColorText;
}

// FR-009 (continuous reading + severity), FR-010/016a (sensor fault, incl.
// the pre-first-reading boot window), FR-011 (CO2 warm-up).
void applyGasLabel(lv_obj_t* label, const char* gasName, const GasReading& reading) {
    char buf[48];
    if (reading.status == SensorStatus::FAULT) {
        snprintf(buf, sizeof(buf), "%s: SENSOR FAULT", gasName);
        lv_obj_set_style_text_color(label, kColorText, 0);
    } else if (reading.status == SensorStatus::WARMING_UP) {
        snprintf(buf, sizeof(buf), "%s: WARMING UP", gasName);
        lv_obj_set_style_text_color(label, kColorText, 0);
    } else {
        snprintf(buf, sizeof(buf), "%s: %.1f ppm", gasName, static_cast<double>(reading.ppm));
        lv_obj_set_style_text_color(label, colorForLevel(reading.level), 0);
    }
    lv_label_set_text(label, buf);
}

void createAlarmUi() {
    dangerBanner = lv_label_create(ui_Screen1);
    lv_obj_set_style_text_color(dangerBanner, kColorText, 0);
    lv_obj_set_style_bg_color(dangerBanner, kColorDanger, 0);
    lv_obj_set_style_bg_opa(dangerBanner, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(dangerBanner, 6, 0);
    lv_obj_align(dangerBanner, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_add_flag(dangerBanner, LV_OBJ_FLAG_HIDDEN);

    dualAlertBanner = lv_label_create(ui_Screen1);
    lv_obj_set_style_text_color(dualAlertBanner, kColorText, 0);
    lv_obj_set_style_bg_color(dualAlertBanner, kColorElevated, 0);
    lv_obj_set_style_bg_opa(dualAlertBanner, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(dualAlertBanner, 6, 0);
    lv_obj_align(dualAlertBanner, LV_ALIGN_TOP_MID, 0, 34);
    lv_obj_add_flag(dualAlertBanner, LV_OBJ_FLAG_HIDDEN);

    // Under the INSIDE column, next to the gas readings; bottom-middle would
    // cover the 7-row OUTSIDE column's last line.
    constexpr lv_coord_t kInsideColumnCenterX = 130; // ui_Container2 in ui_Screen1.c
    constexpr lv_coord_t kSilenceBtnWidth = 120;
    constexpr lv_coord_t kSilenceBtnHeight = 50;
    silenceBtn = lv_btn_create(ui_Screen1);
    lv_obj_set_size(silenceBtn, kSilenceBtnWidth, kSilenceBtnHeight);
    lv_obj_align(silenceBtn, LV_ALIGN_BOTTOM_LEFT, kInsideColumnCenterX - kSilenceBtnWidth / 2, -10);
    // Neutral black/white button (not the theme's blue).
    lv_obj_set_style_bg_color(silenceBtn, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_color(silenceBtn, lv_color_hex(0x404040), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(silenceBtn, kColorText, 0);
    lv_obj_set_style_border_width(silenceBtn, 2, 0);
    lv_obj_set_style_shadow_width(silenceBtn, 0, 0);
    lv_obj_add_event_cb(silenceBtn, onSilenceButtonClicked, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* silenceLabel = lv_label_create(silenceBtn);
    lv_label_set_text(silenceLabel, "SILENCE");
    lv_obj_set_style_text_color(silenceLabel, kColorText, 0);
    lv_obj_center(silenceLabel);
    // Shown only while there is something to silence (setSilenceButtonVisible).
    lv_obj_add_flag(silenceBtn, LV_OBJ_FLAG_HIDDEN);
}

} // namespace

void my_disp_flush(lv_disp_drv_t *disp, const lv_area_t *area, lv_color_t *color_p) {
    uint16_t c;
    tft.startWrite();
    tft.setAddrWindow(area->x1, area->y1,
                        area->x2 - area->x1 + 1,
                        area->y2 - area->y1 + 1);

    for (int y = area->y1; y <= area->y2; y++) {
        for (int x = area->x1; x <= area->x2; x++) {
        c = color_p->full;
        tft.writeColor(c, 1);
        color_p++;
        }
    }

    tft.endWrite();
    lv_disp_flush_ready(disp);
}

// FR-007/SC-005: without a registered input device LVGL never sees touches,
// so the SILENCE button could not be pressed. LovyanGFX's getTouch() already
// applies the XPT2046 calibration (display.hpp) and the screen rotation.
void my_touch_read(lv_indev_drv_t* drv, lv_indev_data_t* data) {
    (void)drv;
    uint16_t x = 0, y = 0;
    if (tft.getTouch(&x, &y)) {
        data->state = LV_INDEV_STATE_PR;
        data->point.x = x;
        data->point.y = y;
    } else {
        data->state = LV_INDEV_STATE_REL;
    }
}

void display_init() {
    lv_init();

     tft.init();
     tft.setRotation(1); // 1 or 3 depends on usb orientation
     tft.fillScreen(TFT_BLACK);

     lv_disp_draw_buf_init(&draw_buf, buf, NULL, screenWidth * 10);

     static lv_disp_drv_t disp_drv;
     lv_disp_drv_init(&disp_drv);
     disp_drv.hor_res = screenWidth;
     disp_drv.ver_res = screenHeight;
     disp_drv.flush_cb = my_disp_flush;
     disp_drv.draw_buf = &draw_buf;
     lv_disp_drv_register(&disp_drv);

     static lv_indev_drv_t indev_drv;
     lv_indev_drv_init(&indev_drv);
     indev_drv.type = LV_INDEV_TYPE_POINTER;
     indev_drv.read_cb = my_touch_read;
     lv_indev_drv_register(&indev_drv);

     ui_init();
     createAlarmUi();
}


namespace {
void setLabelf(lv_obj_t* label, const char* fmt, double value) {
    char buf[32];
    snprintf(buf, sizeof(buf), fmt, value);
    lv_label_set_text(label, buf);
}
} // namespace

void setWeatherData(const WeatherData& weatherData) {
    setLabelf(ui_tempIns, "TEMP: %.1f°C", weatherData.temperatureIn);
    setLabelf(ui_humIns, "HUMIDITY: %.0f%%", weatherData.humidityIn);
    setLabelf(ui_pressureIns, "PRESSURE: %.0f hPa", weatherData.pressureIn);

    setLabelf(ui_tempOut, "TEMP: %.0f°C", weatherData.temperatureOut);
    setLabelf(ui_feelsLikeOut, "FEELS LIKE: %.0f°C", weatherData.feelsLikeOut);
    setLabelf(ui_humOut, "HUMIDITY: %.0f%%", weatherData.humidityOut);
    setLabelf(ui_uvOut, "UV: %.0f", weatherData.uvOut);
    lv_label_set_text(ui_weatherOut, weatherData.weatherOut);
    setLabelf(ui_tMinOut, "Tmin: %.0f°C", weatherData.tempMinOut);
    setLabelf(ui_tMaxOut, "Tmax: %.0f°C", weatherData.tempMaxOut);

    // ui_coIns/ui_co2Ins are driven by setGasStatus(), not here.
}

void setGasStatus(const GasReading& co, const GasReading& co2) {
    applyGasLabel(ui_coIns, "CO", co);
    applyGasLabel(ui_co2Ins, "CO2", co2);

    const bool coConcern = co.status == SensorStatus::OK && co.level != SeverityLevel::NORMAL;
    const bool co2Concern = co2.status == SensorStatus::OK && co2.level != SeverityLevel::NORMAL;
    if (coConcern && co2Concern) {
        lv_label_set_text(dualAlertBanner, "CO AND CO2 BOTH ELEVATED");
        lv_obj_clear_flag(dualAlertBanner, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(dualAlertBanner, LV_OBJ_FLAG_HIDDEN);
    }
}

void setAlarmDisplay(const AlarmState& coState, const AlarmState& co2State) {
    const bool coActive = coState.phase != AlarmPhase::INACTIVE;
    const bool co2Active = co2State.phase != AlarmPhase::INACTIVE;

    if (!coActive && !co2Active) {
        lv_obj_add_flag(dangerBanner, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    const char* text = (coActive && co2Active) ? "DANGER: CO + CO2"
                        : coActive             ? "DANGER: CO"
                                                : "DANGER: CO2";
    lv_label_set_text(dangerBanner, text);
    lv_obj_clear_flag(dangerBanner, LV_OBJ_FLAG_HIDDEN);
}

void setSilenceButtonVisible(bool visible) {
    if (visible) {
        lv_obj_clear_flag(silenceBtn, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(silenceBtn, LV_OBJ_FLAG_HIDDEN);
    }
}

bool consumeSilenceRequest() {
    if (silenceRequested) {
        silenceRequested = false;
        return true;
    }
    return false;
}
