# Load-Store Unit

The LSU is loosely based on the [BOOM load/store
unit](https://docs.boom-core.org/en/latest/sections/load-store-unit.html)
. It tracks load/store instructions, translates addresses, enforces
ordering and forwarding rules, and sends eligible memory accesses to
the DCache.

## Pipeline and ordering

The LSU has one pipeline with five stages:

| Stage | Purpose |
| --- | --- |
| `ADDRESS_CALCULATION` | Calculate the virtual address. |
| `MMU_LOOKUP` | Translate the virtual address to a physical address. |
| `CACHE_LOOKUP` | Submit a physical-address lookup to the DCache. |
| `CACHE_READ` | Wait for accepted cache misses or retry rejected lookups; make hit data ready. |
| `COMPLETION` | Complete the operation and remove it from LSU queues when eligible. |

Stores are sent to the cache after retirement. Loads observe older-store ordering and may use store
data forwarding when `allow_data_forwarding` is enabled. Optional speculative-load behavior is
controlled by `allow_speculative_load_exec`; loads that must wait are replayed according to
`replay_issue_delay`.

## LSU–DCache request ownership

The DCache lookup acknowledgment reports whether the request was **accepted**, not necessarily
whether its data is already available. An accepted miss is owned by the DCache until refill
completion. The LSU removes that attempt from its pipeline and waits for the final `HIT`
acknowledgment; it does not poll or reissue an accepted request. If the DCache cannot own a request,
it returns `MISS`, and the LSU retains and retries it.

| `MemoryAccessInfo::CacheState` | Meaning to the LSU |
| --- | --- |
| `NO_ACCESS` | No cache result yet, or the LSU bypassed the lookup (for example, an unretired store). |
| `HIT` | The line is available. The LSU can make the data ready and complete the access. |
| `RELOAD` | The DCache accepted the request and is servicing it through an MSHR or the pending-demand queue. Wait for the refill completion acknowledgment. |
| `MISS` | The DCache did not accept the request. Keep it in the LSU and retry. |

```mermaid
stateDiagram-v2
    [*] --> NO_ACCESS
    NO_ACCESS --> HIT: L1 hit
    NO_ACCESS --> RELOAD: miss accepted
    NO_ACCESS --> MISS: MSHRs and pending queue full
    MISS --> RELOAD: retry accepted
    MISS --> HIT: retry hits in L1
    RELOAD --> HIT: refill installed and waiters completed
    HIT --> [*]: LSU data-ready and completion
```

### Demand miss and refill sequence

MSHRs are keyed by cache line. A new demand miss either joins the matching MSHR as a waiter,
allocates a new MSHR, or waits in the bounded pending-demand queue. Each MSHR issues one request to
L2 for its line; waiter requests do not create duplicate L2 requests.

```mermaid
sequenceDiagram
    participant LSU
    participant DCache
    participant MSHR as MSHR file
    participant Queue as Pending-demand queue
    participant L2

    LSU->>DCache: Lookup request
    DCache->>DCache: Check L1 and outstanding line MSHRs
    alt L1 hit
        DCache-->>LSU: HIT acknowledgment
    else Matching MSHR exists
        DCache->>MSHR: Add demand waiter
        DCache-->>LSU: RELOAD acknowledgment
    else MSHR available
        DCache->>MSHR: Allocate line entry and waiter
        DCache-->>LSU: RELOAD acknowledgment
        DCache->>L2: Queue one request through MSHR arbitration
    else MSHRs full, queue has space
        DCache->>Queue: Enqueue demand request
        DCache-->>LSU: RELOAD acknowledgment
    else MSHRs and queue full
        DCache-->>LSU: MISS acknowledgment
        LSU->>LSU: Retain and retry request
    end

    opt Accepted miss completes
        L2-->>DCache: Refill response
        Note over DCache,MSHR: Keep the MSHR allocated while the refill enters the DCache pipeline
        DCache->>DCache: Install line
        DCache-->>LSU: HIT acknowledgment for each demand waiter
        DCache->>MSHR: Release completed MSHR
        DCache->>Queue: Promote pending requests while slots are available
    end
```

The pending-demand queue is finite. Its default capacity is 8, matching the LSU instruction-queue
default of 8; if either is configured differently, size them consistently. On promotion, a queued
request can merge into a newly matching MSHR, complete as a hit if another refill installed its
line, or allocate the freed MSHR.

Refill processing installs the line before completing waiters and releases the MSHR only after
those acknowledgments are issued. This keeps the line's ownership valid through refill handling
and allows every merged request to receive exactly one completion acknowledgment. Store misses
follow the same admission and refill path; they are not reported as hits merely because they are
stores.

### Prefetch requests

Prefetches are instruction-less memory accesses and do not use the pending-demand queue:

| Prefetch outcome | DCache action | Credit returned |
| --- | --- | --- |
| L1 hit | Drop the redundant prefetch. | Immediately. |
| Matching MSHR | Drop the duplicate prefetch. | Immediately. |
| MSHR available | Allocate an MSHR and fetch the line. | After refill installation. |
| No MSHR available | Drop the prefetch; preserve MSHR capacity for demand. | Immediately. |

A demand request may join an MSHR originally allocated for a prefetch. The refill then completes
the demand waiter and returns the prefetch's credit.

## Configuration parameters

| Parameter | Default | Purpose |
| --- | --- | --- |
| `ldst_inst_queue_size` | 8 | Capacity of the LSU load/store instruction queue. |
| `replay_buffer_size` | `ldst_inst_queue_size` | Capacity of the replay buffer. |
| `replay_issue_delay` | 3 | Delay before a replay becomes eligible to issue. |
| `allow_speculative_load_exec` | false | Enable speculative load execution behavior. |
| `allow_data_forwarding` | true | Allow a load to bypass the cache when its data can be forwarded from a store. |
| `mmu_lookup_stage_length` | 1 | MMU lookup pipeline stage length. |
| `cache_lookup_stage_length` | 1 | Cache lookup pipeline stage length. |
| `cache_read_stage_length` | 1 | Cache read pipeline stage length. |
| DCache `mshr_entries` | 8 | Number of line MSHRs. |
| DCache `pending_demand_queue_size` | 8 | Number of demand misses accepted while all MSHRs are occupied. |

## Ports

| LSU port | Direction | Use |
| --- | --- | --- |
| `in_lsu_insts` | Input | New memory instructions from dispatch. |
| `in_rob_retire_ack` | Input | Retirement notification used to release stores to the cache. |
| `in_reorder_flush` | Input | Flush criteria from the reorder/flush logic. |
| `out_lsu_credits` | Output | Dispatch credits for LSU instruction-queue capacity. |
| `out_mmu_lookup_req` | Output | Send a virtual-address translation request to the MMU. |
| `in_mmu_lookup_ack` | Input | MMU lookup acknowledgment. |
| `in_mmu_lookup_req` | Input | Updated memory-access information returned by the MMU. |
| `out_cache_lookup_req` | Output | Send a physical-address lookup request to the DCache. |
| `in_cache_lookup_ack` | Input | Receive the DCache `HIT`, `RELOAD`, or `MISS` status. |
| `in_cache_lookup_req` | Input | Legacy DCache return path; the current DCache lifecycle does not send requests on it. |
| `in_cache_free_req` | Input | Legacy DCache availability signal; the current request lifecycle does not assert it. |

## Counters

| Counter | Meaning |
| --- | --- |
| `lsu_insts_dispatched` | LSU instructions dispatched. |
| `stores_retired` | Stores retired. |
| `lsu_insts_issued` | LSU instructions issued. |
| `replay_insts` | Replay instructions issued. |
| `lsu_insts_completed` | LSU instructions completed. |
| `lsu_flushes` | Instructions flushed at the LSU. |

The `ready_queue` is an implementation queue that selects ready LSU instructions by age and
priority; it is not an additional architectural load/store queue.
