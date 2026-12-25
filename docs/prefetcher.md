# Prefetcher

The prefetcher observes LSU memory accesses, updates a configurable prefetch engine, and sends
predicted addresses directly to the DCache. It is disabled by default. The current implementation
provides next-line and stride engines and uses credits to limit outstanding prefetch requests.

## Class structure

`Prefetcher` is the SPARTA unit that owns request queuing and credit-based flow control. Its
`prefetcher_type` parameter selects and constructs a concrete engine. The selected engine is owned
through the common `PrefetchEngineIF` interface, which separates prediction algorithms from the
unit's ports and scheduling.

```mermaid
classDiagram
    direction LR

    class SpartaUnit {
        <<SPARTA base>>
    }
    class Prefetcher {
        +processIncomingReq(access)
        +handleMemoryAccess(access)
        +handleFlush(criteria)
        -prefetcher_enabled_
        -prefetcher_credits_
        -req_queue_
    }
    class PrefetcherIF {
        <<template base>>
        +setEngine(engine)
        +handleMemoryAccess(access)
        +getPrefetchMemoryAccess()
        +sendPrefetch(access)
        -engine_
    }
    class PrefetchEngineIF {
        <<interface>>
        +isPrefetchReady()
        +handleMemoryAccess(access)
        +getPrefetchMemoryAccess()
        +popPrefetchMemoryAccess()
    }
    class NextLinePrefetchEngine {
        -num_lines_to_prefetch_
        -cache_line_size_
        -prefetch_queue_
    }
    class StridePrefetchEngine {
        -num_lines_to_prefetch_
        -cache_line_size_
        -stride_table_
        -prefetch_queue_
    }

    SpartaUnit <|-- Prefetcher
    PrefetcherIF <|-- Prefetcher : specializes for PrefetchEngineIF
    PrefetcherIF *-- PrefetchEngineIF : owns selected engine
    PrefetchEngineIF <|.. NextLinePrefetchEngine
    PrefetchEngineIF <|.. StridePrefetchEngine
    Prefetcher ..> NextLinePrefetchEngine : selects for next_line
    Prefetcher ..> StridePrefetchEngine : selects for stride
```

## Connections and request flow

The LSU's `out_cache_lookup_req` is fanned out to both the DCache and the prefetcher's `in_req`.
The prefetcher observes these accesses; it does not wait for the DCache result before updating its
engine. Generated requests are instruction-less `MemoryAccessInfo` objects and are sent through
`out_prefetcher_write` to the DCache, without going through the LSU or MMU again.

Each generated request is created with its predicted address as both virtual and physical address.
The current prefetch path therefore assumes that the observed address can be used directly by the
DCache; it does not perform a separate address translation.

```mermaid
sequenceDiagram
    participant LSU
    participant Prefetcher
    participant Engine
    participant DCache

    LSU->>Prefetcher: Observed memory access (fan-out)
    Prefetcher->>Prefetcher: Queue incoming access
    Prefetcher->>Engine: Update prediction state
    Engine-->>Prefetcher: Prediction queue updated (if any)
    loop While predictions and credits are available
        Prefetcher->>Engine: Get and remove next prediction
        Prefetcher->>DCache: Send instruction-less prefetch
        Note over Prefetcher: Consume one credit
        alt Hit, duplicate, or no MSHR
            DCache-->>Prefetcher: Return credit immediately
        else Accepted miss
            DCache-->>Prefetcher: Return credit after refill installation
        end
        Prefetcher->>Prefetcher: Restore credit and resume if work remains
    end
```

## Credit-based flow control

The prefetcher initializes its credit count to `req_queue_size`. Sending a prefetch consumes one
credit; the DCache returns it either immediately for a dropped request or after installing the
refill for an accepted miss. Returned credits are bounds-checked against the configured maximum.
If the engine has predictions ready but no credits remain, generation pauses until a credit
returns.

```mermaid
stateDiagram-v2
    [*] --> Disabled: enable_prefetcher = false
    [*] --> Enabled: enable_prefetcher = true
    Enabled --> Sending: prediction ready and credit available
    Sending --> Enabled: send request and decrement credit
    Enabled --> WaitingForCredit: prediction ready, no credits
    WaitingForCredit --> Enabled: DCache returns credit
    Disabled --> [*]
```

The DCache returns a credit when a prefetch hits in L1, duplicates a line already in an MSHR, or
cannot obtain an MSHR. Those requests are dropped immediately. A prefetch admitted to an MSHR
holds its credit until the refill is installed. Prefetches are not placed in the DCache's pending
demand queue; when no MSHR is free, the prefetch is dropped so demand traffic retains queue space.

The prefetcher emits at most one request per cycle. Its incoming-access queue and initial credit
pool both have capacity `req_queue_size`; the engine's prediction queue is separate. Both current
engines replace their queued predictions when a new access is processed, so predictions not yet
emitted may be discarded when a later access updates the engine.

## Engines

| Engine | Prediction behavior |
| --- | --- |
| `next_line` | For each access, generate `num_to_prefetch` addresses by repeatedly adding `cacheline_size` to the observed virtual address. |
| `stride` | Track cache-line-aligned addresses by a simplified instruction-PC hash. Once a stable nonzero stride reaches the confidence threshold, generate `num_to_prefetch` addresses at that stride. |

The stride engine uses a 256-entry tracking table and confidence threshold of 2 internally; these
values are not exposed as `PrefetcherParameterSet` parameters. When the table is full and a new
index is seen, the entry with the lowest confidence is evicted. For accesses without an instruction
pointer, the stride engine uses index 0.

## Configuration parameters

| Parameter | Default | Purpose |
| --- | --- | --- |
| `enable_prefetcher` | false | Enable or disable prefetch generation. |
| `prefetcher_type` | `next_line` | Engine to instantiate: `next_line` or `stride`. |
| `num_to_prefetch` | 2 | Number of predicted addresses generated per qualifying access. |
| `cacheline_size` | 64 bytes | Address step/alignment size used by the engine. Keep this consistent with the DCache line size. |
| `req_queue_size` | 8 | Incoming access-queue capacity and maximum prefetch-credit count. |

For example, `arches/big_core_with_prefetcher.yaml` enables the next-line engine and requests four
prefetches per observed LSU access.

## Ports

| Prefetcher port | Direction | Use |
| --- | --- | --- |
| `in_req` | Input | Observed memory accesses from the LSU. |
| `out_prefetcher_write` | Output | Generated instruction-less requests to the DCache. |
| `in_prefetcher_credits` | Input | Credits returned by the DCache. |
| `in_reorder_flush` | Input | Flush notification from the flush manager. |

On flush, the prefetcher clears queued incoming accesses and cancels its scheduled input and
generation events. It does not explicitly clear predictions already held by the engine or revoke
requests already sent to the DCache; in-flight DCache requests return credits through the normal
completion path.

## Counters

| Counter | Meaning |
| --- | --- |
| `cnt_req_rcvd` | Memory-access updates processed by the enabled prefetcher. |
| `cnt_prefetch_sent` | Prefetch requests sent to the DCache. |
