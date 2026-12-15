// Build the iPad paths against Foundation on the Mac without an app container or game data.
#import "../runtime/platform/ipad.m"
#include "config.h"
#include <assert.h>
#include <string.h>

void rt_log(const char *fmt, ...) { (void)fmt; }

int main(void) {
    @autoreleasepool {
        assert(!strcmp(heat_label(NSProcessInfoThermalStateNominal), "정상"));
        assert(!strcmp(heat_label(NSProcessInfoThermalStateFair), "약간 높음"));
        assert(!strcmp(heat_label(NSProcessInfoThermalStateSerious), "높음"));
        assert(!strcmp(heat_label(NSProcessInfoThermalStateCritical), "매우 높음"));
        unsetenv("MHGU_PIPE_WORKERS");
        unsetenv("MHGU_WARM_WORKERS");
        ipad_power_init();
        assert(!strcmp(getenv("MHGU_PIPE_WORKERS"), "3"));
        assert(!strcmp(getenv("MHGU_WARM_WORKERS"), "1"));
        assert(strlen(ipad_thermal_label()));
        Config defaults = config_defaults();
        assert(defaults.anisotropy == 2 && defaults.shader_prewarm == 1);
        for (uint64_t ns = 50000; ns <= 4000000; ns *= 2) {
            uint64_t until = plat_now_ns() + ns;
            plat_sleep_until_ns(until);
            assert(plat_now_ns() >= until);
        }
        puts("iPad graphics defaults, four thermal levels and timer deadlines: OK");
    }
}
