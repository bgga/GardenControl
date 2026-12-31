// GardenControl SIMULATOR: the real portable core + API + web UI on a Linux host, with simulated
// outputs/inputs/time. Binds to 127.0.0.1 by default and never talks to hardware.
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "gc/api.hpp"
#include "gc/auth.hpp"
#include "gc/engine.hpp"
#include "gc/fake_hal.hpp"
#include "gc/fake_modbus.hpp"
#include "gc/history_store.hpp"
#include "gc/config_boot.hpp"
#include "gc/modbus.hpp"
#include "gc/modbus_async.hpp"
#include "gc/display.hpp"
#include "gc/flow.hpp"
#include "gc/rs485.hpp"
#include "gc/mqtt_bridge.hpp"
#include "gc/signals.hpp"
#include "gc/storage.hpp"
#include "http_server.hpp"
#include "mqtt_client.hpp"

#ifndef GC_VERSION
#define GC_VERSION "0.0.0"
#endif
#ifndef GC_WEB_DIR
#define GC_WEB_DIR "web"
#endif

namespace {

std::atomic<bool> g_running{true};
void on_signal(int) { g_running = false; }

// One file per key, written atomically (tmp + fsync + rename).
class FileKv : public gc::IKvStore {
public:
    explicit FileKv(std::string dir) : dir_(std::move(dir)) { mkdir(dir_.c_str(), 0700); }
    bool get(const std::string& key, std::string& out) override {
        std::lock_guard<std::mutex> lk(mu_);
        std::ifstream in(path(key), std::ios::binary);
        if (!in) return false;
        std::ostringstream ss;
        ss << in.rdbuf();
        out = ss.str();
        return true;
    }
    bool set(const std::string& key, const std::string& data) override {
        std::lock_guard<std::mutex> lk(mu_);
        std::string tmp = path(key) + ".tmp";
        // Owner-only from creation on: the store holds credentials (e.g. the MQTT password). fopen() would create
        // the file with 0666 & ~umask and leave it readable until a later chmod. fchmod covers a leftover .tmp.
        int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
        if (fd < 0) return false;
        bool ok = fchmod(fd, 0600) == 0;
        size_t off = 0;
        while (ok && off < data.size()) {
            ssize_t n = write(fd, data.data() + off, data.size() - off);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) ok = false;
            else off += static_cast<size_t>(n);
        }
        ok = ok && fsync(fd) == 0;
        ok = close(fd) == 0 && ok;
        return ok && rename(tmp.c_str(), path(key).c_str()) == 0;
    }
    bool erase(const std::string& key) override {
        std::lock_guard<std::mutex> lk(mu_);
        unlink(path(key).c_str());
        return true;
    }

private:
    std::string path(const std::string& key) const {
        std::string safe;
        for (char c : key) safe.push_back((isalnum(static_cast<unsigned char>(c)) || c == '_') ? c : '_');
        return dir_ + "/" + safe;
    }
    std::string dir_;
    std::mutex mu_;
};

bool is_loopback(const std::string& host) {
    // Literal check only; the MQTT client additionally verifies the resolved address.
    if (host == "localhost" || host == "::1") return true;
    in_addr a;
    return inet_pton(AF_INET, host.c_str(), &a) == 1 && (ntohl(a.s_addr) >> 24) == 127;
}

void usage() {
    printf(
        "GardenControl SIMULATOR %s\n"
        "  --port N           HTTP port (default 18080)\n"
        "  --bind ADDR        bind address (default 127.0.0.1)\n"
        "  --allow-remote     required to bind to a non-loopback address (exposes the simulator on the LAN)\n"
        "  --outputs N        simulated outputs 8-32 (default 8; >8 adds driver 'ext')\n"
        "  --modbus           outputs >8 come from simulated Waveshare Modbus RTU relay modules\n"
        "                     mb1..mb3 (addresses 1..3) on a simulated RS485 bus\n"
        "  --inputs N         simulated inputs 1-16 (default 8)\n"
        "  --data DIR         persistent state directory (default ./sim-data)\n"
        "  --web DIR          web UI directory (default %s)\n"
        "  --sensors-demo     first start: RS485 on with four sensors (pressure, soil, valve current, own scale)\n"
        "  --device-id ID     device id, gc-sim + 1-10 of [0-9a-z] (default gc-sim01; several simulators)\n"
        "MQTT: configured in the UI; the simulator only connects to loopback brokers.\n",
        GC_VERSION, GC_WEB_DIR);
}

// History "flash" for the simulator: a file with NOR semantics (erase -> 0xFF, programming clears bits),
// so the same HistoryStore code path as on the device is exercised.
class FileFlash : public gc::IFlashRegion {
public:
    FileFlash(const std::string& path, size_t sectors, size_t sector_size) : ss_(sector_size), size_(sectors * sector_size) {
        fd_ = open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
        if (fd_ < 0) return;
        struct stat st;
        if (fstat(fd_, &st) == 0 && static_cast<size_t>(st.st_size) != size_) {
            if (st.st_size != 0) fprintf(stderr, "history file size changed - reinitialising %s\n", path.c_str());
            std::vector<uint8_t> ff(ss_, 0xFF);
            if (ftruncate(fd_, 0) != 0) {
                close(fd_);
                fd_ = -1;
                return;
            }
            for (size_t i = 0; i < sectors; ++i)
                if (pwrite(fd_, ff.data(), ss_, static_cast<off_t>(i * ss_)) != static_cast<ssize_t>(ss_)) {
                    close(fd_);
                    fd_ = -1;
                    return;
                }
        }
    }
    ~FileFlash() override {
        if (fd_ >= 0) close(fd_);
    }
    size_t size() const override { return fd_ >= 0 ? size_ : 0; }
    size_t sector_size() const override { return ss_; }
    bool read(size_t off, void* buf, size_t len) override {
        return fd_ >= 0 && off + len <= size_ && pread(fd_, buf, len, static_cast<off_t>(off)) == static_cast<ssize_t>(len);
    }
    bool write(size_t off, const void* buf, size_t len) override {
        if (fd_ < 0 || off + len > size_) return false;
        std::vector<uint8_t> cur(len);
        if (pread(fd_, cur.data(), len, static_cast<off_t>(off)) != static_cast<ssize_t>(len)) return false;
        const uint8_t* p = static_cast<const uint8_t*>(buf);
        for (size_t i = 0; i < len; ++i) cur[i] &= p[i];
        return pwrite(fd_, cur.data(), len, static_cast<off_t>(off)) == static_cast<ssize_t>(len);
    }
    bool erase_sector(size_t idx) override {
        if (fd_ < 0 || (idx + 1) * ss_ > size_) return false;
        std::vector<uint8_t> ff(ss_, 0xFF);
        return pwrite(fd_, ff.data(), ss_, static_cast<off_t>(idx * ss_)) == static_cast<ssize_t>(ss_);
    }

private:
    int fd_ = -1;
    size_t ss_, size_;
};

}  // namespace

int main(int argc, char** argv) {
    sim::HttpServerConfig hc;
    hc.web_dir = GC_WEB_DIR;
    int n_out = 8, n_in = 8;
    bool use_modbus = false;
    bool allow_remote = false;
    bool sensors_demo = false;
    std::string data_dir = "sim-data";
    std::string device_id = "gc-sim01";
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> const char* {
            if (i + 1 >= argc) {
                usage();
                exit(2);
            }
            return argv[++i];
        };
        // Strict numeric arguments: anything but a whole decimal number in range is a usage error.
        auto num = [&](long lo, long hi) -> long {
            const char* s = next();
            char* end = nullptr;
            errno = 0;
            long v = std::strtol(s, &end, 10);
            if (errno != 0 || end == s || *end != '\0' || v < lo || v > hi) {
                fprintf(stderr, "invalid number for %s: %s\n", a.c_str(), s);
                usage();
                exit(2);
            }
            return v;
        };
        if (a == "--port") hc.port = static_cast<uint16_t>(num(1, 65535));
        else if (a == "--bind") hc.bind = next();
        else if (a == "--allow-remote") allow_remote = true;
        else if (a == "--modbus") use_modbus = true;
        else if (a == "--sensors-demo") sensors_demo = true;
        else if (a == "--outputs") n_out = static_cast<int>(num(8, 32));
        else if (a == "--inputs") n_in = static_cast<int>(num(1, 16));
        else if (a == "--data") data_dir = next();
        else if (a == "--web") hc.web_dir = next();
        else if (a == "--device-id") device_id = next();
        else {
            usage();
            return a == "--help" || a == "-h" ? 0 : 2;
        }
    }
    if (n_out < 8 || n_out > 32 || n_in < 1 || n_in > 16) {
        fprintf(stderr, "outputs must be 8-32, inputs 1-16\n");
        return 2;
    }
    // Simulator ids are always recognisable as such (never a real device's gc-xxxxxx id).
    bool id_ok = device_id.size() > 6 && device_id.size() <= 16 && device_id.compare(0, 6, "gc-sim") == 0;
    for (size_t k = 6; id_ok && k < device_id.size(); ++k)
        id_ok = (device_id[k] >= '0' && device_id[k] <= '9') || (device_id[k] >= 'a' && device_id[k] <= 'z');
    if (!id_ok) {
        fprintf(stderr, "--device-id must be gc-sim followed by 1-10 characters [0-9a-z]\n");
        return 2;
    }
    if (!is_loopback(hc.bind) && !allow_remote) {
        fprintf(stderr, "refusing to bind %s without --allow-remote\n", hc.bind.c_str());
        return 2;
    }
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    signal(SIGPIPE, SIG_IGN);

    printf("==============================================================\n");
    printf(" GardenControl SIMULATOR %s - NOT CONNECTED TO ANY HARDWARE\n", GC_VERSION);
    printf("==============================================================\n");

    FileKv kv(data_dir);
    gc::HostClock clock;
    gc::FakeOutputDriver local("local", 8, true);
    std::unique_ptr<gc::FakeOutputDriver> ext;
    std::vector<gc::IOutputDriver*> drivers{&local};
    // Simulated RS485 bus: every frame is offered to each fake slave; only the addressed one answers.
    struct SimBus : gc::IModbusTransport {
        std::vector<std::unique_ptr<gc::FakeModbusRelaySlave>> slaves;
        // Realistic timing: 9600 baud 8N1 = ~1.04 ms per byte; no reply costs the full timeout.
        size_t transact(const uint8_t* q, size_t n, uint8_t* r, size_t cap, uint32_t t) override {
            for (auto& sl : slaves) {
                if (size_t got = sl->transact(q, n, r, cap, t)) {
                    std::this_thread::sleep_for(std::chrono::microseconds(1042 * (n + got) + 4000));
                    return got;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(t));
            return 0;
        }
    } sim_bus;
    gc::ModbusMaster mb_master(sim_bus, 100, 1);
    // The bus is owned by a worker thread (the device uses a FreeRTOS task): the engine never waits on it.
    // Simulated modules are not real outputs, so they are not locked (the device keeps them locked, ADR-023).
    gc::ModbusWorker mb_worker(mb_master, clock, /*outputs_locked=*/false);
    std::vector<std::unique_ptr<gc::AsyncModbusRelayDriver>> mb_drivers;
    if (n_out > 8 && use_modbus) {
        int left = n_out - 8;
        for (uint8_t a = 1; left > 0; ++a) {
            uint8_t chans = static_cast<uint8_t>(left > 8 ? 8 : left);
            sim_bus.slaves.emplace_back(new gc::FakeModbusRelaySlave(a, chans));
            mb_drivers.emplace_back(new gc::AsyncModbusRelayDriver("mb" + std::to_string(a), mb_worker, clock, a, chans,
                                                                   /*simulated=*/true));
            mb_worker.add(mb_drivers.back().get());
            drivers.push_back(mb_drivers.back().get());
            left -= chans;
        }
    } else if (n_out > 8) {
        ext.reset(new gc::FakeOutputDriver("ext", static_cast<uint8_t>(n_out - 8), true));
        drivers.push_back(ext.get());
    }
    // SIMULATED RS485 bus of the RS485 tab (ADR-052): an analog input module at address 1 and a relay module the
    // firmware does not support at address 5. A second, factory-new analog module (address 1) can be plugged in.
    // Faults and the second module: POST sim/rs485.
    struct SimRs485Port : gc::IRs485Port {
        gc::FakeAnalog8Slave analog{1};
        gc::FakeAnalog8Slave second{1};
        gc::FakeModbusRelaySlave other{5};
        SimRs485Port() { second.set_offline(true); }
        uint32_t byte_us = 1042;
        bool open(uint32_t baud, gc::Rs485Parity) override {
            byte_us = 10000000u / baud;
            return true;
        }
        void close() override {}
        size_t transact(const uint8_t* q, size_t n, uint8_t* r, size_t cap, uint32_t t) override {
            size_t got = analog.transact(q, n, r, cap, t);
            uint8_t two[64];
            const size_t got2 = second.transact(q, n, two, sizeof two, t);
            if (got2 && got2 <= cap) {  // both at one address: the replies overlap on the wire
                if (got && (got != got2 || std::memcmp(r, two, got) != 0)) two[got2 - 1] ^= 0x55;
                std::memcpy(r, two, got2);
                got = got2;
            }
            if (!got) got = other.transact(q, n, r, cap, t);
            if (got) std::this_thread::sleep_for(std::chrono::microseconds(byte_us * (n + got) + 4000));
            else std::this_thread::sleep_for(std::chrono::milliseconds(t));
            return got;
        }
    } rs485_port;
    rs485_port.analog.set_value(1, 8000);  // uA, nothing connected to the other inputs
    // --sensors-demo: the same four signals on every start. Wire break, saturation and loss of the module: POST sim/rs485.
    static const char kDemoSensors[] = R"json({"schema_version":1,
        "zones":[{"id":1,"name":"Trawnik","output":{"driver":"local","channel":1}},{"id":2,"name":"Szklarnia","type":"drip","output":{"driver":"local","channel":2}}],
        "rs485":{"enabled":true,"modules":[{"address":1,"name":"Wejscia","type":"analog8"}]},"sensor_schema":2,"sensors":[
        {"id":1,"name":"Cisnienie wody","type":"pressure","module":1,"channel":1,"min_mbar":0,"max_mbar":16000},
        {"id":2,"name":"Gleba szklarnia","type":"soil_moisture","module":1,"channel":2,"value_4ma":0,"value_20ma":100,"alarm_low":20,"alarm_hysteresis":5,"zones":[2]},
        {"id":3,"name":"Prad zaworow","type":"valve_current","module":1,"channel":3,"value_4ma":0,"value_20ma":2,"zones":[1,2]},
        {"id":4,"name":"Wlasna skala","type":"generic_linear","module":1,"channel":4,"value_4ma":100,"value_20ma":0,"offset":2,"unit":"j.u.","decimals":1}]})json";
    if (sensors_demo) {
        rs485_port.analog.set_value(2, 12000);  // 50 % VWC
        rs485_port.analog.set_value(3, 12000);  // 1.00 A
        rs485_port.analog.set_value(4, 8000);   // 77
    }
    gc::Rs485Manager rs485(rs485_port, clock);
    gc::FakeInputDriver di(static_cast<uint8_t>(n_in));
    gc::SafeOutputs outs(drivers);
    gc::EventLog log(512);
    // Persistent history: 64 x 4 KB "sectors" (~1900 events) in <data>/history.bin.
    FileFlash hist_flash(data_dir + "/history.bin", 64, 4096);
    gc::HistoryStore history(hist_flash);
    const bool history_ok = history.mount();
    if (history_ok) {
        // Continue numbering after persisted events; the gap covers events lost in the write queue.
        log.set_next_seq(history.max_seq() + 1 + static_cast<uint32_t>(gc::HistoryStore::kQueueMax));
        log.set_listener([&history](const gc::Event& e) { history.enqueue(e); });
    } else {
        fprintf(stderr, "history storage unavailable - history is RAM only\n");
    }
    gc::Engine engine(clock, outs, &di, log, static_cast<uint8_t>(n_in));
    // SIMULATED flow sensor (ADR-063): a constant pulse rate, still until POST sim/flow {"hz":94} sets one.
    gc::FakePulseCounter pulses;
    std::atomic<double> pulse_hz{0};
    gc::FlowMeter flow(pulses);
    flow.set_persist([&kv](const std::string& s) { kv.set("flow_total", s); });
    gc::SensorMonitor sensors(rs485, engine.bus());
    std::thread rs485_th([&rs485, &sensors] {
        while (rs485.wait()) {
            rs485.run_once();
            sensors.tick();
        }
    });
    gc::ConfigStore store(kv);
    gc::Inventory inv = engine.controller().inventory();

    // "reboot" is executed by the engine thread between steps (a mutex taken from the HTTP thread
    // starved behind the tight engine loop for seconds: std::mutex is not fair).
    std::mutex reboot_mu;
    std::condition_variable reboot_cv;
    uint32_t reboot_req = 0, reboot_done = 0;
    auto boot_engine = [&](const char* reason) {
        gc::BootInfo bi;
        bi.reset_reason = reason;
        gc::HostRandom brng;
        uint8_t rb[8];
        brng.fill(rb, sizeof rb);
        bi.boot_id = gc::to_hex(rb, sizeof rb);  // new id on every (simulated) boot, docs/PROTOCOL.md
        gc::ConfigBootResult lr = gc::load_boot_config(store, inv, bi);
        if (!lr.error.empty()) fprintf(stderr, "stored config rejected: %s\n", lr.error.c_str());
        gc::ConfigPtr cfg = lr.cfg;
        if (!bi.config_loaded) {
            auto d = std::make_shared<gc::Config>(*cfg);
            gc::Errors derr;
            gc::Config demo;
            if (sensors_demo && gc::config_from_text(kDemoSensors, demo, derr)) {
                d->zones = demo.zones;
                d->rs485 = demo.rs485;
                d->sensors = demo.sensors;
            }
            for (const gc::FieldError& fe : derr) fprintf(stderr, "sensors demo: %s %s\n", fe.path.c_str(), fe.code.c_str());
            d->mqtt.base_topic = "gardencontrol-sim";  // own namespace, never the real device's
            d->mqtt.host = "127.0.0.1";
            d->mqtt.port = 18883;
            cfg = d;
        }
        std::string fired;
        if (kv.get("sched_fired", fired)) engine.controller().scheduler().import_fired(fired);
        // Power-loss policy (ADR-040). Restarting the simulator process counts as a power loss ("poweron"),
        // the reboot endpoint as a software restart ("sim_reboot").
        std::string power;
        if (kv.get("pl_state", power) && !engine.controller().import_power_state(power))
            fprintf(stderr, "power-loss record unreadable - ignored\n");
        // Usage counters (ADR-043): saved at most once a minute, like on the device.
        std::string usage;
        if (kv.get("op_counters", usage) && !engine.controller().usage().import_state(usage))
            fprintf(stderr, "usage counters unreadable - starting from zero\n");
        std::string water;
        if (kv.get("flow_total", water) && !flow.import_total(water)) fprintf(stderr, "water total unreadable - starting from zero\n");
        engine.boot(cfg, bi);
        flow.restart();
        flow.configure(cfg->flow);
        rs485.configure(cfg->rs485);
        sensors.restart();
        sensors.configure(cfg->sensors);
    };
    std::thread mb_th;
    if (!mb_drivers.empty()) {
        mb_worker.run_once();  // first contact before the boot-time all_off, so modules are not UNKNOWN
        mb_th = std::thread([&mb_worker] {
            while (mb_worker.wait(50)) mb_worker.run_once();
        });
    }
    boot_engine("poweron");
    engine.set_schedule_persist([&kv](const std::string& s) { kv.set("sched_fired", s); });
    engine.set_power_persist([&kv](const std::string& s) { kv.set("pl_state", s); });
    engine.set_usage_persist([&kv](const std::string& s) { kv.set("op_counters", s); });

    gc::HostRandom rng;
    gc::Auth auth(kv, rng);
    auth.init(clock.mono_ms());
    if (!auth.has_password()) {
        printf("\n  SETUP CODE: %s   (valid 30 minutes; open the UI and set the admin password)\n\n",
               auth.setup_code().c_str());
    }

    gc::DeviceInfo info;
    info.device_id = device_id;
    info.fw_version = GC_VERSION;
    info.build = __DATE__ " " __TIME__;
    info.board = "simulator";
    info.simulated = true;
    info.hw_status = "SIMULATOR";

    // MQTT (optional, loopback only)
    std::mutex mqtt_mu;
    std::unique_ptr<sim::MqttClient> mqtt;
    std::unique_ptr<gc::MqttBridge> bridge;
    std::atomic<bool> mqtt_run{false};
    std::thread mqtt_th;
    std::string mqtt_state = "disabled";
    auto stop_mqtt = [&]() {
        mqtt_run = false;
        if (mqtt_th.joinable()) mqtt_th.join();
        mqtt.reset();
        bridge.reset();
    };
    auto start_mqtt = [&](const gc::MqttCfg& mc) {
        std::lock_guard<std::mutex> lk(mqtt_mu);
        stop_mqtt();
        if (!mc.enabled) {
            mqtt_state = "disabled";
            return;
        }
        if (!is_loopback(mc.host)) {
            mqtt_state = "refused_non_loopback_broker";
            fprintf(stderr, "MQTT: refusing non-loopback broker '%s' (simulator safety rule)\n", mc.host.c_str());
            return;
        }
        sim::MqttOptions o;
        o.host = mc.host;
        o.port = mc.port;
        o.client_id = mc.client_id.empty() ? info.device_id : mc.client_id;
        o.username = mc.username;
        kv.get("mqtt_pw", o.password);
        o.will_topic = mc.base_topic + "/" + info.device_id + "/availability";  // LWT, same as bridge
        mqtt.reset(new sim::MqttClient(o));
        bridge.reset(new gc::MqttBridge(engine, info, *mqtt, &log, &sensors, &flow));
        bridge->configure(mc);
        sim::MqttClient* c = mqtt.get();
        gc::MqttBridge* b = bridge.get();
        c->on_connect = [&clock, b] { b->on_connected(clock.mono_ms()); };
        c->on_disconnect = [b] { b->on_disconnected(); };
        c->on_message = [&clock, b](const std::string& t, const std::string& p, bool r, bool d) {
            b->on_message(t, p, r, d, clock.mono_ms());
        };
        c->on_tick = [&clock, b] { b->poll(clock.mono_ms()); };
        mqtt_state = "enabled";
        mqtt_run = true;
        mqtt_th = std::thread([c, &mqtt_run] { c->run(mqtt_run); });
    };

    // SIMULATED local signalling (status LED + buzzer): the same planner as the device, no hardware.
    struct SimSignalOutput : gc::ISignalOutput {
        std::atomic<uint32_t> beeps{0};
        uint16_t last_hz = 0;
        void set_led(gc::Rgb) override {}
        void set_buzzer(uint16_t hz) override {
            if (hz && !last_hz) ++beeps;
            last_hz = hz;
        }
    } sig_out;
    gc::SignalRunner signals(sig_out, 4000);  // CONFIG_GC_BUZZER_FREQ_HZ (HIL-25)

    // SIMULATED status display (ADR-061): the runner of the device, the image only goes to GET display.
    // POST sim/display {"online":false} = unplugged.
    struct SimPanel : gc::IDisplayPanel {
        std::atomic<bool> online{true};
        bool begin(gc::DisplayChip, uint8_t address, bool, uint8_t& found) override {
            found = address ? address : 0x3C;
            return online;
        }
        bool write_page(uint8_t, const uint8_t*) override { return online; }
        bool set_contrast(uint8_t) override { return online; }
        bool set_power(bool) override { return online; }
        void end() override {}
    } sim_panel;
    gc::DisplaySources display_src;
    display_src.sensors = [&sensors] { return sensors.read(); };
    display_src.net = [&] {
        gc::DisplayNet n{"LAN", "127.0.0.1", false, false};
        std::unique_lock<std::mutex> lk(mqtt_mu, std::try_to_lock);
        n.mqtt_enabled = lk && bridge;
        n.mqtt_connected = lk && bridge && bridge->stats().connected;
        return n;
    };
    display_src.version = GC_VERSION;
    gc::DisplayRunner display(sim_panel, std::move(display_src));

    gc::ApiHooks hooks;
    hooks.display = [&display] { return &display; };
    hooks.signals_status = [&signals](cJSON* o) { gc::add_signal_status(o, signals.status(), true); };
    hooks.signals_test = [&signals] { signals.request_test(); };
    hooks.persist_config = [&store](const std::string& p, uint32_t rev) { return store.save(p, rev); };
    std::atomic<bool> mqtt_restart{false};
    hooks.rs485 = &rs485;
    hooks.sensors = &sensors;
    hooks.flow = &flow;
    hooks.config_applied = [&mqtt_restart, &rs485, &sensors, &flow](const gc::Config& before, const gc::Config& after) {
        const gc::MqttCfg &a = before.mqtt, &b = after.mqtt;
        if (a.enabled != b.enabled || a.host != b.host || a.port != b.port || a.username != b.username ||
            a.client_id != b.client_id || a.base_topic != b.base_topic || a.discovery != b.discovery ||
            a.discovery_prefix != b.discovery_prefix || a.allow_arm != b.allow_arm)
            mqtt_restart = true;
        rs485.configure(after.rs485);
        sensors.configure(after.sensors);
        flow.configure(after.flow);
    };
    hooks.set_mqtt_password = [&kv, &mqtt_restart](const std::string& pw) {
        bool ok = pw.empty() ? kv.erase("mqtt_pw") : kv.set("mqtt_pw", pw);
        mqtt_restart = true;
        return ok;
    };
    hooks.mqtt_password_set = [&kv] {
        std::string s;
        return kv.get("mqtt_pw", s) && !s.empty();
    };
    // Wi-Fi (ADR-033): the simulator has no radio; it stores the secret so the panel flow can be tried.
    hooks.set_wifi_password = [&kv](const std::string& pw) { return pw.empty() ? kv.erase("wifi_pw") : kv.set("wifi_pw", pw); };
    hooks.wifi_password_set = [&kv] {
        std::string s;
        return kv.get("wifi_pw", s) && !s.empty();
    };
    // SIMULATED firmware update: the router runs the real checks (session, maintenance lock, image kind,
    // SHA-256); this writer only parses the ESP image header and app descriptor. Nothing is flashed, nothing restarts.
    struct SimOtaWriter : gc::OtaWriter {
        std::atomic<uint32_t>* uploads;
        std::string head;
        explicit SimOtaWriter(std::atomic<uint32_t>* u) : uploads(u) {}
        bool begin(size_t, std::string&) override { return true; }
        bool write(const uint8_t* d, size_t n, std::string&) override {
            if (head.size() < 112) head.append(reinterpret_cast<const char*>(d), std::min(n, 112 - head.size()));
            return true;
        }
        bool finish(std::string& version, std::string& err) override {
            // ESP image: magic 0xE9; app descriptor (magic 0xABCD5432) after the image and first segment headers.
            static const char kDescMagic[4] = {'\x32', '\x54', '\xcd', '\xab'};
            if (head.size() < 112 || static_cast<uint8_t>(head[0]) != 0xE9 || head.compare(32, 4, kDescMagic, 4) != 0) {
                err = "not_an_esp_app_image";
                return false;
            }
            std::string project(head.c_str() + 80, strnlen(head.c_str() + 80, 32));
            if (project != "gardencontrol") {
                err = "project_mismatch";
                return false;
            }
            version.assign(head.c_str() + 48, strnlen(head.c_str() + 48, 32));
            ++*uploads;
            return true;
        }
        bool activate(std::string&) override { return true; }
        void abort() override {}
    };
    static std::atomic<uint32_t> ota_uploads{0};
    hooks.ota_writer = [] { return std::unique_ptr<gc::OtaWriter>(new SimOtaWriter(&ota_uploads)); };
    hooks.ota_max_size = [] { return static_cast<size_t>(0x300000); };  // ota_1 size in partitions.csv
    hooks.ota_restart = [] { return false; };
    if (history_ok)
        hooks.history_query = [&history](uint32_t a, uint32_t b, size_t l, bool t) { return history.query(a, b, l, t); };
    hooks.diagnostics = [&](cJSON* o) {
        cJSON* wj = cJSON_AddObjectToObject(o, "wifi");
        gc::jadd_bool(wj, "simulated", true);
        gc::jadd_str(wj, "note", "no radio in the simulator; network.mode only stored");
        cJSON* oj = cJSON_AddObjectToObject(o, "ota");
        gc::jadd_bool(oj, "simulated", true);
        gc::jadd_int(oj, "uploads_accepted", ota_uploads.load());
        gc::HistoryStats hs = history.stats();
        cJSON* h = cJSON_AddObjectToObject(o, "history");
        gc::jadd_bool(h, "persistent", hs.mounted);
        gc::jadd_int(h, "capacity_events", static_cast<int64_t>(hs.capacity_records));
        gc::jadd_int(h, "oldest_seq", hs.oldest_seq);
        gc::jadd_int(h, "newest_seq", hs.newest_seq);
        gc::jadd_int(h, "queued", hs.queued);
        gc::jadd_int(h, "dropped", hs.dropped);
        gc::jadd_int(h, "write_errors", hs.write_errors);
        gc::jadd_int(h, "torn_records", hs.skipped_records);
        cJSON* s = cJSON_AddObjectToObject(o, "simulator");
        gc::jadd_int(s, "outputs", n_out);
        gc::jadd_int(s, "inputs", n_in);
        gc::jadd_int(s, "time_offset_s", clock.offset_s());
        gc::jadd_int(s, "physical_local", local.physical());
        if (ext) gc::jadd_int(s, "physical_ext", ext->physical());
        gc::jadd_int(s, "buzzer_beeps", sig_out.beeps.load());
        if (!sim_bus.slaves.empty()) {
            cJSON* mb = cJSON_AddObjectToObject(o, "modbus");
            gc::ModbusStats ms = mb_master.stats();
            gc::jadd_bool(mb, "simulated", true);
            gc::jadd_int(mb, "modules", static_cast<int64_t>(sim_bus.slaves.size()));
            gc::jadd_int(mb, "requests", ms.requests);
            gc::jadd_int(mb, "ok", ms.ok);
            gc::jadd_int(mb, "timeouts", ms.timeouts);
            gc::jadd_int(mb, "crc_errors", ms.crc_errors);
            gc::jadd_int(mb, "exceptions", ms.exceptions);
            gc::jadd_int(mb, "retries", ms.retries);
            gc::jadd_bool(mb, "outputs_locked", mb_worker.outputs_locked());
            cJSON* coils = cJSON_AddArrayToObject(mb, "coils");
            for (auto& sl : sim_bus.slaves) cJSON_AddItemToArray(coils, cJSON_CreateNumber(sl->coils()));
            cJSON* mods = cJSON_AddArrayToObject(mb, "worker");
            for (const gc::ModbusModuleStatus& st : mb_worker.status()) {
                cJSON* x = cJSON_CreateObject();
                gc::jadd_str(x, "id", st.id);
                gc::jadd_int(x, "address", st.address);
                gc::jadd_bool(x, "online", st.online);
                gc::jadd_int(x, "desired", st.desired);
                gc::jadd_int(x, "confirmed", st.confirmed);
                gc::jadd_bool(x, "pending", st.pending);
                if (st.ever_confirmed) gc::jadd_int(x, "confirmed_age_ms", static_cast<int64_t>(st.confirmed_age_ms));
                gc::jadd_int(x, "version", st.version);
                gc::jadd_int(x, "failed_cycles", st.failed_cycles);
                gc::jadd_int(x, "unsolicited_off", st.unsolicited_off);
                cJSON_AddItemToArray(mods, x);
            }
        }
        gc::jadd_int(s, "max_simultaneous_local", local.max_simultaneous());
        cJSON* m = cJSON_AddObjectToObject(o, "mqtt");
        std::lock_guard<std::mutex> lk(mqtt_mu);
        gc::jadd_str(m, "state", mqtt_state);
        if (bridge) {
            gc::MqttStats st = bridge->stats();
            gc::jadd_bool(m, "connected", st.connected);
            gc::jadd_int(m, "connects", st.connects);
            gc::jadd_int(m, "rx", st.rx);
            gc::jadd_int(m, "commands", st.commands);
            gc::jadd_int(m, "rejected_retained", st.rejected_retained);
            gc::jadd_int(m, "rejected_dup", st.rejected_dup);
            gc::jadd_int(m, "rejected_window", st.rejected_window);
            gc::jadd_int(m, "rejected_stale", st.rejected_stale);
            gc::jadd_int(m, "rejected_invalid", st.rejected_invalid);
            gc::jadd_int(m, "rejected_rate", st.rejected_rate);
            gc::jadd_int(m, "events_published", st.events_published);
            gc::jadd_int(m, "event_gaps", st.event_gaps);
            gc::jadd_int(m, "publish_lost", st.publish_lost);
            gc::jadd_str(m, "last_error", mqtt ? mqtt->last_error() : std::string());
        }
    };
    hooks.sim = [&](const gc::HttpRequest& r, const std::string& sub) -> gc::HttpResponse {
        if (r.method != "POST") return gc::ApiRouter::error(405, "method_not_allowed");
        gc::Json body = gc::Json::parse(r.body.empty() ? std::string("{}") : r.body);
        if (!body || !cJSON_IsObject(body.get())) return gc::ApiRouter::error(400, "bad_json");
        gc::Errors errs;
        gc::Json out = gc::Json::object();
        if (sub == "input") {
            int64_t ch = 0;
            bool active = false;
            if (!gc::jget_int(body.get(), "channel", 1, n_in, ch, errs, "", true) ||
                !gc::jget_bool(body.get(), "active", active, errs, "", true))
                return gc::ApiRouter::error(400, "bad_request");
            di.set(static_cast<uint8_t>(ch), active);
        } else if (sub == "fault") {
            std::string f;
            int64_t ch = 0;
            if (!gc::jget_str(body.get(), "fault", 16, f, errs, "", true)) return gc::ApiRouter::error(400, "bad_request");
            if (f == "clear") {
                for (gc::FakeOutputDriver* d : {&local, ext.get()}) {
                    if (!d) continue;
                    d->fail_writes(false);
                    d->fail_reads(false);
                    for (uint8_t c = 1; c <= d->channel_count(); ++c) {
                        d->stick_on(c, false);
                        d->corrupt_register(c, false);
                    }
                }
                di.fail(false);
                for (auto& sl : sim_bus.slaves) {
                    sl->set_offline(false);
                    sl->corrupt_replies(0);
                    sl->ignore_writes(false);
                }
            } else if (f == "inputs") {
                di.fail(true);
            } else {
                if (!gc::jget_int(body.get(), "channel", 1, n_out, ch, errs, "", true))
                    return gc::ApiRouter::error(400, "bad_request");
                if (ch > 8 && !sim_bus.slaves.empty()) {
                    // Modbus module faults apply to the whole module that owns the channel.
                    gc::FakeModbusRelaySlave& sl = *sim_bus.slaves[static_cast<size_t>((ch - 9) / 8)];
                    if (f == "write") sl.set_offline(true);          // bus/module lost: timeouts
                    else if (f == "read") sl.corrupt_replies(1000000);  // noisy bus: CRC errors
                    else if (f == "stick" || f == "register") sl.ignore_writes(true);  // ACK without switching
                    else return gc::ApiRouter::error(400, "bad_request", "fault: write|read|stick|register|inputs|clear");
                    gc::jadd_str(out.get(), "modbus_fault", f);
                } else {
                    gc::FakeOutputDriver* d = ch <= 8 ? &local : ext.get();
                    uint8_t c = static_cast<uint8_t>(ch <= 8 ? ch : ch - 8);
                    if (f == "write") d->fail_writes(true);
                    else if (f == "read") d->fail_reads(true);
                    else if (f == "stick") d->stick_on(c, true);
                    else if (f == "register") d->corrupt_register(c, true);
                    else return gc::ApiRouter::error(400, "bad_request", "fault: write|read|stick|register|inputs|clear");
                }
            }
        } else if (sub == "time") {
            int64_t adv = 0;
            bool valid = true;
            if (cJSON_GetObjectItemCaseSensitive(body.get(), "advance_s")) {
                if (!gc::jget_int(body.get(), "advance_s", -86400 * 400LL, 86400 * 400LL, adv, errs, "", true))
                    return gc::ApiRouter::error(400, "bad_request");
                clock.set_offset_s(clock.offset_s() + adv);
            }
            if (cJSON_GetObjectItemCaseSensitive(body.get(), "valid")) {
                if (!gc::jget_bool(body.get(), "valid", valid, errs, "", true))
                    return gc::ApiRouter::error(400, "bad_request");
                clock.set_valid(valid);
            }
            gc::jadd_int(out.get(), "offset_s", clock.offset_s());
        } else if (sub == "display") {
            bool online = true;
            gc::jget_bool(body.get(), "online", online, errs, "", false);
            if (!errs.empty()) return gc::ApiRouter::error(400, "bad_request");
            sim_panel.online = online;
        } else if (sub == "flow") {
            // Pulse rate of the sensor; "fault": the pulse counter itself stops working.
            double hz = pulse_hz;
            bool fault = false;
            gc::jget_num(body.get(), "hz", 0, 1000, hz, errs, "", false);
            gc::jget_bool(body.get(), "fault", fault, errs, "", false);
            if (!errs.empty()) return gc::ApiRouter::error(400, "bad_request");
            pulse_hz = hz;
            pulses.fail(fault);
        } else if (sub == "rs485") {
            // The simulated analog module: cable cut (online=false), the reading of one input and the range the input is
            // set to (vendor's codes, 2 = 0-20 mA, 3 = 4-20 mA; like the module, 3 reports nothing below 4 mA).
            // "second": a new module with the factory address is plugged in (true) or taken away (false).
            bool online = true, second = false;
            const bool has_second = cJSON_GetObjectItemCaseSensitive(body.get(), "second") != nullptr;
            gc::jget_bool(body.get(), "second", second, errs, "", has_second);
            int64_t ch = 1, value = 0, range = 2;
            const bool has_range = cJSON_GetObjectItemCaseSensitive(body.get(), "range") != nullptr;
            const bool has_value = cJSON_GetObjectItemCaseSensitive(body.get(), "value") != nullptr;
            gc::jget_bool(body.get(), "online", online, errs, "", false);
            gc::jget_int(body.get(), "channel", 1, 8, ch, errs, "", has_value || has_range);
            gc::jget_int(body.get(), "range", 0, 4, range, errs, "", has_range);
            gc::jget_int(body.get(), "value", 0, 65535, value, errs, "", has_value);
            if (!errs.empty()) return gc::ApiRouter::error(400, "bad_request");
            rs485_port.analog.set_offline(!online);
            if (has_second) {
                if (second) rs485_port.second.set_address(gc::kRs485FactoryAddress);
                rs485_port.second.set_offline(!second);
            }
            if (has_range) rs485_port.analog.set_range(static_cast<uint8_t>(ch), static_cast<uint16_t>(range));
            if (has_value) rs485_port.analog.set_value(static_cast<uint8_t>(ch), static_cast<uint16_t>(value));
        } else if (sub == "reboot") {
            std::unique_lock<std::mutex> lk(reboot_mu);
            uint32_t want = ++reboot_req;
            if (!reboot_cv.wait_for(lk, std::chrono::seconds(5), [&] { return reboot_done >= want; }))
                return gc::ApiRouter::error(503, "timeout");
        } else {
            return gc::ApiRouter::error(404, "not_found");
        }
        gc::jadd_bool(out.get(), "ok", true);
        gc::jadd_int(out.get(), "physical_local", local.physical());
        return gc::ApiRouter::json(200, out);
    };

    gc::ApiRouter api(engine, log, auth, info, inv, hooks);

    std::thread engine_th([&] {
        while (g_running) {
            engine.step(20);
            std::lock_guard<std::mutex> lk(reboot_mu);
            if (reboot_done != reboot_req) {
                boot_engine("sim_reboot");
                display.restart();
                reboot_done = reboot_req;
                reboot_cv.notify_all();
            }
        }
    });

    std::thread signals_th([&] {
        while (g_running) {
            signals.step(clock.mono_ms(), engine.snapshot(), log);
            std::this_thread::sleep_for(std::chrono::milliseconds(gc::SignalRunner::kPeriodMs));
        }
    });

    std::thread display_th([&] {
        while (g_running) {
            display.step(clock.mono_ms(), engine.snapshot(), log);
            std::this_thread::sleep_for(std::chrono::milliseconds(gc::DisplayRunner::kPeriodMs));
        }
    });

    std::thread flow_th([&] {
        double part = 0;  // of the next pulse
        uint64_t last = clock.mono_ms(), sampled = last;
        while (g_running) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            const uint64_t now = clock.mono_ms();
            part += pulse_hz * static_cast<double>(now - last) / 1000.0;
            last = now;
            const uint32_t whole = static_cast<uint32_t>(part);
            pulses.add(whole);
            part -= whole;
            if (now - sampled < gc::FlowMeter::kPeriodMs) continue;
            sampled = now;
            flow.step(now, clock.wall());
        }
    });

    sim::HttpServer http(hc, [&api](const gc::HttpRequest& r) { return api.handle(r); });
    std::string err;
    if (!http.start(err)) {
        fprintf(stderr, "HTTP server failed on %s:%u: %s\n", hc.bind.c_str(), hc.port, err.c_str());
        g_running = false;
        engine_th.join();
        signals_th.join();
        display_th.join();
        flow_th.join();
        mb_worker.stop();
        if (mb_th.joinable()) mb_th.join();
        rs485.stop();
        rs485_th.join();
        return 1;
    }
    printf("  UI:   http://%s:%u/   (outputs=%d inputs=%d data=%s)\n", hc.bind.c_str(), hc.port, n_out, n_in,
           data_dir.c_str());
    fflush(stdout);

    start_mqtt(engine.snapshot()->config->mqtt);
    while (g_running) {
        usleep(100000);
        if (mqtt_restart.exchange(false)) start_mqtt(engine.snapshot()->config->mqtt);
        history.pump(64);
    }
    printf("shutting down\n");
    http.stop();
    {
        std::lock_guard<std::mutex> lk(mqtt_mu);
        if (bridge && mqtt && mqtt->connected()) mqtt->publish(bridge->availability_topic(), "offline", 1, true);
        stop_mqtt();
    }
    engine_th.join();
    signals_th.join();
    display_th.join();
    flow_th.join();
    rs485.stop();
    rs485_th.join();
    // Leave every simulated output off, as the device would on shutdown.
    outs.all_off(clock.mono_ms());
    mb_worker.stop();
    if (mb_th.joinable()) mb_th.join();
    mb_worker.run_once();  // apply the final all-off on the simulated bus
    while (history.pump(64)) {
    }
    return 0;
}
