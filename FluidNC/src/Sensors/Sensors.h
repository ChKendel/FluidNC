// Copyright (c) 2026 - ChKendel
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

/*
  Generic sensor extension: one YAML section "sensors:", one set of commands
  ($Sensors...), one output format ([SNS:...]) for all I2C sensors.

  A sensor driver derives from SensorDriver, implements begin() and service()
  and registers itself in its own .cpp file:

      Sensors::SensorFactory::InstanceBuilder<MySensor> registration("mysensor");

  The name is the YAML subsection under "sensors:" and the name in the output.
  All I2C traffic of the extension happens in service()/begin(), called one
  sensor at a time from the poller task (see Sensors.cpp).
*/

#pragma once

#include "Config.h"
#include "Configuration/Configurable.h"
#include "Configuration/GenericFactory.h"
#include "Machine/I2CBus.h"

namespace Sensors {
    const int kMaxValues = 4;

    class SensorDriver : public Configuration::Configurable {
        const char* _name;

    public:
        explicit SensorDriver(const char* name) : _name(name) {}
        const char* name() const { return _name; }

        // Configuration common to all sensors (drivers set their defaults in the constructor)
        uint8_t  _address   = 0;
        uint32_t _period_ms = 100;  // interval between service() calls when running
        uint32_t _stream_ms = 0;    // stream interval at boot, 0 = off

        void group(Configuration::HandlerBase& handler) override;  // drivers call this first

        // First contact, no waiting: true if the device answers with the expected identity.
        virtual bool begin() = 0;
        // Called when due. Returns the number of new values written to v (1..kMaxValues),
        // 0 = nothing new yet, -1 = I2C error (5 in a row stop the sensor), -2 = fatal (set _err).
        // A driver may set _next_ms to be called again earlier, e.g. in a start-up state machine.
        virtual int service(uint32_t now, int32_t* v) = 0;

        // Maintained by the framework in Sensors.cpp
        Machine::I2CBus* _bus     = nullptr;
        uint32_t         _next_ms = 0;
        const char*      _err     = "i2c";
        uint8_t          _state   = 0;
        uint8_t          _errors  = 0;
        uint8_t          _n       = 0;
        uint32_t         _seq     = 0;
        uint32_t         _t_ms    = 0;
        uint32_t         _out_ms  = 0;
        int32_t          _v[kMaxValues] = {};

    protected:
        uint8_t _reg_bytes = 1;  // 2 for devices with 16-bit register addresses

        // Register access over Machine::I2CBus: pointer write, STOP, then read (no repeated start)
        bool write_reg(uint16_t reg, const uint8_t* data, size_t n);
        bool read_reg(uint16_t reg, uint8_t* data, size_t n);
        bool write8(uint16_t reg, uint8_t value) { return write_reg(reg, &value, 1); }
    };

    using SensorFactory = Configuration::GenericFactory<SensorDriver>;
}
