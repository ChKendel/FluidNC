// Copyright (c) 2026 - ChKendel
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

/*
  Framework of the generic sensor extension (see Sensors.h and docs/i2c/04_Sensors.md).

  sensors:            ConfigurableModule, created only if the section exists
    i2c_num: 0
    <driver>:         one subsection per sensor, drivers register in SensorFactory

  Periodic work: a small Module whose poll() is called by the "poller" task
  (Protocol.cpp, core 0, about every 1 ms). Each poll() services at most one
  sensor, so the extension never accesses the bus in parallel and never blocks
  the poller for more than one sensor transaction sequence. Commands and the
  status report never touch the bus; they read the cached values.
*/

#include "Sensors.h"

#include "Module.h"
#include "Settings.h"
#include "Serial.h"  // allChannels
#include "Machine/MachineConfig.h"
#include "NutsBolts.h"  // get_ms(), to_hex()
#include "string_util.h"

#include <cstring>
#include <mutex>
#include <string>

namespace Sensors {
    enum : uint8_t { StInit, StOk, StDisabled, StError };  // SensorDriver::_state
    static const char* const stateName[] = { "init", "ok", "disabled", "error" };

    static const uint32_t kRetryMs   = 5000;  // restart attempt after an error
    static const uint8_t  kMaxErrors = 5;     // consecutive I2C errors before the error state

    static std::mutex valuesMutex;  // cached values: written by the poller, read by commands

    static std::vector<SensorDriver*>& sensors() { return SensorFactory::objects(); }

    void SensorDriver::group(Configuration::HandlerBase& handler) {
        handler.item("i2c_address", _address, 1, 127);
        handler.item("period_ms", _period_ms, 1, 60000);
        handler.item("stream_ms", _stream_ms, 0, 60000);
    }

    bool SensorDriver::write_reg(uint16_t reg, const uint8_t* data, size_t n) {
        uint8_t buf[2 + 16];
        size_t  k = 0;
        if (n > 16) {
            return false;
        }
        if (_reg_bytes == 2) {
            buf[k++] = reg >> 8;
        }
        buf[k++] = reg & 0xff;
        if (n) {
            memcpy(buf + k, data, n);
        }
        return _bus->write(_address, buf, k + n) == int(k + n);
    }

    bool SensorDriver::read_reg(uint16_t reg, uint8_t* data, size_t n) {
        return write_reg(reg, nullptr, 0) && _bus->read(_address, data, n) == int(n);
    }

    // Consistent copy of the cached measurement: returns ",v1,v2,..."
    static std::string values(SensorDriver* s, uint32_t& seq, uint32_t& t_ms) {
        std::lock_guard<std::mutex> lock(valuesMutex);
        std::string                 v;
        for (int i = 0; i < s->_n; i++) {
            v += ',' + std::to_string(s->_v[i]);
        }
        seq  = s->_seq;
        t_ms = s->_t_ms;
        return v;
    }

    // "[SNS:name,seq,t_ms,v1,...", LogStream appends the closing "]"
    static std::string measurement(SensorDriver* s) {
        uint32_t    seq, t_ms;
        std::string v = values(s, seq, t_ms);
        return std::string("[SNS:") + s->name() + ',' + std::to_string(seq) + ',' + std::to_string(t_ms) + v;
    }

    static void service(SensorDriver* s, uint32_t now) {
        if (s->_state == StDisabled || int32_t(now - s->_next_ms) < 0) {
            return;
        }
        s->_next_ms = now + s->_period_ms;

        if (s->_state != StOk) {  // StInit or StError: (re)start
            if (s->begin()) {
                log_info("Sensors: " << s->name() << " found");
                s->_state  = StOk;
                s->_errors = 0;
            } else if (s->_state == StInit) {
                log_warn("Sensors: " << s->name() << " not found, disabled");
                s->_state = StDisabled;
            } else {
                s->_next_ms = now + kRetryMs;
            }
            return;
        }

        int32_t v[kMaxValues];
        int     n = s->service(now, v);
        if (n > 0) {
            bool stream;
            s->_errors = 0;
            {
                std::lock_guard<std::mutex> lock(valuesMutex);
                memcpy(s->_v, v, n * sizeof(v[0]));
                s->_n    = n;
                s->_t_ms = now;
                s->_seq++;
                stream = s->_stream_ms && int32_t(now - s->_out_ms) >= int32_t(s->_stream_ms);
                if (stream) {
                    s->_out_ms = now;
                }
            }
            if (stream) {
                log_stream(allChannels, measurement(s));
            }
        } else if (n < 0 && (n == -2 || ++s->_errors >= kMaxErrors)) {
            s->_state   = StError;
            s->_next_ms = now + kRetryMs;
            log_stream(allChannels, "[SNS:" << s->name() << ",ERR," << s->_err);
            s->_err = "i2c";
        }
    }

    class Poller : public Module {
        size_t _i = 0;

    public:
        Poller() : Module("sensors") {}
        void poll() override {
            auto& list = sensors();
            if (list.size()) {
                _i = (_i + 1) % list.size();
                service(list[_i], get_ms());
            }
        }
    };

    static SensorDriver* find(std::string_view name) {
        for (auto s : sensors()) {
            if (string_util::equal_ignore_case(s->name(), name)) {
                return s;
            }
        }
        return nullptr;
    }

    // $Sensors : one line per sensor
    static Error cmd_list(const char* value, AuthenticationLevel auth_level, Channel& out) {
        if (sensors().empty()) {
            log_msg_to(out, "SNS no sensors configured");
        }
        for (auto s : sensors()) {
            uint32_t    seq, t_ms;
            std::string v   = values(s, seq, t_ms);
            uint32_t    age = seq ? get_ms() - t_ms : 0;
            log_msg_to(out,
                       "SNS " << s->name() << " state=" << stateName[s->_state] << " addr=" << s->_address << " period_ms=" << s->_period_ms
                              << " stream_ms=" << s->_stream_ms << " seq=" << seq << " age_ms=" << age
                              << " values=" << (v.empty() ? "" : v.c_str() + 1));
        }
        return Error::Ok;
    }

    // $Sensors/Read=<name> : last cached measurement, no I2C
    static Error cmd_read(const char* value, AuthenticationLevel auth_level, Channel& out) {
        SensorDriver* s = value ? find(value) : nullptr;
        if (!s) {
            return Error::InvalidValue;
        }
        std::string line = measurement(s);
        if (s->_state == StDisabled || s->_state == StError) {
            log_stream(out, "[SNS:" << s->name() << ",ERR," << stateName[s->_state]);
        } else if (!s->_seq) {
            log_stream(out, "[SNS:" << s->name() << ",ERR,no data");
        } else {
            log_stream(out, line);
        }
        return Error::Ok;
    }

    // $Sensors/Stream=<name>,<ms> : stream interval, 0 = off
    static Error cmd_stream(const char* value, AuthenticationLevel auth_level, Channel& out) {
        std::string_view rest(value ? value : ""), name;
        uint32_t         ms;
        if (!string_util::split_prefix(rest, name, ',') || !string_util::from_decimal(rest, ms)) {
            return Error::BadNumberFormat;
        }
        SensorDriver* s = find(name);
        if (!s) {
            return Error::InvalidValue;
        }
        s->_stream_ms = ms;
        log_msg_to(out, "SNS " << s->name() << " stream_ms=" << ms);
        return Error::Ok;
    }

    class SensorsModule : public ConfigurableModule {
        uint8_t _i2c_num = 0;

    public:
        SensorsModule(const char* name) : ConfigurableModule(name) {}

        void group(Configuration::HandlerBase& handler) override {
            handler.item("i2c_num", _i2c_num, uint8_t(0), uint8_t(MAX_N_I2C - 1));
            SensorFactory::factory(handler);
        }

        void init() override {
            new AsyncUserCommand("SN", "Sensors", cmd_list, anyState);
            new AsyncUserCommand("SR", "Sensors/Read", cmd_read, anyState);
            new AsyncUserCommand("SM", "Sensors/Stream", cmd_stream, anyState);

            Machine::I2CBus* bus = config->_i2c[_i2c_num];
            for (auto s : sensors()) {
                s->_bus   = bus;
                s->_state = bus ? StInit : StDisabled;
                log_info("Sensors: " << s->name() << " i2c" << _i2c_num << " address " << to_hex(s->_address));
            }
            if (!bus) {
                log_error("Sensors: i2c" << _i2c_num << " section must be defined, sensors disabled");
                return;
            }
            // The poller task is started after all init() calls (protocol_main_loop),
            // so adding to the module list here does not race with Protocol.cpp.
            ModuleFactory::add(new Poller());
        }
    };

    ConfigurableModuleFactory::InstanceBuilder<SensorsModule> sensors_module("sensors");
}
