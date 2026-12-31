#pragma once

#include <memory>

#include "gc/engine.hpp"
#include "gc/events.hpp"
#include "gc/flow.hpp"
#include "gc/history_store.hpp"
#include "gc/safe_outputs.hpp"
#include "gc/signals.hpp"
#include "gc/storage.hpp"
#include "gcp/board.hpp"
#include "gcp/drivers.hpp"

namespace gcp {

// Controller firmware runtime (single instance).
struct App {
    explicit App(Board& b);
    Board& board;
    gc::SafeOutputs outs;
    gc::EventLog log;
    gc::Engine engine;
    NvsKv kv;
    gc::ConfigStore store;
    gc::Inventory inv;
    PartitionFlash hist_flash;
    gc::HistoryStore history;
    bool history_ok = false;
    PulseCounter pulses;
    gc::FlowMeter flow;  // sampled by the service task (net.cpp)
};

App& app();
// Local signalling task (status LED + buzzer), priority below every control task. nullptr before start.
void signals_start(App& a);
gc::SignalRunner* signals_runner();
uint32_t alloc_failures();  // failed heap allocations since boot
void run_controller();      // never returns
void run_commissioning();   // never returns

}  // namespace gcp
