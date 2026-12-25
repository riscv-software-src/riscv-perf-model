#pragma once

#include <algorithm>
#include <vector>

#include "CacheFuncModel.hpp"

namespace olympia
{
    class MSHREntryInfo
    {
      public:
        MSHREntryInfo(const uint64_t & line_size, const sparta::Clock* clock) :
            line_fill_buffer_(line_size)
        {
            (void)clock;
            line_fill_buffer_.setValid(true);
        }

        ~MSHREntryInfo() {}

        SimpleCacheLine & getLineFillBuffer() { return line_fill_buffer_; }

        bool isValid() const { return line_fill_buffer_.isValid(); }

        void setValid(bool v) { line_fill_buffer_.setValid(v); }

        bool isModified() const { return line_fill_buffer_.isModified(); }

        void setModified(bool m) { line_fill_buffer_.setModified(m); }

        void setDataArrived(bool v) { data_arrived_ = v; }

        bool isDataArrived() { return data_arrived_; }

        void setMemRequest(const MemoryAccessInfoPtr & new_memory_access_info)
        {
            if (!memory_access_info_)
            {
                memory_access_info_ = new_memory_access_info;
            }
            addMemRequest(new_memory_access_info);
        }

        MemoryAccessInfoPtr & getMemRequest() { return memory_access_info_; }

        bool addMemRequest(const MemoryAccessInfoPtr & memory_access_info)
        {
            if (!memory_access_info)
            {
                return false;
            }

            const auto request =
                std::find(memory_accesses_.begin(), memory_accesses_.end(), memory_access_info);
            if (request != memory_accesses_.end())
            {
                return false;
            }

            memory_accesses_.push_back(memory_access_info);
            return true;
        }

        const std::vector<MemoryAccessInfoPtr> & getMemRequests() const { return memory_accesses_; }

      private:
        SimpleCacheLine line_fill_buffer_;
        MemoryAccessInfoPtr memory_access_info_;
        std::vector<MemoryAccessInfoPtr> memory_accesses_;
        bool data_arrived_ = false;
    };
} // namespace olympia
