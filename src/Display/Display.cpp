#include <Display/Display.h>
#include "ui.h"
#include <DataObjects/WeatherData.h>
#include <lvgl.h>
#include "display.hpp"

static LGFX tft;

static const uint16_t screenWidth = 480;
static const uint16_t screenHeight = 320;

static lv_disp_draw_buf_t draw_buf;
static lv_color_t buf[screenWidth * 10];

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
}


void setWeatherData(WeatherData weatherData) {

    lv_label_set_text(ui_tempIns, ("TEMP: " + String(weatherData.temperatureIn) + "°C").c_str());
    lv_label_set_text(ui_humIns, ("HUMIDITY: " + String(weatherData.humidityIn) + "%").c_str());
    lv_label_set_text(ui_pressureIns, ("PRESSURE: " + String(weatherData.pressureIn) + " hPa").c_str());
    lv_label_set_text(ui_coIns, ("CO: " + String(weatherData.coIns) + " ppm").c_str());
    lv_label_set_text(ui_co2Ins, ("CO2: " + String(weatherData.co2Ins) + " ppm").c_str());

    lv_label_set_text(ui_tempOut, ("TEMP: " + String(weatherData.temperatureOut) + "°C").c_str());
    lv_label_set_text(ui_feelsLikeOut, ("FEELS LIKE: " + String(weatherData.feelsLikeOut) + "°C").c_str());
    lv_label_set_text(ui_uvOut, ("UV: " + String(weatherData.uvOut)).c_str());
    lv_label_set_text(ui_weatherOut, weatherData.weatherOut.c_str());
    lv_label_set_text(ui_tMinOut, ("Tmin: " + String(weatherData.tempMinOut) + "°C").c_str());
    lv_label_set_text(ui_tMaxOut, ("Tmax: " + String(weatherData.tempMaxOut) + "°C").c_str());


}