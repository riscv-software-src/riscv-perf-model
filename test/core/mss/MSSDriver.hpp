#pragma once

#include "core/MemoryAccessInfo.hpp"

#include "sparta/simulation/Unit.hpp"
#include "sparta/simulation/ParameterSet.hpp"
#include "sparta/events/UniqueEvent.hpp"
#include "sparta/events/StartupEvent.hpp"
#include "sparta/ports/SyncPort.hpp"
#include "sparta/utils/LogUtils.hpp"

#include <vector>

namespace mss_test
{
    // Stands in for the BIU: sends one request at a time to the MSS
    // (exactly like the BIU does today) and records how many cycles
    // each request took until the MSS ack came back.
    class MSSDriver : public sparta::Unit
    {
    public:
        static constexpr char name[] = "MSSDriver";

        class MSSDriverParameters : public sparta::ParameterSet
        {
        public:
            explicit MSSDriverParameters(sparta::TreeNode *n) :
                sparta::ParameterSet(n)
            { }
            PARAMETER(uint32_t, idle_gap_before_last, 100000,
                      "Idle cycles to wait before sending the last request "
                      "(default crosses several DDR4 refresh intervals)")
        };

        // DDR4 8Gb x8, RoBaRaCoCh mapping: row bits start at bit 17,
        // so adding 1 << 30 keeps the same bank/column but changes the row.
        static constexpr uint64_t ROW_A      = 0x0;
        static constexpr uint64_t ROW_A_NEXT = ROW_A + 64;           // same row as ROW_A
        static constexpr uint64_t ROW_B      = ROW_A + (1ull << 30); // same bank, other row
        static constexpr uint64_t ROW_B_NEXT = ROW_B + 128;

        MSSDriver(sparta::TreeNode * n, const MSSDriverParameters * p) :
            sparta::Unit(n),
            addrs_{ROW_A, ROW_A_NEXT, ROW_B, ROW_B_NEXT},
            idle_gap_before_last_(p->idle_gap_before_last)
        {
            in_mss_ack_sync_.registerConsumerHandler
                (CREATE_SPARTA_HANDLER_WITH_DATA(MSSDriver, receiveAck_, bool));
            in_mss_ack_sync_.setPortDelay(static_cast<sparta::Clock::Cycle>(1));

            sparta::StartupEvent(n, CREATE_SPARTA_HANDLER(MSSDriver, sendNext_));
        }

        // Cycles from send to ack, one entry per completed request
        const std::vector<uint64_t> & getLatencies() const { return latencies_; }
        size_t getNumRequests() const { return addrs_.size(); }

    private:
        void sendNext_()
        {
            olympia::MemoryAccessInfoPtr req(new olympia::MemoryAccessInfo(addrs_[next_]));
            send_cycle_ = getClock()->currentCycle();
            out_mss_req_sync_.send(req);
            ILOG("Sent request " << next_ << " paddr 0x" << std::hex << addrs_[next_]);
            ++next_;
        }

        void receiveAck_(const bool & done)
        {
            sparta_assert(done, "MSS ack must be true");
            latencies_.push_back(getClock()->currentCycle() - send_cycle_);
            ILOG("Ack for request " << latencies_.size() - 1
                 << " after " << latencies_.back() << " cycles");

            if (next_ < addrs_.size()) {
                const bool last = (next_ == addrs_.size() - 1);
                ev_send_.schedule(last ? idle_gap_before_last_ : 0);
            }
        }

        sparta::SyncOutPort<olympia::MemoryAccessInfoPtr> out_mss_req_sync_
            {&unit_port_set_, "out_mss_req_sync", getClock()};
        sparta::SyncInPort<bool> in_mss_ack_sync_
            {&unit_port_set_, "in_mss_ack_sync", getClock()};

        sparta::UniqueEvent<> ev_send_
            {&unit_event_set_, "send", CREATE_SPARTA_HANDLER(MSSDriver, sendNext_)};

        const std::vector<uint64_t> addrs_;
        const uint32_t idle_gap_before_last_;
        size_t   next_ = 0;
        uint64_t send_cycle_ = 0;
        std::vector<uint64_t> latencies_;
    };
}
