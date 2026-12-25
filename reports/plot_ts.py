#!/usr/bin/env python3

import argparse
import sys


def parse_args(argv):
    parser = argparse.ArgumentParser(description="Plot Olympia time-series CSV reports.")
    parser.add_argument("csv_names", nargs="+", metavar="CSV", help="Time-series report to plot")
    parser.add_argument("--xlim", nargs=2, type=int, metavar=("START", "END"),
                        help="Show this range of retired instructions")

    # Keep the original two-report invocation with trailing integer limits.
    if len(argv) == 4 and all(not name.startswith("-") for name in argv[:2]):
        try:
            int(argv[2])
            int(argv[3])
        except ValueError:
            pass
        else:
            argv = [*argv[:2], "--xlim", *argv[2:]]

    return parser.parse_args(argv)

plot_items = [
    "top.cpu.core0.rob.stats.ipc",
    "top.cpu.core0.dispatch.stats.stall_not_stalled",
    "top.cpu.core0.dispatch.stats.stall_rob_full",
    "top.cpu.core0.dispatch.stats.stall_int_busy",
    "top.cpu.core0.dispatch.stats.stall_float_busy",
    "top.cpu.core0.dispatch.stats.stall_lsu_busy",
    "top.cpu.core0.dispatch.stats.stall_br_busy",
]


def main():
    args = parse_args(sys.argv[1:])

    import pandas as pd
    import matplotlib.pyplot as plt

    for csv in args.csv_names:
        print("Reading ", csv)
        # Use the total number of retired instructions as the x-axis.  Sparta
        # exports leading metadata rows as '#' comments before the CSV header.
        ts = pd.read_csv(
            csv, comment="#", index_col="top.cpu.core0.rob.stats.total_number_retired"
        )

        # Convert the retired instructions per interval into a cumulative count.
        index_vals = ts.index.values
        new_index_vals = []
        idx_point = 0
        for iv in index_vals:
            new_index_vals.append(iv + idx_point)
            idx_point += iv
        ts.set_index(pd.Index(new_index_vals), inplace=True)

        axes = ts[plot_items].plot(kind="line", title=csv, figsize=(15, 12), subplots=True)
        if args.xlim is not None:
            for ax in axes:
                ax.set_xlim(args.xlim)

    plt.show()


if __name__ == "__main__":
    main()
