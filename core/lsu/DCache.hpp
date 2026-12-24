#pragma once

#include "sparta/simulation/Unit.hpp"
#include "sparta/ports/DataPort.hpp"
#include "sparta/ports/SignalPort.hpp"
#include "sparta/resources/Pipeline.hpp"
#include "sparta/resources/Queue.hpp"
#include "sparta/simulation/ParameterSet.hpp"
#include "sparta/utils/LogUtils.hpp"
#include "memory/CacheFuncModel.hpp"
#include "memory/MemoryAccessInfo.hpp"
#include "memory/MSHREntryInfo.hpp"

namespace olympia
{
    class DCacheTester;

    class DCache : public sparta::Unit
    {
      public:
        class CacheParameterSet : public sparta::ParameterSet
        {
          public:
            CacheParameterSet(sparta::TreeNode* n) : sparta::ParameterSet(n) {}

            // Parameters for the DL1 cache
            PARAMETER(uint32_t, l1_line_size, 64, "DL1 line size (power of 2)")
            PARAMETER(uint32_t, l1_size_kb, 32, "Size of DL1 in KB (power of 2)")
            PARAMETER(uint32_t, l1_associativity, 8, "DL1 associativity (power of 2)")
            PARAMETER(bool, l1_always_hit, false, "DL1 will always hit")
            PARAMETER(uint32_t, mshr_entries, 8, "Number of MSHR Entries")
            PARAMETER(uint32_t, pending_demand_queue_size, 8,
                      "Number of demand misses that can wait for an MSHR")
            PARAMETER(std::string, replacement_policy, "TreePLRU", "Cache Replacement Policy")
        };

        static const char name[];
        DCache(sparta::TreeNode* n, const CacheParameterSet* p);

      private:
        friend class DCacheTester;

        bool dataLookup_(const MemoryAccessInfoPtr & mem_access_info_ptr);

        void reloadCache_(uint64_t phy_addr);

        void getInstsFromLSU_(const MemoryAccessInfoPtr & memory_access_info_ptr);

        void getCreditsFromL2Cache_(const uint32_t &);

        void getRespFromL2Cache_(const MemoryAccessInfoPtr & memory_access_info_ptr);

        ////////////////////////////////////////////////////////////////////////////////
        // L1 Data Cache Handling
        ////////////////////////////////////////////////////////////////////////////////
        using L1Handle = CacheFuncModel::Handle;
        L1Handle l1_cache_;
        const bool l1_always_hit_;
        const uint64_t cache_line_size_;
        const sparta::cache::AddrDecoderIF* addr_decoder_;
        // Keep track of the instruction that causes current outstanding cache miss
        //        MemoryAccessInfoPtr cache_pending_inst_ = nullptr;

        const uint32_t num_mshr_entries_;
        const uint32_t pending_demand_queue_size_;

        void setupL1Cache_(const CacheParameterSet* p);

        using MSHREntryInfoPtr = sparta::SpartaSharedPointer<MSHREntryInfo>;
        using MSHREntryIterator = sparta::Buffer<MSHREntryInfoPtr>::const_iterator;

        uint64_t getBlockAddr(const MemoryAccessInfoPtr & mem_access_info_ptr) const;

        MSHREntryIterator findMSHREntry_(uint64_t block_addr) const;

        void admitPendingDemand_();

        // Ongoing Refill request
        MSHREntryIterator current_refill_mshr_entry_;

        // Cache Pipeline
        enum class PipelineStage
        {
            LOOKUP = 0,
            DATA_READ = 1,
            DEALLOCATE = 2,
            NUM_STAGES
        };

        sparta::Pipeline<MemoryAccessInfoPtr> cache_pipeline_{
            "DCachePipeline", static_cast<uint32_t>(PipelineStage::NUM_STAGES), getClock()};

        void handleLookup_();
        void handleDataRead_();
        void handleDeallocate_();

        ////////////////////////////////////////////////////////////////////////////////
        // Handle requests
        ////////////////////////////////////////////////////////////////////////////////

        void receiveMemReqFromLSU_(const MemoryAccessInfoPtr & memory_access_info_ptr);

        void receiveMemReqFromPrefetcher_(const MemoryAccessInfoPtr & memory_access_info_ptr);

        void receiveAckFromL2Cache_(const uint32_t & ack);

        void receiveRespFromL2Cache_(const MemoryAccessInfoPtr & memory_access_info_ptr);

        void mshrRequest_();

        bool l2cache_busy_ = false;

        // Credit bool for sending miss request to L2Cache
        uint32_t dcache_l2cache_credits_ = 0;

        ////////////////////////////////////////////////////////////////////////////////
        // Input Ports
        ////////////////////////////////////////////////////////////////////////////////
        sparta::DataInPort<MemoryAccessInfoPtr> in_lsu_lookup_req_{&unit_port_set_,
                                                                   "in_lsu_lookup_req", 0};

        sparta::DataInPort<MemoryAccessInfoPtr> in_prefetcher_req_{&unit_port_set_,
                                                                   "in_prefetcher_req", 0};

        sparta::DataInPort<uint32_t> in_l2cache_credits_{&unit_port_set_, "in_l2cache_credits", 1};

        sparta::DataInPort<MemoryAccessInfoPtr> in_l2cache_resp_{&unit_port_set_,
                                                                 "in_l2cache_resp", 1};

        ////////////////////////////////////////////////////////////////////////////////
        // Output Ports
        ////////////////////////////////////////////////////////////////////////////////
        sparta::SignalOutPort out_lsu_free_req_{&unit_port_set_, "out_lsu_free_req", 0};

        sparta::DataOutPort<MemoryAccessInfoPtr> out_lsu_lookup_ack_{&unit_port_set_,
                                                                     "out_lsu_lookup_ack", 0};

        sparta::DataOutPort<MemoryAccessInfoPtr> out_lsu_lookup_req_{&unit_port_set_,
                                                                     "out_lsu_lookup_req", 1};

        sparta::DataOutPort<MemoryAccessInfoPtr> out_l2cache_req_{&unit_port_set_,
                                                                  "out_l2cache_req", 0};

        //! Out port to send credits back to the Prefetcher
        sparta::DataOutPort<uint32_t> out_prefetch_credits_{&unit_port_set_,
                                                            "out_prefetch_credits", 0};

        ////////////////////////////////////////////////////////////////////////////////
        // Events
        ////////////////////////////////////////////////////////////////////////////////
        sparta::UniqueEvent<> uev_mshr_request_{&unit_event_set_, "mshr_request",
                                                CREATE_SPARTA_HANDLER(DCache, mshrRequest_)};

        sparta::utils::ValidValue<MemoryAccessInfoPtr> l2_mem_access_info_;
        sparta::utils::ValidValue<MemoryAccessInfoPtr> lsu_mem_access_info_;
        sparta::utils::ValidValue<MemoryAccessInfoPtr> prefetch_mem_access_info_;

        void arbitrateL2LsuReq_()
        {
            sparta::utils::ValidValue<MemoryAccessInfoPtr>* selected = nullptr;

            // Prioritize L2 Cache Refill -> LSU Request -> Prefetch Request
            if (l2_mem_access_info_.isValid()) {
                selected = &l2_mem_access_info_;
                ILOG("Arbitrating L2 Refill request " << selected->getValue());
            } else if (lsu_mem_access_info_.isValid()) {
                selected = &lsu_mem_access_info_;
                ILOG("Arbitrating LSU request " << selected->getValue());
            } else if (prefetch_mem_access_info_.isValid()) {
                selected = &prefetch_mem_access_info_;
                ILOG("Arbitrating Prefetch request " << selected->getValue());
            }

            if (selected != nullptr) {
                auto mem_access_info_ptr = selected->getValue();
                cache_pipeline_.append(mem_access_info_ptr);
                selected->clearValid();
            }

            // If there are still pending requests, schedule the arbitrator again for the next cycle
            if (l2_mem_access_info_.isValid() || lsu_mem_access_info_.isValid() || prefetch_mem_access_info_.isValid()) {
                in_l2_cache_resp_receive_event_.schedule(1);
            }

            uev_mshr_request_.schedule(1);
        }

        sparta::UniqueEvent<> in_l2_cache_resp_receive_event_{
            &unit_event_set_, "in_l2_cache_resp_receive_event",
            CREATE_SPARTA_HANDLER(DCache, arbitrateL2LsuReq_)};

        ////////////////////////////////////////////////////////////////////////////////
        // Counters
        ////////////////////////////////////////////////////////////////////////////////
        sparta::Counter dl1_cache_hits_{getStatisticSet(), "dl1_cache_hits",
                                        "Number of DL1 cache hits", sparta::Counter::COUNT_NORMAL};

        sparta::Counter dl1_cache_misses_{getStatisticSet(), "dl1_cache_misses",
                                          "Number of DL1 cache misses",
                                          sparta::Counter::COUNT_NORMAL};

        sparta::Counter dl1_store_tag_misses_{getStatisticSet(), "dl1_store_tag_misses",
                                             "Number of DL1 tag-lookup misses that are stores",
                                             sparta::Counter::COUNT_NORMAL};

        sparta::Counter dl1_mshr_reaccess_misses_{getStatisticSet(), "dl1_mshr_reaccess_misses",
                                                 "Number of DL1 misses from requests that already own an MSHR entry (replays)",
                                                  sparta::Counter::COUNT_NORMAL};

        sparta::Counter dl1_mshr_allocations_{getStatisticSet(), "dl1_mshr_allocations",
                                             "Number of new MSHR entries allocated",
                                             sparta::Counter::COUNT_NORMAL};

        sparta::Counter dl1_mshr_full_rejects_{getStatisticSet(), "dl1_mshr_full_rejects",
                                             "Misses rejected when no suitable MSHR or demand slot is available",
                                             sparta::Counter::COUNT_NORMAL};

        sparta::Counter dl1_mshr_would_merge_{getStatisticSet(), "dl1_mshr_would_merge",
                                             "Demand requests merged into an outstanding line miss",
                                             sparta::Counter::COUNT_NORMAL};

        sparta::StatisticDef dl1_hit_miss_ratio_{getStatisticSet(), "dl1_hit_miss_ratio",
                                                 "DL1 HIT/MISS Ratio", getStatisticSet(),
                                                 "dl1_cache_hits/dl1_cache_misses"};

        sparta::Buffer<MSHREntryInfoPtr> mshr_file_;
        MSHREntryInfoAllocator & mshr_entry_allocator_;
        sparta::Queue<MemoryAccessInfoPtr> pending_demand_requests_;
        void allocateMSHREntry_(const MemoryAccessInfoPtr & mem_access_info_ptr);
    };

} // namespace olympia
