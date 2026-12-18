// Copyright (c) 2026 - ChKendel
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// LIS2DH12 / LIS3DH accelerometer. Values: x_mg, y_mg, z_mg (high resolution, +-2 g, 1 mg/digit).
// Registers: docs/i2c/01_Accelerometer_LIS2DH12.md section 5.4.

#include "Sensors.h"

namespace Sensors {
    class LIS2DH12 : public SensorDriver {
    public:
        LIS2DH12(const char* name) : SensorDriver(name) { _address = 0x18; }

        bool begin() override {
            uint8_t id = 0;
            return read_reg(0x0F, &id, 1) && id == 0x33  // WHO_AM_I
                   && write8(0x20, 0x57)                 // CTRL_REG1: 100 Hz, X/Y/Z on
                   && write8(0x23, 0x88);                // CTRL_REG4: BDU, +-2 g, high resolution
        }

        int service(uint32_t now, int32_t* v) override {
            uint8_t b[6];
            if (!read_reg(0x28 | 0x80, b, 6)) {  // OUT_X_L with auto-increment
                return -1;
            }
            for (int i = 0; i < 3; i++) {
                v[i] = int16_t(b[2 * i + 1] << 8 | b[2 * i]) >> 4;  // left-justified 12 bit -> mg
            }
            return 3;
        }
    };

    SensorFactory::InstanceBuilder<LIS2DH12> lis2dh12_registration("lis2dh12");
}
