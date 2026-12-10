#include "gcp/app.hpp"
#include "gcp/board.hpp"
#include "sdkconfig.h"

extern "C" void app_main(void) {
    // Relays are forced OFF before anything else runs.
    gcp::board_early_init();
#if CONFIG_GC_COMMISSIONING
    gcp::run_commissioning();
#else
    gcp::run_controller();
#endif
}
