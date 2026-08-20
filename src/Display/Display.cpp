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

void onSilenceButtonClicked(lv_event_t* e) {
    (void)e;
    silenceRequested = true;
}

lv_color_t colorForLevel(SeverityLevel level) {
    switch (level) {
        case SeverityLevel::NORMAL:   return lv_color_hex(0x2ECC71); // green
        case SeverityLevel::ELEVATED: return lv_color_hex(0xF1C40F); // yellow
        case SeverityLevel::DANGER:   return lv_color_hex(0xE74C3C); // red
    }
    return lv_color_hex(0xFFFFFF);
}

// FR-009 (continuous reading + severity), FR-010/016a (sensor fault, incl.
// the pre-first-reading boot window), FR-011 (CO2 warm-up).
void applyGasLabel(lv_obj_t* label, const char* gasName, const GasReading& reading) {
    char buf[48];
    if (reading.status == SensorStatus::FAULT) {
        snprintf(buf, sizeof(buf), "%s: SENSOR FAULT", gasName);
        lv_obj_set_style_text_color(label, lv_color_hex(0x808080), 0); // gray
    } else if (reading.status == SensorStatus::WARMING_UP) {
        snprintf(buf, sizeof(buf), "%s: WARMING UP", gasName);
        lv_obj_set_style_text_color(label, lv_color_hex(0x3498DB), 0); // blue
    } else {
        snprintf(buf, sizeof(buf), "%s: %.1f ppm", gasName, static_cast<double>(reading.ppm));
        lv_obj_set_style_text_color(label, colorForLevel(reading.level), 0);
    }
    lv_label_set_text(label, buf);
}

void createAlarmUi() {
    dangerBanner = lv_label_create(ui_Screen1);
    lv_obj_set_style_text_color(dangerBanner, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_color(dangerBanner, lv_color_hex(0xE74C3C), 0);
    lv_obj_set_style_bg_opa(dangerBanner, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(dangerBanner, 6, 0);
    lv_obj_align(dangerBanner, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_add_flag(dangerBanner, LV_OBJ_FLAG_HIDDEN);

    dualAlertBanner = lv_label_create(ui_Screen1);
    lv_obj_set_style_text_color(dualAlertBanner, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_color(dualAlertBanner, lv_color_hex(0xF39C12), 0);
    lv_obj_set_style_bg_opa(dualAlertBanner, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(dualAlertBanner, 6, 0);
    lv_obj_align(dualAlertBanner, LV_ALIGN_TOP_MID, 0, 34);
    lv_obj_add_flag(dualAlertBanner, LV_OBJ_FLAG_HIDDEN);

    silenceBtn = lv_btn_create(ui_Screen1);
    lv_obj_set_size(silenceBtn, 120, 50);
    lv_obj_align(silenceBtn, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_add_event_cb(silenceBtn, onSilenceButtonClicked, LV_EVENT_CLICKED, nullptr);
    lv_obj_t* silenceLabel = lv_label_create(silenceBtn);
    lv_label_set_text(silenceLabel, "SILENCE");
    lv_obj_center(silenceLabel);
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

     ui_init();
     createAlarmUi();
}


void setWeatherData(WeatherData weatherData) {

    lv_label_set_text(ui_tempIns, ("TEMP: " + String(weatherData.temperatureIn) + "°C").c_str());
    lv_label_set_text(ui_humIns, ("HUMIDITY: " + String(weatherData.humidityIn) + "%").c_str());
    lv_label_set_text(ui_pressureIns, ("PRESSURE: " + String(weatherData.pressureIn) + " hPa").c_str());

    lv_label_set_text(ui_tempOut, ("TEMP: " + String(weatherData.temperatureOut) + "°C").c_str());
    lv_label_set_text(ui_feelsLikeOut, ("FEELS LIKE: " + String(weatherData.feelsLikeOut) + "°C").c_str());
    lv_label_set_text(ui_uvOut, ("UV: " + String(weatherData.uvOut)).c_str());
    lv_label_set_text(ui_weatherOut, weatherData.weatherOut.c_str());
    lv_label_set_text(ui_tMinOut, ("Tmin: " + String(weatherData.tempMinOut) + "°C").c_str());
    lv_label_set_text(ui_tMaxOut, ("Tmax: " + String(weatherData.tempMaxOut) + "°C").c_str());

    // ui_coIns/ui_co2Ins are now driven by setGasStatus() (FR-009), not here.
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

bool consumeSilenceRequest() {
    if (silenceRequested) {
        silenceRequested = false;
        return true;
    }
    return false;
}
