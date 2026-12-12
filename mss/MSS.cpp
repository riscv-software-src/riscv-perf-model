
#include "sparta/utils/SpartaAssert.hpp"
#include "sparta/utils/LogUtils.hpp"

#include "MSS.hpp"

#ifdef RAMULATOR2_ENABLED
#include "ramulator/base/config.h"
#include "ramulator/base/factory.h"
#include "ramulator/base/request.h"
#include "ramulator/frontend/i_frontend.h"
#include "ramulator/memory_system/i_memory_system.h"
#endif

namespace olympia_mss
{
    const char MSS::name[] = "mss";

    ////////////////////////////////////////////////////////////////////////////////
    // Constructor
    ////////////////////////////////////////////////////////////////////////////////

    MSS::MSS(sparta::TreeNode *node, const MSSParameterSet *p) :
        sparta::Unit(node),
        mss_latency_(p->mss_latency),
        use_ramulator_(p->dram_backend == "ramulator2")
    {
        const std::string & backend = p->dram_backend.getValue();
        sparta_assert(backend == "fixed" || backend == "ramulator2",
                      "Unknown dram_backend '" << backend
                      << "'. Use 'fixed' or 'ramulator2'.");

        if (use_ramulator_) {
#ifndef RAMULATOR2_ENABLED
            sparta_assert(false, "dram_backend=ramulator2, but Olympia was built "
                                 "without -DRAMULATOR2_ENABLED=ON");
#endif
            sparta_assert(!p->ramulator_config.getValue().empty(),
                          "dram_backend=ramulator2 requires ramulator_config to be set");
#ifdef RAMULATOR2_ENABLED
            initRamulator_(p->ramulator_config, p->core_freq_mhz);
#endif
        }
        else {
            // fixed backend: Ramulator2 parameters are unused, tell Sparta that's intended
            p->ramulator_config.ignore();
            p->core_freq_mhz.ignore();
        }

        in_mss_req_sync_.registerConsumerHandler
            (CREATE_SPARTA_HANDLER_WITH_DATA(MSS, getReqFromBIU_, olympia::MemoryAccessInfoPtr));
        in_mss_req_sync_.setPortDelay(static_cast<sparta::Clock::Cycle>(1));

        ILOG("MSS construct: #" << node->getGroupIdx());
    }

    MSS::~MSS()
    {
#ifdef RAMULATOR2_ENABLED
        if (dram_system_) {
            dram_frontend_->finalize();
            dram_system_->finalize();
            std::cout << "Ramulator2 DRAM statistics (" << getContainer()->getLocation() << "):\n";
            dram_system_->print_stats(std::cout);
            delete dram_frontend_;
            delete dram_system_;
        }
#endif
    }


    ////////////////////////////////////////////////////////////////////////////////
    // Callbacks
    ////////////////////////////////////////////////////////////////////////////////

    // Receive new MSS request from BIU
    void MSS::getReqFromBIU_(const olympia::MemoryAccessInfoPtr & memory_access_info_ptr)
    {
        sparta_assert((memory_access_info_ptr != nullptr), "MSS is not handling a valid request!");

        // Handle MSS request event can only be scheduled when MMS is not busy
        if (!mss_busy_) {
            mss_busy_ = true;
            if (use_ramulator_) {
                sendToDram_(memory_access_info_ptr);
            }
            else {
                ev_handle_mss_req_.schedule(mss_latency_);
            }
        }
        else {
            // Assumption: MSS can handle a single request each time
            sparta_assert(false, "MSS can never receive requests from BIU when it's busy!");
        }

        ILOG("MSS is busy servicing your request......");
    }

    // Handle MSS request
    void MSS::handle_MSS_req_()
    {
        mss_busy_ = false;
        out_mss_ack_sync_.send(true);

        ILOG("MSS is done!");
    }


    ////////////////////////////////////////////////////////////////////////////////
    // Regular Function/Subroutine Call
    ////////////////////////////////////////////////////////////////////////////////

#ifdef RAMULATOR2_ENABLED
    // Build Ramulator2 from its YAML config and work out the clock ratio
    void MSS::initRamulator_(const std::string & config_path, double core_freq_mhz)
    {
        Ramulator::ConfigNode config = Ramulator::Config::parse_config_file(config_path);
        dram_frontend_ = Ramulator::Factory::create_frontend(config);
        dram_system_   = Ramulator::Factory::create_memory_system(config);
        dram_frontend_->connect_memory_system(dram_system_);
        dram_system_->connect_frontend(dram_frontend_);

        // Olympia clocks normally count cycles only (frequency 0), so fall back
        // to the core_freq_mhz parameter unless Sparta provides a frequency
        const double tck_ns   = dram_system_->get_tCK();
        const double clk_mhz  = getClock()->getFrequencyMhz();
        const double core_mhz = (clk_mhz > 0) ? clk_mhz : core_freq_mhz;
        sparta_assert(tck_ns > 0,   "Ramulator2 config did not provide a valid tCK");
        sparta_assert(core_mhz > 0, "core_freq_mhz must be > 0");

        dram_ticks_per_cycle_ = (1000.0 / tck_ns) / core_mhz;   // DRAM MHz / core MHz
        ILOG("Ramulator2 backend: " << config_path
             << ", " << dram_ticks_per_cycle_ << " DRAM ticks per MSS cycle");
    }

    // Bring DRAM time up to Olympia cycle 'now'.
    // Called every cycle while busy, and once (catch-up) when a request
    // arrives after an idle period. Safe to call twice in the same cycle.
    void MSS::advanceDramTo_(uint64_t now)
    {
        dram_ticks_owed_ += (now - last_advance_cycle_) * dram_ticks_per_cycle_;
        last_advance_cycle_ = now;
        while (dram_ticks_owed_ >= 1.0) {
            dram_system_->tick();      // completion callbacks fire in here
            dram_ticks_owed_ -= 1.0;
        }
    }

    void MSS::sendToDram_(const olympia::MemoryAccessInfoPtr & req)
    {
        advanceDramTo_(getClock()->currentCycle());   // catch up idle time first

        // The lambda keeps its own copy of 'req', so no address map is needed
        const bool accepted = dram_frontend_->receive_external_requests(
            Ramulator::Request::Type::Read, req->getPhyAddr(), 0,
            [this, req](Ramulator::Request &) { dramDone_(req); },
            dram_system_->get_tx_bytes());

        if (accepted) {
            ++dram_outstanding_;
        }
        else {
            dram_retry_req_ = req;     // controller queue full, try again next cycle
        }
        ev_dram_tick_.schedule(1);
    }

    void MSS::dramTick_()
    {
        advanceDramTo_(getClock()->currentCycle());

        if (dram_retry_req_) {
            auto req = dram_retry_req_;
            dram_retry_req_ = nullptr;
            sendToDram_(req);          // reschedules the tick itself
            return;
        }
        if (dram_outstanding_ > 0) {
            ev_dram_tick_.schedule(1); // keep ticking only while there is work
        }
        // otherwise go idle: no events, Sparta can skip ahead
    }

    void MSS::dramDone_(const olympia::MemoryAccessInfoPtr & req)
    {
        --dram_outstanding_;
        mss_busy_ = false;
        out_mss_ack_sync_.send(true);  // same reply the BIU gets today
        ILOG("Ramulator2 done: paddr 0x" << std::hex << req->getPhyAddr() << std::dec);
    }
#else
    // Built without Ramulator2: the constructor already rejects
    // dram_backend=ramulator2, so these can never be reached.
    void MSS::sendToDram_(const olympia::MemoryAccessInfoPtr &)
    {
        sparta_assert(false, "Ramulator2 backend not built");
    }

    void MSS::dramTick_()
    {
        sparta_assert(false, "Ramulator2 backend not built");
    }
#endif

}
