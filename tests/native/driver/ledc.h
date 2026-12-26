#pragma once
using ledc_mode_t = int;
using ledc_timer_t = int;
using ledc_timer_bit_t = int;
using ledc_channel_t = int;
enum { LEDC_CHANNEL_0, LEDC_CHANNEL_1, LEDC_CHANNEL_2, LEDC_CHANNEL_3, LEDC_CHANNEL_4 };
enum { LEDC_TIMER_10_BIT = 10, LEDC_TIMER_11_BIT, LEDC_TIMER_12_BIT, LEDC_TIMER_13_BIT, LEDC_TIMER_14_BIT };
constexpr int LEDC_HIGH_SPEED_MODE = 0, LEDC_TIMER_0 = 0, LEDC_AUTO_CLK = 0, LEDC_INTR_DISABLE = 0, ESP_OK = 0;
struct ledc_timer_config_t { int speed_mode, duty_resolution, timer_num, freq_hz, clk_cfg; };
struct ledc_channel_config_t {
    int gpio_num, speed_mode, channel, intr_type, timer_sel, duty, hpoint;
    struct { int output_invert; } flags;
};
inline ledc_timer_config_t selectedTimer{};
inline int ledc_timer_config(ledc_timer_config_t* timer) { selectedTimer = *timer; return ESP_OK; }
inline ledc_channel_config_t selectedChannels[5]{};
inline int ledc_channel_config(ledc_channel_config_t* c) {
    selectedChannels[c->channel] = *c;
    return ESP_OK;
}
inline void ledc_stop(int, int, int) {}
inline int ledc_set_duty(int, int channel, int duty) { selectedChannels[channel].duty = duty; return ESP_OK; }
inline void ledc_set_duty_with_hpoint(int, int channel, int duty, int phase) {
    selectedChannels[channel].duty = duty;
    selectedChannels[channel].hpoint = phase;
}
inline int ledc_update_duty(int, int) { return ESP_OK; }
