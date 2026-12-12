
#pragma once

#include "sparta/ports/PortSet.hpp"
#include "sparta/ports/SignalPort.hpp"
#include "sparta/ports/DataPort.hpp"
#include "sparta/events/EventSet.hpp"
#include "sparta/events/UniqueEvent.hpp"
#include "sparta/simulation/Unit.hpp"
#include "sparta/simulation/ParameterSet.hpp"
#include "sparta/simulation/TreeNode.hpp"
#include "sparta/collection/Collectable.hpp"
#include "sparta/events/StartupEvent.hpp"
#include "sparta/ports/SyncPort.hpp"
#include "sparta/resources/Pipe.hpp"
#include <string>

#include "MemoryAccessInfo.hpp"
#include "CoreTypes.hpp"
#include "FlushManager.hpp"

// Forward declarations: keep Ramulator2 headers out of this header
namespace Ramulator
{
    class IFrontEnd;
    class IMemorySystem;
}

namespace olympia_mss
{
    class MSS : public sparta::Unit
    {
    public:
        //! Parameters for MSS model
        class MSSParameterSet : public sparta::ParameterSet
        {
        public:
            // Constructor for MSSParameterSet
            MSSParameterSet(sparta::TreeNode* n):
                sparta::ParameterSet(n)
            { }
            
            PARAMETER(uint32_t, mss_latency, 5, "MSS access latency (fixed backend only)")
            PARAMETER(std::string, dram_backend, "fixed",
                "DRAM model to use: 'fixed' (mss_latency) or 'ramulator2'")
            PARAMETER(std::string, ramulator_config, "",
                "Path to a Ramulator2 YAML config (ramulator2 backend only)")
            PARAMETER(double, core_freq_mhz, 2000.0,
                "Core clock frequency in MHz, used to convert DRAM time to core cycles "
                "(ramulator2 backend only)")
        };

        // Constructor for MSS
        // node parameter is the node that represent the MSS and p is the MSS parameter set
        MSS(sparta::TreeNode* node, const MSSParameterSet* p);

        ~MSS();

        // name of this resource.
        static const char name[];


        ////////////////////////////////////////////////////////////////////////////////
        // Type Name/Alias Declaration
        ////////////////////////////////////////////////////////////////////////////////


    private:
        ////////////////////////////////////////////////////////////////////////////////
        // Input Ports
        ////////////////////////////////////////////////////////////////////////////////

        sparta::SyncInPort<olympia::MemoryAccessInfoPtr> in_mss_req_sync_
            {&unit_port_set_, "in_mss_req_sync", getClock()};


        ////////////////////////////////////////////////////////////////////////////////
        // Output Ports
        ////////////////////////////////////////////////////////////////////////////////

        sparta::SyncOutPort<bool> out_mss_ack_sync_
            {&unit_port_set_, "out_mss_ack_sync", getClock()};


        ////////////////////////////////////////////////////////////////////////////////
        // Internal States
        ////////////////////////////////////////////////////////////////////////////////
        const uint32_t mss_latency_;
        const bool use_ramulator_;
        bool mss_busy_ = false;

        // ---- Ramulator2 backend (used only when dram_backend == "ramulator2") ----
        Ramulator::IFrontEnd*     dram_frontend_ = nullptr;
        Ramulator::IMemorySystem* dram_system_   = nullptr;

        double   dram_ticks_per_cycle_ = 0.0;  // dram_freq / core_freq, e.g. 1.2
        double   dram_ticks_owed_      = 0.0;  // fractional DRAM ticks carried over
        uint64_t last_advance_cycle_   = 0;    // Olympia cycle DRAM was last advanced to
        uint32_t dram_outstanding_     = 0;    // requests accepted by Ramulator2, not done yet
        olympia::MemoryAccessInfoPtr dram_retry_req_ = nullptr; // rejected (queue full), retry next tick


        ////////////////////////////////////////////////////////////////////////////////
        // Event Handlers
        ////////////////////////////////////////////////////////////////////////////////

        // Event to handle MSS request from BIU
        sparta::UniqueEvent<> ev_handle_mss_req_
            {&unit_event_set_, "handle_mss_req", CREATE_SPARTA_HANDLER(MSS, handle_MSS_req_)};

        // Advances Ramulator2 every cycle while it has work
        sparta::UniqueEvent<> ev_dram_tick_
            {&unit_event_set_, "dram_tick", CREATE_SPARTA_HANDLER(MSS, dramTick_)};


        ////////////////////////////////////////////////////////////////////////////////
        // Callbacks
        ////////////////////////////////////////////////////////////////////////////////

        // Receive new MSS request from BIU
        void getReqFromBIU_(const olympia::MemoryAccessInfoPtr &);

        // Handle MSS request
        void handle_MSS_req_();


        ////////////////////////////////////////////////////////////////////////////////
        // Regular Function/Subroutine Call
        ////////////////////////////////////////////////////////////////////////////////

        // Ramulator2 backend
        void initRamulator_(const std::string & config_path, double core_freq_mhz);
        void advanceDramTo_(uint64_t now);
        void sendToDram_(const olympia::MemoryAccessInfoPtr & req);
        void dramTick_();
        void dramDone_(const olympia::MemoryAccessInfoPtr & req);

    };
}
