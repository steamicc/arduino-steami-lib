// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>

#include <cstdio>
#include <vector>

#include "SteamiSSD1327.h"
#include "Wire.h"
#include "driver_checks.h"

constexpr uint8_t ADDR = 0x3C;

SSD1327_I2C* display;

void setUp(void) {
    Wire = TwoWire();
    display = new SSD1327_I2C(128, 128, Wire, ADDR);
}

void tearDown(void) {
    delete display;
}

void test_ssd1327_i2c_begin_sends_init_sequence(void) {
    Wire.clearWrites();
    display->begin();
    TEST_ASSERT_TRUE(Wire.getWrites().size() > 0);
}

void test_ssd1327_i2c_show_sends_col_row_then_buffer(void) {
    Wire.clearWrites();
    display->show();
    auto writes = Wire.getWrites();
    TEST_ASSERT_TRUE(writes.size() > 0);
}

void test_ssd1327_i2c_fill_clears_buffer(void) {
    Wire.clearWrites();
    display->fill(0xFF);
    display->show();
    auto writes = Wire.getWrites();
    TEST_ASSERT_TRUE(writes.size() > 2);
}

void test_ssd1327_i2c_fill_sets_correct_nibbles(void) {
    display->fill(7);
    Wire.clearWrites();
    display->show();
    auto writes = Wire.getWrites();
    bool found77 = false;
    for (const auto& w : writes) {
        if (w.value == 0x77) {
            found77 = true;
            break;
        }
    }
    TEST_ASSERT_TRUE(found77);
}

void test_ssd1327_i2c_pixel_even_x_sets_high_nibble(void) {
    display->fill(0);
    Wire.clearWrites();
    display->pixel(0, 0, 0xF);
    display->show();
    auto writes = Wire.getWrites();
    bool foundF0 = false;
    for (const auto& w : writes) {
        if (w.value == 0xF0) {
            foundF0 = true;
            break;
        }
    }
    TEST_ASSERT_TRUE(foundF0);
}

void test_ssd1327_i2c_pixel_odd_x_sets_low_nibble(void) {
    display->fill(0);
    Wire.clearWrites();
    display->pixel(1, 0, 0xF);
    display->show();
    auto writes = Wire.getWrites();
    bool found0F = false;
    for (const auto& w : writes) {
        if (w.value == 0x0F) {
            found0F = true;
            break;
        }
    }
    TEST_ASSERT_TRUE(found0F);
}

void test_ssd1327_pixel_reads_back_the_level(void) {
    display->fill(0);
    display->pixel(0, 0, 0xF);
    display->pixel(1, 0, 0x7);
    display->pixel(127, 127, 0x3);
    TEST_ASSERT_EQUAL_UINT8(0xF, display->pixel(0, 0));
    TEST_ASSERT_EQUAL_UINT8(0x7, display->pixel(1, 0));
    TEST_ASSERT_EQUAL_UINT8(0x3, display->pixel(127, 127));
    TEST_ASSERT_EQUAL_UINT8(0x0, display->pixel(2, 0));
    TEST_ASSERT_EQUAL_UINT8(0x0, display->pixel(128, 0));  // off the panel
    TEST_ASSERT_EQUAL_UINT8(0x0, display->pixel(0, 128));
}

// Number of points of the frame that are not black.
static size_t litPixels(const SSD1327& screen, uint8_t width, uint8_t height) {
    size_t lit = 0;
    for (uint16_t y = 0; y < height; y++) {
        for (uint16_t x = 0; x < width; x++) {
            if (screen.pixel(static_cast<uint8_t>(x), static_cast<uint8_t>(y)) != 0)
                lit++;
        }
    }
    return lit;
}

void test_ssd1327_pixel_off_the_panel_is_ignored(void) {
    display->fill(0);
    display->pixel(128, 0, 0xF);  // would appear on the next line
    display->pixel(255, 10, 0xF);
    display->pixel(0, 128, 0xF);  // would write after the frame buffer
    display->pixel(0, 200, 0xF);
    display->pixel(255, 255, 0xF);
    TEST_ASSERT_EQUAL_UINT32(0, litPixels(*display, 128, 128));
}

void test_ssd1327_pixel_off_a_smaller_panel_is_ignored(void) {
    SSD1327_I2C small(64, 32, Wire, ADDR);
    small.fill(0);
    small.pixel(64, 0, 0xF);
    small.pixel(0, 32, 0xF);
    TEST_ASSERT_EQUAL_UINT32(0, litPixels(small, 64, 32));
    small.pixel(63, 31, 0xF);
    TEST_ASSERT_EQUAL_UINT8(0xF, small.pixel(63, 31));
}

void test_ssd1327_line_is_cut_at_the_edges(void) {
    display->fill(0);
    display->line(100, 0, 200, 0, 0xF);
    display->line(0, 100, 0, 255, 0xF);
    TEST_ASSERT_EQUAL_UINT32(28 + 28, litPixels(*display, 128, 128));
}

void test_ssd1327_text_is_cut_at_the_bottom(void) {
    display->fill(0);
    display->text("H", 0, 126, 0xF);  // two rows left: 2 + 2 points
    TEST_ASSERT_EQUAL_UINT32(4, litPixels(*display, 128, 128));
    display->fill(0);
    display->text("H", 0, 252, 0xF);  // must not come back at the top
    TEST_ASSERT_EQUAL_UINT32(0, litPixels(*display, 128, 128));
}

void test_ssd1327_i2c_fill_rect_fills_correct_pixels(void) {
    display->fill(0);
    Wire.clearWrites();
    display->fillRect(0, 0, 2, 2, 0xF);
    display->show();
    auto writes = Wire.getWrites();
    bool foundFF = false;
    for (const auto& w : writes) {
        if (w.value == 0xFF) {
            foundFF = true;
            break;
        }
    }
    TEST_ASSERT_TRUE(foundFF);
}

void test_ssd1327_i2c_contrast_sends_correct_cmd(void) {
    Wire.clearWrites();
    display->contrast(0xAB);
    auto writes = Wire.getWrites();
    bool foundAB = false;
    for (const auto& w : writes) {
        if (w.value == 0xAB) {
            foundAB = true;
            break;
        }
    }
    TEST_ASSERT_TRUE(foundAB);
}

void test_ssd1327_i2c_invert_sends_correct_mode(void) {
    Wire.clearWrites();
    display->invert(1);
    auto writes = Wire.getWrites();
    bool foundA7 = false;
    for (const auto& w : writes) {
        if (w.value == 0xA7) {
            foundA7 = true;
            break;
        }
    }
    TEST_ASSERT_TRUE(foundA7);
}

void test_ssd1327_i2c_rotate_sends_correct_offset_and_remap(void) {
    Wire.clearWrites();
    display->rotate(true);
    auto writes = Wire.getWrites();
    bool foundOffset = false;
    bool foundRemap = false;
    for (const auto& w : writes) {
        if (w.value == 0x80) {
            foundOffset = true;
        }
        if (w.value == 0x42) {
            foundRemap = true;
        }
    }
    TEST_ASSERT_TRUE(foundOffset);
    TEST_ASSERT_TRUE(foundRemap);
}

void test_ssd1327_i2c_power_off_sends_correct_cmds(void) {
    Wire.clearWrites();
    display->powerOff();
    auto writes = Wire.getWrites();
    bool foundAE = false;
    for (const auto& w : writes) {
        if (w.value == 0xAE) {
            foundAE = true;
            break;
        }
    }
    TEST_ASSERT_TRUE(foundAE);
}

void test_ssd1327_i2c_power_on_sends_correct_cmds(void) {
    Wire.clearWrites();
    display->powerOn();
    auto writes = Wire.getWrites();
    bool foundAF = false;
    for (const auto& w : writes) {
        if (w.value == 0xAF) {
            foundAF = true;
            break;
        }
    }
    TEST_ASSERT_TRUE(foundAF);
}

// Commands go out as [REG_CMD, cmd] frames: the mock records them under
// register REG_CMD, data bytes land from REG_DATA upwards.
static std::vector<uint8_t> sentCommands() {
    std::vector<uint8_t> cmds;
    for (const auto& w : Wire.getWrites()) {
        if (w.reg == REG_CMD) {
            cmds.push_back(w.value);
        }
    }
    return cmds;
}

void test_ssd1327_i2c_lookup_sends_table_command_then_15_values(void) {
    const uint8_t table[15] = {0, 2, 3, 4, 5, 6, 7, 8, 10, 13, 16, 19, 22, 25, 28};
    Wire.clearWrites();
    display->lookup(table);
    auto cmds = sentCommands();
    TEST_ASSERT_EQUAL_size_t(16, cmds.size());
    TEST_ASSERT_EQUAL_HEX8(SET_GRAYSCALE_TABLE, cmds[0]);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(table, cmds.data() + 1, 15);
    TEST_ASSERT_EQUAL_size_t(cmds.size(), Wire.getWrites().size());
}

void test_ssd1327_i2c_linear_lookup_sends_linear_table_command(void) {
    Wire.clearWrites();
    display->linearLookup();
    auto cmds = sentCommands();
    TEST_ASSERT_EQUAL_size_t(1, cmds.size());
    TEST_ASSERT_EQUAL_HEX8(SET_GRAYSCALE_LINEAR, cmds[0]);
    TEST_ASSERT_EQUAL_size_t(cmds.size(), Wire.getWrites().size());
}

// Records every frame of the bus, to count the data bytes the mock register map would merge.
struct FrameRecorder : I2CDevice {
    std::vector<uint8_t> cmds;
    std::vector<uint8_t> data;
    uint8_t onWrite(const std::vector<uint8_t>& frame) override {
        for (size_t i = 1; i < frame.size(); i++) {
            (frame[0] == REG_CMD ? cmds : data).push_back(frame[i]);
        }
        return 0;
    }
    std::vector<uint8_t> onRead(size_t) override { return {}; }
};

static FrameRecorder recorder;

static void attachRecorder() {
    recorder = FrameRecorder();
    Wire.attachDevice(ADDR, &recorder);
}

void test_ssd1327_show_rows_sends_the_row_window_then_only_those_rows(void) {
    display->fill(0);
    display->fillRect(0, 60, 128, 8, 9);
    attachRecorder();
    display->showRows(60, 8);
    const auto& cmds = recorder.cmds;
    TEST_ASSERT_EQUAL_size_t(6, cmds.size());
    TEST_ASSERT_EQUAL_HEX8(SET_COL_ADDR, cmds[0]);
    TEST_ASSERT_EQUAL_HEX8(SET_ROW_ADDR, cmds[3]);
    TEST_ASSERT_EQUAL_UINT8(60, cmds[4]);
    TEST_ASSERT_EQUAL_UINT8(67, cmds[5]);
    TEST_ASSERT_EQUAL_size_t(8u * 64u, recorder.data.size());
    for (uint8_t b : recorder.data) {
        TEST_ASSERT_EQUAL_HEX8(0x99, b);
    }
}

void test_ssd1327_show_rows_is_clipped_to_the_panel(void) {
    attachRecorder();
    display->showRows(-4, 10);  // rows 0..5
    TEST_ASSERT_EQUAL_UINT8(0, recorder.cmds[4]);
    TEST_ASSERT_EQUAL_UINT8(5, recorder.cmds[5]);
    TEST_ASSERT_EQUAL_size_t(6u * 64u, recorder.data.size());

    attachRecorder();
    display->showRows(124, 10);  // rows 124..127
    TEST_ASSERT_EQUAL_UINT8(124, recorder.cmds[4]);
    TEST_ASSERT_EQUAL_UINT8(127, recorder.cmds[5]);
    TEST_ASSERT_EQUAL_size_t(4u * 64u, recorder.data.size());
}

void test_ssd1327_show_rows_outside_the_panel_or_empty_sends_nothing(void) {
    attachRecorder();
    display->showRows(128, 8);
    display->showRows(-8, 8);
    display->showRows(10, 0);
    display->showRows(10, -3);
    TEST_ASSERT_EQUAL_size_t(0, recorder.cmds.size());
    TEST_ASSERT_EQUAL_size_t(0, recorder.data.size());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_ssd1327_i2c_begin_sends_init_sequence);
    RUN_TEST(test_ssd1327_i2c_show_sends_col_row_then_buffer);
    RUN_TEST(test_ssd1327_i2c_fill_clears_buffer);
    RUN_TEST(test_ssd1327_i2c_fill_sets_correct_nibbles);
    RUN_TEST(test_ssd1327_i2c_pixel_even_x_sets_high_nibble);
    RUN_TEST(test_ssd1327_i2c_pixel_odd_x_sets_low_nibble);
    RUN_TEST(test_ssd1327_pixel_reads_back_the_level);
    RUN_TEST(test_ssd1327_pixel_off_the_panel_is_ignored);
    RUN_TEST(test_ssd1327_pixel_off_a_smaller_panel_is_ignored);
    RUN_TEST(test_ssd1327_line_is_cut_at_the_edges);
    RUN_TEST(test_ssd1327_text_is_cut_at_the_bottom);
    RUN_TEST(test_ssd1327_i2c_fill_rect_fills_correct_pixels);
    RUN_TEST(test_ssd1327_i2c_contrast_sends_correct_cmd);
    RUN_TEST(test_ssd1327_i2c_invert_sends_correct_mode);
    RUN_TEST(test_ssd1327_i2c_rotate_sends_correct_offset_and_remap);
    RUN_TEST(test_ssd1327_i2c_power_off_sends_correct_cmds);
    RUN_TEST(test_ssd1327_i2c_power_on_sends_correct_cmds);
    RUN_TEST(test_ssd1327_i2c_lookup_sends_table_command_then_15_values);
    RUN_TEST(test_ssd1327_i2c_linear_lookup_sends_linear_table_command);
    RUN_TEST(test_ssd1327_show_rows_sends_the_row_window_then_only_those_rows);
    RUN_TEST(test_ssd1327_show_rows_is_clipped_to_the_panel);
    RUN_TEST(test_ssd1327_show_rows_outside_the_panel_or_empty_sends_nothing);
    return UNITY_END();
}
