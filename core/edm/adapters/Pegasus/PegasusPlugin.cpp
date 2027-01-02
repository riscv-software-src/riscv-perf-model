#include "edm/EDMPluginABI.h"
#include "Pegasus.hpp"

#include <sparta/kernel/SleeperThread.hpp>

#include <cstdio>
#include <exception>

/*
 * Pegasus EDM plugin entry points.
*/


extern "C"
{
    __attribute__((visibility("default"))) const EDMPluginInfo* edm_plugin_info()
    {
        static const EDMPluginInfo info{EDM_PLUGIN_ABI_VERSION, "pegasus"};
        return &info;
    }

    __attribute__((visibility("default")))::olympia::edm::EDMInterface*
    edm_plugin_create(const char* config_file, const char* workload)
    {
        try
        {
            return new ::olympia::edm::PegasusAdapter(config_file ? config_file : "",
                                                      workload ? workload : "");
        }
        catch (const std::exception & e)
        {
            std::fprintf(stderr, "edm_pegasus_plugin: PegasusAdapter threw: %s\n", e.what());
            return nullptr;
        }
    }
}
