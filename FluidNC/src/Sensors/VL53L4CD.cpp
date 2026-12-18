/*
  VL53L4CD time-of-flight distance sensor for the FluidNC sensor extension.
  Values: mm, status (0 = valid, ULD mapping), sigma_mm, signal_kcps.

  Ported from the VL53L4CD ULD, Arduino version stm32duino/VL53L4CD
  (src/vl53l4cd_api.cpp V1.0.0: default configuration, SensorInit,
  StartRanging, CheckForDataReady, SetRangeTiming, GetResult).
  Changes for FluidNC: the blocking waits of SensorInit/StartRanging are a
  non-blocking state machine driven by service(); the result registers are
  read in one block; only continuous mode (inter-measurement 0).
  Modifications (c) 2026 ChKendel, distributed as part of FluidNC under GPLv3.

  Original notice:

  COPYRIGHT(c) 2021 STMicroelectronics

  Redistribution and use in source and binary forms, with or without modification,
  are permitted provided that the following conditions are met:
    1. Redistributions of source code must retain the above copyright notice,
       this list of conditions and the following disclaimer.
    2. Redistributions in binary form must reproduce the above copyright notice,
       this list of conditions and the following disclaimer in the documentation
       and/or other materials provided with the distribution.
    3. Neither the name of STMicroelectronics nor the names of its contributors
       may be used to endorse or promote products derived from this software
       without specific prior written permission.

  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
  AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
  IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
  DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
  FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
  DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
  SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
  CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
  OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
  OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

#include "Sensors.h"

namespace Sensors {
    // Registers 0x2D..0x87, VL53L4CD_DEFAULT_CONFIGURATION of the ULD
    static const uint8_t defaultConfig[91] = {
        0x12, 0x00, 0x00, 0x11, 0x02, 0x00, 0x02, 0x08, 0x00, 0x08, 0x10, 0x01, 0x01, 0x00, 0x00, 0x00,  // 0x2D
        0x00, 0xff, 0x00, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x20, 0x0b, 0x00, 0x00, 0x02, 0x14, 0x21,  // 0x3D
        0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0xc8, 0x00, 0x00, 0x38, 0xff, 0x01, 0x00, 0x08, 0x00,  // 0x4D
        0x00, 0x01, 0xcc, 0x07, 0x01, 0xf1, 0x05, 0x00, 0xa0, 0x00, 0x80, 0x08, 0x38, 0x00, 0x00, 0x00,  // 0x5D
        0x00, 0x0f, 0x89, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x07, 0x05, 0x06, 0x06, 0x00,  // 0x6D
        0x00, 0x02, 0xc7, 0xff, 0x9B, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00                               // 0x7D..0x87
    };

    // RESULT_RANGE_STATUS (bits 0..4) -> ULD status, 0 = valid
    static const uint8_t statusMap[24] = { 255, 255, 255, 5, 2, 4, 1, 7, 3, 0, 255, 255, 9, 13, 255, 255, 255, 255, 10, 6, 255, 255, 11, 12 };

    class VL53L4CD : public SensorDriver {
        enum Step : uint8_t { Boot, Config, Vhv, First, Running };
        Step     _step = Boot;
        uint8_t  _pos  = 0;   // progress of the default configuration
        uint32_t _t0   = 0;   // start of the current wait
        uint32_t _timing_budget_ms = 50;

        bool write16(uint16_t reg, uint16_t value) {
            uint8_t b[2] = { uint8_t(value >> 8), uint8_t(value) };
            return write_reg(reg, b, 2);
        }

        // Data ready without interrupt line: bit 4 of 0x0030 = polarity, bit 0 of 0x0031
        int ready() {
            uint8_t b[2];
            if (!read_reg(0x0030, b, 2)) {
                return -1;
            }
            return (b[1] & 1) == ((b[0] & 0x10) ? 0 : 1);
        }

        static uint16_t macroPeriods(uint32_t budget_us, uint32_t tmp) {
            uint32_t ls = ((budget_us + ((tmp >> 6) >> 1)) / (tmp >> 6)) - 1;
            uint16_t ms = 0;
            while (ls & 0xFFFFFF00U) {
                ls >>= 1;
                ms++;
            }
            return uint16_t(ms << 8) + uint16_t(ls & 0xFF);
        }

        // ULD SetRangeTiming(timing_budget_ms, 0): continuous mode
        bool setRangeTiming() {
            uint8_t b[2];
            if (!read_reg(0x0006, b, 2)) {
                return false;
            }
            uint32_t osc = uint32_t(b[0]) << 8 | b[1];
            if (!osc) {
                return false;
            }
            uint32_t macro_period_us = uint32_t(2304 * (0x40000000U / osc)) >> 6;
            uint32_t budget_us       = (_timing_budget_ms * 1000 - 2500) << 12;
            uint8_t  zero[4]         = {};
            return write_reg(0x006C, zero, 4)                                         // INTERMEASUREMENT_MS = 0
                   && write16(0x005E, macroPeriods(budget_us, macro_period_us * 16))  // RANGE_CONFIG_A
                   && write16(0x0061, macroPeriods(budget_us, macro_period_us * 12));  // RANGE_CONFIG_B
        }

        int timeout(uint32_t now, const char* what) {
            if (now - _t0 < 1000) {
                _next_ms = now + 2;
                return 0;
            }
            _err = what;
            return -2;
        }

    public:
        VL53L4CD(const char* name) : SensorDriver(name) {
            _address   = 0x29;
            _period_ms = 50;
            _reg_bytes = 2;
        }

        void group(Configuration::HandlerBase& handler) override {
            SensorDriver::group(handler);
            handler.item("timing_budget_ms", _timing_budget_ms, 10, 200);
        }

        bool begin() override {
            uint8_t id[2] = {};
            _step         = Boot;
            _t0           = 0;
            return read_reg(0x010F, id, 2) && id[0] == 0xEB && id[1] == 0xAA;  // IDENTIFICATION_MODEL_ID
        }

        int service(uint32_t now, int32_t* v) override {
            int r;
            switch (_step) {
                case Boot: {  // FIRMWARE_SYSTEM_STATUS = 3 after boot
                    uint8_t st = 0;
                    if (!_t0) {
                        _t0 = now;
                    }
                    if (!read_reg(0x00E5, &st, 1)) {
                        return -1;
                    }
                    if (st != 3) {
                        return timeout(now, "boot timeout");
                    }
                    _step = Config;
                    _pos  = 0;
                }
                    [[fallthrough]];
                case Config: {  // default configuration, 16 bytes per call
                    uint8_t n = sizeof(defaultConfig) - _pos < 16 ? sizeof(defaultConfig) - _pos : 16;
                    if (!write_reg(0x2D + _pos, defaultConfig + _pos, n)) {
                        return -1;
                    }
                    _pos += n;
                    _next_ms = now + 1;
                    if (_pos < sizeof(defaultConfig)) {
                        return 0;
                    }
                    if (!write8(0x0087, 0x40)) {  // SYSTEM_START: VHV calibration
                        return -1;
                    }
                    _step = Vhv;
                    _t0   = now;
                    return 0;
                }
                case Vhv:
                    if ((r = ready()) <= 0) {
                        return r < 0 ? -1 : timeout(now, "vhv timeout");
                    }
                    if (!(write8(0x0086, 0x01)       // clear interrupt
                          && write8(0x0087, 0x00)    // stop
                          && write8(0x0008, 0x09)    // VHV_CONFIG_TIMEOUT_MACROP_LOOP_BOUND
                          && write8(0x000B, 0x00)    //
                          && write16(0x0024, 0x0500) //
                          && setRangeTiming()        //
                          && write8(0x0087, 0x21))) {  // start continuous ranging
                        return -1;
                    }
                    _step = First;
                    _t0   = now;
                    return 0;
                case First:  // StartRanging waits for the first result and discards it
                    if ((r = ready()) <= 0) {
                        return r < 0 ? -1 : timeout(now, "start timeout");
                    }
                    if (!write8(0x0086, 0x01)) {
                        return -1;
                    }
                    _step = Running;
                    _t0   = now;
                    return 0;
                case Running: {
                    if ((r = ready()) <= 0) {
                        return r < 0 ? -1 : timeout(now, "no data");
                    }
                    uint8_t b[15];  // 0x0089..0x0097
                    if (!read_reg(0x0089, b, sizeof(b)) || !write8(0x0086, 0x01)) {
                        return -1;
                    }
                    _t0             = now;
                    uint8_t  status = b[0] & 0x1F;
                    uint16_t spads  = (b[3] << 8 | b[4]) / 256;    // RESULT_SPAD_NB
                    v[0]            = b[13] << 8 | b[14];          // RESULT_DISTANCE, mm
                    v[1]            = spads ? (status < 24 ? statusMap[status] : status) : 255;
                    v[2]            = (b[9] << 8 | b[10]) / 4;     // RESULT_SIGMA, mm
                    v[3]            = (b[5] << 8 | b[6]) * 8;      // RESULT_SIGNAL_RATE, kcps
                    return 4;
                }
            }
            return -2;
        }
    };

    SensorFactory::InstanceBuilder<VL53L4CD> vl53l4cd_registration("vl53l4cd");
}
