#pragma once

#include <memory>

#include "gc/engine.hpp"
#include "gc/events.hpp"
#include "gc/safe_outputs.hpp"
#include "gc/storage.hpp"
#include "gcp/board.hpp"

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
};

App& app();
void run_controller();      // never returns
void run_commissioning();   // never returns

}  // namespace gcp
