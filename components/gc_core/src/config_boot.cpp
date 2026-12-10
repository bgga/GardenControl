#include "gc/config_boot.hpp"

namespace gc {

ConfigBootResult load_boot_config(ConfigStore& store, const Inventory& inv, BootInfo& bi) {
    ConfigBootResult r;
    std::string payload;
    uint32_t rev = 0;
    r.load = store.load(payload, rev);
    if (r.load == ConfigStore::Load::Ok || r.load == ConfigStore::Load::Recovered) {
        auto c = std::make_shared<Config>();
        Errors errs;
        if (config_from_text(payload, *c, errs) && validate_config(*c, inv, errs)) {
            c->revision = rev;
            bi.config_loaded = true;
            r.cfg = c;
            return r;
        }
        if (!errs.empty()) r.error = errs[0].path + " " + errs[0].code;
        bi.config_corrupt = true;
    } else if (r.load == ConfigStore::Load::Corrupt) {
        bi.config_corrupt = true;
    }
    auto d = std::make_shared<Config>(default_config(inv));
    d->revision = store.max_revision();
    r.cfg = d;
    return r;
}

}  // namespace gc
