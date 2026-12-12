"""Ramulator2 DDR4-2400 config for Olympia's MSS (dram_backend=ramulator2).

Olympia drives Ramulator2 through the External frontend and ticks the
memory system itself (see MSS::advanceDramTo_), so both clock_ratio
values below are unused by Olympia and are set to 1.

Regenerate the YAML after editing this file:
    PYTHONPATH=<ramulator2>/python python3 -m ramulator export \
        mss/ramulator2/ddr4_2400.py -o mss/ramulator2/ddr4_2400.yaml
"""

import ramulator

frontend = ramulator.frontend.External(clock_ratio=1)

ddr4 = ramulator.dram.DDR4(
    org_preset="DDR4_8Gb_x8",
    timing_preset="DDR4_2400R",
    rank=1,
)

ctrl = ramulator.controller.GenericDDR(
    dram=ddr4,
    scheduler=ramulator.scheduler.FRFCFS(),
    refresh_manager=ramulator.refresh_manager.AllBank(),
    row_policy=ramulator.row_policy.Open(),
    addr_mapper=ramulator.addr_mapper.RoBaRaCoCh(),
)

mem = ramulator.memory_system.GenericDRAM(
    clock_ratio=1,
    controllers=[ctrl],
    channel_mapper=ramulator.channel_mapper.CacheLineInterleave(),
)

sim = ramulator.Simulation(frontend, mem)
