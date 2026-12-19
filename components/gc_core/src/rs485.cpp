#include "gc/rs485.hpp"

#include <algorithm>
#include <chrono>

namespace gc {

namespace {

constexpr uint8_t kReadHolding = 0x03, kReadInput = 0x04;
constexpr uint16_t kRegInputs = 0x0000, kRegRanges = 0x1000, kRegAddress = 0x4000, kRegVersion = 0x8000;
constexpr uint16_t kRangeMax = 4;
constexpr uint16_t kQty = static_cast<uint16_t>(kRs485Channels);

bool ranges_valid(const std::array<uint16_t, kRs485Channels>& r) {
    return std::all_of(r.begin(), r.end(), [](uint16_t v) { return v <= kRangeMax; });
}

const char* unit_of(uint16_t range) {
    if (range <= 1) return "mV";
    return range <= 3 ? "uA" : "raw";
}

const char* to_string(Rs485ScanState s) {
    switch (s) {
        case Rs485ScanState::Idle: return "idle";
        case Rs485ScanState::Running: return "running";
        case Rs485ScanState::Done: return "done";
    }
    return "idle";
}

const char* to_string(Rs485AssignState s) {
    switch (s) {
        case Rs485AssignState::Idle: return "idle";
        case Rs485AssignState::Running: return "running";
        case Rs485AssignState::Done: return "done";
        case Rs485AssignState::Failed: return "failed";
    }
    return "idle";
}

}  // namespace

const char* to_string(Rs485BusState s) {
    switch (s) {
        case Rs485BusState::Off: return "off";
        case Rs485BusState::Starting: return "starting";
        case Rs485BusState::Ok: return "ok";
        case Rs485BusState::PortError: return "port_error";
    }
    return "off";
}

Rs485Manager::Rs485Manager(IRs485Port& port, IClock& clock)
    : port_(port), clock_(clock), bus_(port, kTimeoutMs, 1), scan_bus_(port, kScanTimeoutMs, 0) {}

void Rs485Manager::configure(const Rs485Cfg& cfg) {
    {
        std::lock_guard<std::mutex> lk(mu_);
        // Results of a scan with other line settings would mislead; a changed module list keeps them.
        if (!cfg.enabled || cfg.baud != cfg_.baud || cfg.parity != cfg_.parity) {
            scan_ = Rs485ScanStatus();
            if (assign_.state == Rs485AssignState::Running) {
                assign_.state = Rs485AssignState::Failed;
                assign_.error = "bus_changed";
            }
        }
        if (cfg.enabled && state_ != Rs485BusState::Ok) state_ = Rs485BusState::Starting;
        cfg_ = cfg;
        cfg_pending_ = true;
    }
    cv_.notify_all();
}

std::string Rs485Manager::request_scan(uint32_t first, uint32_t last) {
    if (first < 1 || last > static_cast<uint32_t>(kMaxRs485Address) || first > last) return "bad_request";
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (!cfg_.enabled || state_ == Rs485BusState::PortError) return "rs485_disabled";
        if (scan_.state == Rs485ScanState::Running || assign_.state == Rs485AssignState::Running) return "rs485_busy";
        scan_ = Rs485ScanStatus();
        scan_.state = Rs485ScanState::Running;
        scan_.first = scan_.next = static_cast<uint8_t>(first);
        scan_.last = static_cast<uint8_t>(last);
    }
    cv_.notify_all();
    return std::string();
}

std::string Rs485Manager::request_assign(uint32_t address) {
    if (address < 1 || address > static_cast<uint32_t>(kMaxRs485Address)) return "bad_request";
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (!cfg_.enabled || state_ == Rs485BusState::PortError) return "rs485_disabled";
        if (scan_.state == Rs485ScanState::Running || assign_.state == Rs485AssignState::Running) return "rs485_busy";
        assign_ = Rs485AssignStatus();
        assign_.state = Rs485AssignState::Running;
        assign_.from = static_cast<uint8_t>(address);
    }
    cv_.notify_all();
    return std::string();
}

Rs485Status Rs485Manager::status() const {
    Rs485Status s;
    s.stats = bus_.stats();
    s.echo = port_.echo();
    const uint64_t now = clock_.mono_ms();
    std::lock_guard<std::mutex> lk(mu_);
    s.bus = state_;
    s.baud = cfg_.baud;
    s.parity = cfg_.parity;
    s.scan = scan_;
    s.assign = assign_;
    for (const Module& m : modules_) {
        s.modules.push_back(m.st);
        s.modules.back().age_ms = now > m.st.sample_ms ? now - m.st.sample_ms : 0;
    }
    return s;
}

bool Rs485Manager::wait() {
    std::unique_lock<std::mutex> lk(mu_);
    if (!stop_ && !cfg_pending_ && scan_.state != Rs485ScanState::Running) {
        const bool assigning = assign_.state == Rs485AssignState::Running;
        const bool polling = assigning || (state_ == Rs485BusState::Ok && !modules_.empty());
        cv_.wait_for(lk, std::chrono::milliseconds(polling ? 100 : 1000), [this, assigning] {
            return stop_ || cfg_pending_ || scan_.state == Rs485ScanState::Running ||
                   (!assigning && assign_.state == Rs485AssignState::Running);
        });
    }
    return !stop_;
}

void Rs485Manager::stop() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        stop_ = true;
    }
    cv_.notify_all();
}

void Rs485Manager::run_once() {
    Rs485Cfg cfg;
    bool changed = false;
    {
        std::lock_guard<std::mutex> lk(mu_);
        changed = cfg_pending_;
        cfg_pending_ = false;
        if (changed) cfg = cfg_;
    }
    if (changed) apply(cfg);
    if (!port_open_) return;
    const uint64_t now = clock_.mono_ms();
    for (size_t i = 0; i < modules_.size(); ++i)
        if (modules_[i].st.cfg.enabled && now >= modules_[i].next_poll_ms) poll(i, now);
    scan_step();
    assign_step(now);
}

void Rs485Manager::apply(const Rs485Cfg& cfg) {
    if (port_open_ && (!cfg.enabled || cfg.baud != open_baud_ || cfg.parity != open_parity_)) {
        port_.close();
        port_open_ = false;
    }
    if (cfg.enabled && !port_open_) {
        port_open_ = port_.open(cfg.baud, cfg.parity);
        open_baud_ = cfg.baud;
        open_parity_ = cfg.parity;
    }
    std::vector<Module> next;
    if (cfg.enabled) {
        for (const Rs485ModuleCfg& mc : cfg.modules) {
            Module m;
            // A renamed module keeps its readings; a module switched on again starts afresh.
            for (const Module& old : modules_)
                if (old.st.cfg.address == mc.address && old.st.cfg.type == mc.type && old.st.cfg.enabled && mc.enabled) m = old;
            m.st.cfg = mc;
            next.push_back(std::move(m));
        }
    }
    std::lock_guard<std::mutex> lk(mu_);
    modules_ = std::move(next);
    if (!cfg.enabled) state_ = Rs485BusState::Off;
    else state_ = port_open_ ? Rs485BusState::Ok : Rs485BusState::PortError;
    if (!port_open_) scan_ = Rs485ScanStatus();
    ++polls_;
}

void Rs485Manager::poll(size_t index, uint64_t now) {
    Module m = modules_[index];  // the worker is the only writer: work on a copy, publish it below
    const uint8_t addr = m.st.cfg.address;
    std::array<uint16_t, kRs485Channels> v{};
    if (bus_.read_registers(addr, kReadInput, kRegInputs, kQty, v.data()) == ModbusReply::Ok) {
        // The unit of a reading depends on the range code: read the codes before the first reading is published,
        // after every reconnection (the module may have been replaced) and then periodically.
        if (!m.st.online || !m.st.ranges_known || now >= m.next_info_ms) {
            std::array<uint16_t, kRs485Channels> r{};
            if (bus_.read_registers(addr, kReadHolding, kRegRanges, kQty, r.data()) == ModbusReply::Ok && ranges_valid(r)) {
                m.st.ranges = r;
                m.st.ranges_known = true;
                m.next_info_ms = now + kInfoMs;
            } else if (!m.st.online) {
                m.st.ranges_known = false;  // possibly another module: the old codes prove nothing
            }
            uint16_t ver = 0;
            if (bus_.read_registers(addr, kReadHolding, kRegVersion, 1, &ver) == ModbusReply::Ok) m.st.version = ver;
        }
        m.st.values = v;
        m.st.ever = true;
        m.st.online = true;
        m.fails = 0;
        m.st.sample_ms = clock_.mono_ms();
        if (++samples_ == 0) ++samples_;  // 0 means "no sample"
        m.st.sample = samples_;
    } else {
        ++m.st.failed_polls;
        if (m.fails < kOfflineAfter) ++m.fails;
        if (m.fails >= kOfflineAfter) m.st.online = false;
    }
    // Keep polling quickly until the module is known to be gone.
    m.next_poll_ms = now + (m.st.online || m.fails < kOfflineAfter ? kPollMs : kOfflinePollMs);
    std::lock_guard<std::mutex> lk(mu_);
    modules_[index] = std::move(m);
    ++polls_;
}

void Rs485Manager::scan_step() {
    uint8_t addr = 0;
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (scan_.state != Rs485ScanState::Running || cfg_pending_) return;
        addr = scan_.next;
    }
    Rs485Found f;
    f.address = addr;
    uint16_t v = 0;
    // Any valid reply proves a device, an exception included: not every device has this register.
    const ModbusReply r = scan_bus_.read_registers(addr, kReadHolding, kRegAddress, 1, &v);
    const bool found = r == ModbusReply::Ok || r == ModbusReply::Exception;
    if (found) {
        std::array<uint16_t, kRs485Channels> a{};
        f.analog8 = scan_bus_.read_registers(addr, kReadInput, kRegInputs, kQty, a.data()) == ModbusReply::Ok &&
                    scan_bus_.read_registers(addr, kReadHolding, kRegRanges, kQty, a.data()) == ModbusReply::Ok &&
                    ranges_valid(a);
        if (scan_bus_.read_registers(addr, kReadHolding, kRegVersion, 1, &v) == ModbusReply::Ok) f.version = v;
    }
    std::lock_guard<std::mutex> lk(mu_);
    if (scan_.state != Rs485ScanState::Running || scan_.next != addr) return;  // reconfigured meanwhile
    if (found) scan_.found.push_back(f);
    else if (r == ModbusReply::Garbled) ++scan_.garbled;
    if (addr >= scan_.last) scan_.state = Rs485ScanState::Done;
    else ++scan_.next;
}

void Rs485Manager::finish_assign(const char* error) {
    assign_written_ = false;
    std::lock_guard<std::mutex> lk(mu_);
    if (assign_.state != Rs485AssignState::Running) return;  // the bus was reconfigured meanwhile
    assign_.state = *error ? Rs485AssignState::Failed : Rs485AssignState::Done;
    assign_.error = error;
    if (*error) return;
    for (Rs485Found& f : scan_.found)
        if (f.address == assign_.from) f.address = assign_.to;
    std::sort(scan_.found.begin(), scan_.found.end(),
              [](const Rs485Found& a, const Rs485Found& b) { return a.address < b.address; });
}

// Checks the module, finds a free address and sends the change. Returns "" or the reason it was not sent.
const char* Rs485Manager::start_assign(uint8_t from, uint8_t& to) {
    std::array<uint16_t, kRs485Channels> a{};
    uint16_t v = 0;
    // Two modules at one address answer together. Their readings differ sooner or later, so ask several times.
    for (int i = 0; i < 5; ++i) {
        const ModbusReply r = scan_bus_.read_registers(from, kReadInput, kRegInputs, kQty, a.data());
        if (r == ModbusReply::Timeout) return "no_module";
        if (r == ModbusReply::Exception) return "unsupported";
        if (r != ModbusReply::Ok) return "address_conflict";
    }
    if (scan_bus_.read_registers(from, kReadHolding, kRegRanges, kQty, a.data()) != ModbusReply::Ok || !ranges_valid(a) ||
        scan_bus_.read_registers(from, kReadHolding, kRegAddress, 1, &v) != ModbusReply::Ok || v != from)
        return "unsupported";
    for (int cand = kRs485FactoryAddress + 1; cand <= kMaxRs485Address && !to; ++cand) {
        const auto addr = static_cast<uint8_t>(cand);
        if (std::any_of(modules_.begin(), modules_.end(), [addr](const Module& m) { return m.st.cfg.address == addr; })) continue;
        // Free only when nobody answers, not even with noise; asked twice, because one lost frame proves nothing.
        if (scan_bus_.read_registers(addr, kReadHolding, kRegAddress, 1, &v) == ModbusReply::Timeout &&
            scan_bus_.read_registers(addr, kReadHolding, kRegAddress, 1, &v) == ModbusReply::Timeout)
            to = addr;
    }
    if (!to) return "no_free_address";
    // The reply is not trusted: whether it comes from the old or the new address is not documented. The module is
    // looked up at the new address instead. Sent once, scan_bus_ does not retry.
    return scan_bus_.write_register(from, kRegAddress, to) == ModbusReply::Exception ? "not_changed" : "";
}

void Rs485Manager::assign_step(uint64_t now) {
    uint8_t from = 0, to = 0;
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (assign_.state != Rs485AssignState::Running) {
            assign_written_ = false;
            return;
        }
        if (cfg_pending_) return;
        from = assign_.from;
        to = assign_.to;
    }
    if (!assign_written_) {
        to = 0;
        const char* e = start_assign(from, to);
        if (*e) return finish_assign(e);
        assign_written_ = true;
        assign_next_ms_ = now + kAssignCheckMs;
        assign_deadline_ms_ = now + kAssignGiveUpMs;
        std::lock_guard<std::mutex> lk(mu_);
        assign_.to = to;
        return;
    }
    if (now < assign_next_ms_) return;
    assign_next_ms_ = now + kAssignCheckMs;
    uint16_t v = 0;
    if (scan_bus_.read_registers(to, kReadHolding, kRegAddress, 1, &v) == ModbusReply::Ok && v == to) return finish_assign("");
    if (now < assign_deadline_ms_) return;
    const bool stayed = scan_bus_.read_registers(from, kReadHolding, kRegAddress, 1, &v) == ModbusReply::Ok;
    finish_assign(stayed ? "not_changed" : "module_lost");
}

Json rs485_json(const Rs485Status& s, bool simulated) {
    Json root = Json::object();
    cJSON* o = root.get();
    jadd_str(o, "bus", to_string(s.bus));
    jadd_bool(o, "simulated", simulated);
    jadd_int(o, "baud", s.baud);
    jadd_str(o, "parity", to_string(s.parity));
    jadd_bool(o, "echo", s.echo);
    cJSON* st = cJSON_AddObjectToObject(o, "stats");
    jadd_int(st, "requests", s.stats.requests);
    jadd_int(st, "ok", s.stats.ok);
    jadd_int(st, "timeouts", s.stats.timeouts);
    jadd_int(st, "crc_errors", s.stats.crc_errors);
    jadd_int(st, "bad_replies", s.stats.bad_replies);
    jadd_int(st, "exceptions", s.stats.exceptions);
    cJSON* ms = cJSON_AddArrayToObject(o, "modules");
    for (const Rs485ModuleStatus& m : s.modules) {
        cJSON* x = cJSON_CreateObject();
        jadd_int(x, "address", m.cfg.address);
        jadd_str(x, "name", m.cfg.name);
        jadd_str(x, "type", to_string(m.cfg.type));
        jadd_bool(x, "enabled", m.cfg.enabled);
        jadd_bool(x, "online", m.online);
        jadd_int(x, "version", m.version);
        jadd_int(x, "failed_polls", m.failed_polls);
        if (m.ever) {
            jadd_int(x, "age_ms", static_cast<int64_t>(m.age_ms));
            cJSON* ch = cJSON_AddArrayToObject(x, "channels");
            for (size_t i = 0; i < kRs485Channels; ++i) {
                cJSON* c = cJSON_CreateObject();
                jadd_int(c, "value", m.values[i]);
                if (m.ranges_known) {
                    jadd_int(c, "range", m.ranges[i]);
                    jadd_str(c, "unit", unit_of(m.ranges[i]));
                }
                cJSON_AddItemToArray(ch, c);
            }
        }
        cJSON_AddItemToArray(ms, x);
    }
    cJSON* sc = cJSON_AddObjectToObject(o, "scan");
    jadd_str(sc, "state", to_string(s.scan.state));
    if (s.scan.state != Rs485ScanState::Idle) {
        jadd_int(sc, "first", s.scan.first);
        jadd_int(sc, "last", s.scan.last);
        jadd_int(sc, "next", s.scan.next);
        jadd_int(sc, "garbled", s.scan.garbled);
        cJSON* fs = cJSON_AddArrayToObject(sc, "found");
        for (const Rs485Found& f : s.scan.found) {
            cJSON* x = cJSON_CreateObject();
            jadd_int(x, "address", f.address);
            jadd_str(x, "type", f.analog8 ? "analog8" : "unknown");
            jadd_int(x, "version", f.version);
            cJSON_AddItemToArray(fs, x);
        }
    }
    cJSON* as = cJSON_AddObjectToObject(o, "assign");
    jadd_str(as, "state", to_string(s.assign.state));
    if (s.assign.state != Rs485AssignState::Idle) {
        jadd_int(as, "from", s.assign.from);
        if (s.assign.to) jadd_int(as, "to", s.assign.to);
        if (*s.assign.error) jadd_str(as, "error", s.assign.error);
    }
    return root;
}

}  // namespace gc
