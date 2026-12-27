#pragma once

#include "sparta/utils/LogUtils.hpp"
#include "core/memory/MemoryAccessInfo.hpp"
#include "core/inst/InstGenerator.hpp"
#include "sparta/utils/LogUtils.hpp"

namespace dcache_test
{
    class SourceUnit : public sparta::Unit
    {
      public:
        static constexpr char name[] = "SourceUnit";

        class SourceUnitParameters : public sparta::ParameterSet
        {
          public:
            explicit SourceUnitParameters(sparta::TreeNode* n) : sparta::ParameterSet(n) {}
            PARAMETER(std::string, input_file, "", "Input file: STF or JSON")
            PARAMETER(sparta::Clock::Cycle, delay_btwn_insts, 1,
                      "Clock delay between instruction/requests to DCache")
        };

        SourceUnit(sparta::TreeNode* n, const SourceUnitParameters* params) :
            sparta::Unit(n),
            mavis_facade_(olympia::getMavis(n)),
            delay_btwn_insts_(params->delay_btwn_insts)
        {

            sparta_assert(mavis_facade_ != nullptr, "Could not find the Mavis Unit");

            in_source_resp_.registerConsumerHandler(CREATE_SPARTA_HANDLER_WITH_DATA(
                SourceUnit, ReceiveInst_, olympia::MemoryAccessInfoPtr));
            in_source_ack_.registerConsumerHandler(CREATE_SPARTA_HANDLER_WITH_DATA(
                SourceUnit, ReceiveAck_, olympia::MemoryAccessInfoPtr));
            in_prefetch_credits_.registerConsumerHandler(
                CREATE_SPARTA_HANDLER_WITH_DATA(SourceUnit, ReceivePrefetchCredits_, uint32_t));

            if (params->input_file != "")
            {
                inst_generator_ = olympia::InstGenerator::createGenerator(
                    info_logger_, mavis_facade_, params->input_file, false);
            }

            sparta::StartupEvent(n, CREATE_SPARTA_HANDLER(SourceUnit, sendInitialInst_));
        }

        ~SourceUnit() {}

        void onStartingTeardown_() override {}

        uint32_t getCompletedAckCount() const { return completed_acks_; }

        uint32_t getRetryCount() const { return retry_count_; }

        uint32_t getAcceptedAckCount() const { return accepted_acks_; }

        uint32_t getPrefetchCreditCount() const { return prefetch_credits_; }

        void queuePrefetch(uint64_t address, sparta::Clock::Cycle delay)
        {
            prefetch_queue_.emplace_back(new olympia::MemoryAccessInfo(address));
            ev_prefetch_inst_.schedule(delay);
        }

      private:
        void sendInitialInst_() { injectInsts_(); }

        void injectInsts_()
        {
            olympia::InstPtr dinst;

            if (inst_generator_)
            {

                while (!inst_generator_->isDone())
                {

                    dinst = inst_generator_->getNextInst(getClock());
                    dinst->setUniqueID(unique_id_++);

                    olympia::MemoryAccessInfoPtr mem_info_ptr(new olympia::MemoryAccessInfo(dinst));

                    req_inst_queue_.emplace_back(mem_info_ptr);
                    ev_req_inst_.schedule(schedule_time_);

                    schedule_time_ += delay_btwn_insts_;
                }
            }
        }

        void req_inst_()
        {

            ILOG("Instruction: '" << req_inst_queue_.front()->getInstPtr() << "' Requested");

            pending_reqs_++;
            pending_acks_++;

            out_source_req_.send(req_inst_queue_.front());
            req_inst_queue_.erase(req_inst_queue_.begin());
        }

        void ReceiveInst_(const olympia::MemoryAccessInfoPtr & mem_info_ptr)
        {
            pending_reqs_--;
            ILOG("Instruction: '" << mem_info_ptr->getInstPtr() << "' Received");
        }

        void ReceiveAck_(const olympia::MemoryAccessInfoPtr & mem_info_ptr)
        {
            ILOG("Ack: '" << mem_info_ptr << "' Received");
            const auto cache_state = mem_info_ptr->getCacheState();
            if (cache_state == olympia::MemoryAccessInfo::CacheState::MISS)
            {
                ++retry_count_;
                retry_queue_.push_back(mem_info_ptr);
                ev_retry_inst_.schedule(1);
                return;
            }

            if (cache_state == olympia::MemoryAccessInfo::CacheState::RELOAD)
            {
                ++accepted_acks_;
                return;
            }

            sparta_assert(cache_state == olympia::MemoryAccessInfo::CacheState::HIT,
                          "Unexpected cache response state: " << cache_state);
            --pending_acks_;
            ++completed_acks_;
        }

        void retryInst_()
        {
            if (retry_queue_.empty())
            {
                return;
            }

            const auto request = retry_queue_.front();
            retry_queue_.erase(retry_queue_.begin());
            ILOG("Retrying request " << request);
            out_source_req_.send(request);
            if (!retry_queue_.empty())
            {
                ev_retry_inst_.schedule(delay_btwn_insts_);
            }
        }

        void sendPrefetch_()
        {
            if (prefetch_queue_.empty())
            {
                return;
            }

            const auto request = prefetch_queue_.front();
            prefetch_queue_.erase(prefetch_queue_.begin());
            out_prefetch_req_.send(request);
        }

        void ReceivePrefetchCredits_(const uint32_t & credits) { prefetch_credits_ += credits; }

        sparta::DataInPort<olympia::MemoryAccessInfoPtr> in_source_resp_{
            &unit_port_set_, "in_source_resp", sparta::SchedulingPhase::Tick, 1};
        sparta::DataInPort<olympia::MemoryAccessInfoPtr> in_source_ack_{&unit_port_set_,
                                                                        "in_source_ack"};
        sparta::DataInPort<uint32_t> in_prefetch_credits_{&unit_port_set_, "in_prefetch_credits"};

        sparta::DataOutPort<olympia::MemoryAccessInfoPtr> out_source_req_{&unit_port_set_,
                                                                          "out_source_req"};
        sparta::DataOutPort<olympia::MemoryAccessInfoPtr> out_prefetch_req_{&unit_port_set_,
                                                                            "out_prefetch_req"};

        uint32_t pending_acks_ = 1;
        uint32_t pending_reqs_ = 0;
        uint32_t completed_acks_ = 0;
        uint32_t retry_count_ = 0;
        uint32_t accepted_acks_ = 0;
        uint32_t prefetch_credits_ = 0;

        uint32_t unique_id_ = 0;

        olympia::MavisType* mavis_facade_ = nullptr;
        std::unique_ptr<olympia::InstGenerator> inst_generator_;

        sparta::UniqueEvent<> ev_req_inst_{&unit_event_set_, "req_inst",
                                           CREATE_SPARTA_HANDLER(SourceUnit, req_inst_)};
        sparta::UniqueEvent<> ev_retry_inst_{&unit_event_set_, "retry_inst",
                                             CREATE_SPARTA_HANDLER(SourceUnit, retryInst_)};
        sparta::UniqueEvent<> ev_prefetch_inst_{&unit_event_set_, "prefetch_inst",
                                                CREATE_SPARTA_HANDLER(SourceUnit, sendPrefetch_)};

        std::vector<olympia::MemoryAccessInfoPtr> req_inst_queue_;
        std::vector<olympia::MemoryAccessInfoPtr> retry_queue_;
        std::vector<olympia::MemoryAccessInfoPtr> prefetch_queue_;
        sparta::Clock::Cycle schedule_time_ = 0;
        sparta::Clock::Cycle delay_btwn_insts_ = 0;
    };
} // namespace dcache_test
