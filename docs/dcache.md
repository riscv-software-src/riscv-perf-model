# Data Cache

The DCache models the DL1 data-cache tags and replacement state, tracks outstanding line misses
with MSHRs, and coordinates LSU demand requests, prefetches, and L2 refills. The current model
simulates line installation and request ownership; it does not model cache-line data or dirty
writeback.

## Ports

| DCache port | Direction | Use |
| --- | --- | --- |
| `in_lsu_lookup_req` | Input | Load/store memory access from the LSU. |
| `in_prefetcher_req` | Input | Instruction-less prefetch request. |
| `in_l2cache_credits` | Input | L2 credit updates. The count is accumulated, but the current MSHR issue path does not use it to gate requests. |
| `in_l2cache_resp` | Input | Refill response associated with an allocated MSHR. |
| `out_lsu_lookup_ack` | Output | LSU status acknowledgment: `HIT`, `RELOAD` (accepted), or `MISS` (retry). |
| `out_lsu_lookup_req` | Output | Legacy return path; the current DCache request lifecycle does not send on it. |
| `out_lsu_free_req` | Output | Legacy availability signal; the current DCache request lifecycle does not assert it. |
| `out_l2cache_req` | Output | Line request issued from the MSHR file to L2. |
| `out_prefetch_credits` | Output | Return a prefetch credit when a prefetch is dropped or completed. |

## Configuration parameters

| Parameter | Default | Purpose |
| --- | --- | --- |
| `l1_line_size` | 64 bytes | DL1 cache-line size. |
| `l1_size_kb` | 32 KiB | DL1 capacity. |
| `l1_associativity` | 8 | DL1 associativity. |
| `l1_always_hit` | false | Treat every DL1 lookup as a hit, bypassing tag lookup. |
| `mshr_entries` | 8 | Number of allocated line MSHRs. Must be greater than zero. |
| `pending_demand_queue_size` | 8 | Maximum demand misses waiting for an MSHR. Prefetches do not use this queue. |
| `replacement_policy` | `TreePLRU` | DL1 replacement policy. |

## Request status and ownership

For a demand request, the LSU acknowledgment indicates whether the DCache accepted ownership:

| `MemoryAccessInfo::CacheState` | DCache meaning |
| --- | --- |
| `HIT` | The line is present; acknowledge the LSU and mark the access data-ready in the data-read stage. |
| `RELOAD` | The DCache accepted the miss, either in an MSHR or the pending-demand queue. The LSU must wait for a later `HIT` acknowledgment. |
| `MISS` | The DCache could not accept the request because all MSHRs and demand-queue slots were occupied. The LSU must retry. |

The DCache checks the L1 line first, then searches allocated MSHRs by cache-line address. A
same-line demand joins the existing MSHR's waiter list, so only one L2 fetch is needed for that
line. If there is no matching MSHR, the DCache allocates a free MSHR. When all MSHRs are occupied,
demand misses may wait in the bounded pending queue. Prefetches are dropped instead of consuming
demand-queue capacity.

```mermaid
stateDiagram-v2
    [*] --> Allocated: L1 miss accepted into MSHR
    Allocated --> WaitingForL2Slot: another L2 request is outstanding
    Allocated --> WaitingForL2Response: MSHR request issued
    WaitingForL2Slot --> WaitingForL2Response: serialized L2 slot becomes free
    WaitingForL2Response --> RefillPending: L2 response marks data arrived
    RefillPending --> Installing: refill wins DCache input arbitration
    Installing --> Completing: line installed in DL1
    Completing --> Released: notify waiters / return prefetch credit / erase MSHR
    Released --> [*]
```

## Demand miss and refill sequence

The DCache input arbiter accepts at most one request into the cache pipeline at a time, with
priority **L2 refill, LSU request, prefetch request**. The pipeline has three stages:

| Stage | Demand request | L2 refill |
| --- | --- | --- |
| `LOOKUP` | Check the DL1 and admit, merge, queue, or reject the request. | No tag lookup or MSHR allocation. |
| `DATA_READ` | Mark hits data-ready; accepted misses wait; rejected misses remain retryable. | Install the returned line in DL1. |
| `DEALLOCATE` | No MSHR action. | Acknowledge all demand waiters, return any prefetch credit, release the MSHR, and admit pending demand. |

```mermaid
sequenceDiagram
    participant LSU
    participant Arbiter as Input arbiter
    participant DCache
    participant MSHR as MSHR file
    participant Queue as Pending-demand queue
    participant L2

    LSU->>Arbiter: Demand lookup
    Arbiter->>DCache: Append request to pipeline
    DCache->>DCache: LOOKUP: check DL1 and line MSHRs
    alt DL1 hit
        DCache-->>LSU: HIT acknowledgment
    else Matching MSHR
        DCache->>MSHR: Add demand waiter
        DCache-->>LSU: RELOAD acknowledgment
    else Free MSHR
        DCache->>MSHR: Allocate line MSHR and waiter
        DCache-->>LSU: RELOAD acknowledgment
        DCache->>L2: Issue line request when L2 slot is free
    else MSHRs full, queue has room
        DCache->>Queue: Enqueue demand
        DCache-->>LSU: RELOAD acknowledgment
    else MSHRs and queue full
        DCache-->>LSU: MISS acknowledgment
        LSU->>LSU: Retain and retry
    end

    opt Accepted miss receives its refill
        L2-->>Arbiter: Refill response tagged with its MSHR
        Note over Arbiter,DCache: Refill has priority over new LSU and prefetch inputs
        Arbiter->>DCache: Append refill to pipeline
        DCache->>DCache: DATA_READ: install line
        DCache-->>LSU: DEALLOCATE: HIT acknowledgment for each waiter
        DCache->>MSHR: Release completed entry
        DCache->>Queue: Admit pending demands while possible
    end
```

An MSHR remains allocated from miss admission through refill installation and waiter completion.
This prevents a second request for the same line from creating a duplicate fetch while the refill
is still moving through the DCache pipeline. Pending demands are checked in FIFO order when an
MSHR is released: a request may merge into another matching MSHR, complete as a hit if its line is
already present, or allocate the available MSHR.

Only one L2 request is outstanding from the MSHR scheduler at a time, controlled by
`l2cache_busy_`; multiple line MSHRs may nevertheless be allocated and wait for that slot. L2
credit updates are accumulated on the DCache input, but currently do not gate this scheduler.

Store misses use the same admission and refill lifecycle as loads. The MSHR is marked modified
when a store joins or allocates it, but this model does not perform dirty-line writeback.

## Prefetch handling

| Prefetch condition | DCache action | Credit return |
| --- | --- | --- |
| Line already in DL1 | Drop redundant prefetch. | Immediately. |
| Matching line MSHR exists | Drop duplicate prefetch. | Immediately. |
| Free MSHR exists | Allocate MSHR and fetch the line. | After refill installation. |
| No MSHR is free | Drop prefetch; do not queue it. | Immediately. |

A demand miss can merge into a prefetch-allocated MSHR. On refill completion, the DCache
acknowledges the demand waiter and returns the prefetch credit.

## Counters

| Counter | Meaning |
| --- | --- |
| `dl1_cache_hits` | DL1 tag hits, including forced hits when `l1_always_hit` is enabled. |
| `dl1_cache_misses` | DL1 tag misses. |
| `dl1_store_tag_misses` | DL1 tag misses caused by stores. |
| `dl1_mshr_allocations` | New line MSHRs allocated, including pending-demand promotion. |
| `dl1_mshr_would_merge` | Demand requests merged into an outstanding line miss. |
| `dl1_mshr_reaccess_misses` | Re-access misses from a request that already owns an MSHR. |
| `dl1_mshr_full_rejects` | Misses dropped/rejected because no MSHR or demand slot was available. |
| `dl1_hit_miss_ratio` | `dl1_cache_hits / dl1_cache_misses`. |
