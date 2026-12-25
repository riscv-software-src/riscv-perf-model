import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from reports.plot_ts import parse_args


INDEX_COLUMN = "top.cpu.core0.rob.stats.total_number_retired"
PLOT_COLUMNS = [
    "top.cpu.core0.rob.stats.ipc",
    "top.cpu.core0.dispatch.stats.stall_not_stalled",
    "top.cpu.core0.dispatch.stats.stall_rob_full",
    "top.cpu.core0.dispatch.stats.stall_int_busy",
    "top.cpu.core0.dispatch.stats.stall_float_busy",
    "top.cpu.core0.dispatch.stats.stall_lsu_busy",
    "top.cpu.core0.dispatch.stats.stall_br_busy",
]
RETIRED_PER_INTERVAL = [10, 20, 30]
CUMULATIVE_RETIRED = [10, 30, 60]
SERIES_VALUES = {
    "top.cpu.core0.rob.stats.ipc": [1.0, 2.0, 3.0],
    "top.cpu.core0.dispatch.stats.stall_not_stalled": [4.0, 5.0, 6.0],
    "top.cpu.core0.dispatch.stats.stall_rob_full": [7.0, 8.0, 9.0],
    "top.cpu.core0.dispatch.stats.stall_int_busy": [10.0, 11.0, 12.0],
    "top.cpu.core0.dispatch.stats.stall_float_busy": [13.0, 14.0, 15.0],
    "top.cpu.core0.dispatch.stats.stall_lsu_busy": [16.0, 17.0, 18.0],
    "top.cpu.core0.dispatch.stats.stall_br_busy": [19.0, 20.0, 21.0],
}


class PlotTimeSeriesArguments(unittest.TestCase):
    def test_four_reports_are_all_filenames(self):
        filenames = ["first.csv", "second.csv", "third.csv", "fourth.csv"]
        args = parse_args(filenames)

        self.assertEqual(args.csv_names, filenames)
        self.assertIsNone(args.xlim)

    def test_legacy_limits_are_not_filenames(self):
        args = parse_args(["first.csv", "second.csv", "100", "200"])

        self.assertEqual(args.csv_names, ["first.csv", "second.csv"])
        self.assertEqual(args.xlim, [100, 200])

    def test_explicit_limits_and_one_report(self):
        args = parse_args(["first.csv", "--xlim", "100", "200"])

        self.assertEqual(args.csv_names, ["first.csv"])
        self.assertEqual(args.xlim, [100, 200])


class PlotTimeSeriesMain(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            import matplotlib

            matplotlib.use("Agg")
            import matplotlib.pyplot as plt
            import pandas as pd
        except ImportError as exc:
            raise unittest.SkipTest(
                "optional plotting dependencies are unavailable: %s" % (exc,)
            )

        cls.plt = plt
        cls.tsv_columns = [INDEX_COLUMN, *PLOT_COLUMNS]

    def _write_csv(self, path, metadata_rows):
        metadata = [
            "# Required metadata, report=core",
            "# Optional info, trigger=retire",
        ][:metadata_rows]
        lines = [*metadata, ",".join(self.tsv_columns)]
        for row_idx, retired in enumerate(RETIRED_PER_INTERVAL):
            values = [str(retired)]
            values.extend(str(SERIES_VALUES[column][row_idx]) for column in PLOT_COLUMNS)
            lines.append(",".join(values))
        path.write_text("\n".join(lines) + "\n", encoding="utf-8")

    def _run_plot(self, metadata_rows, extra_args=()):
        from reports import plot_ts

        self.plt.close("all")
        try:
            with tempfile.TemporaryDirectory() as tmp_dir:
                csv_path = Path(tmp_dir) / "timeseries.csv"
                self._write_csv(csv_path, metadata_rows)
                argv = ["plot_ts.py", str(csv_path), *extra_args]
                with mock.patch.object(sys, "argv", argv), mock.patch.object(
                    self.plt, "show"
                ) as show:
                    plot_ts.main()

            self.assertEqual(show.call_count, 1)
            figure = self.plt.gcf()
            series = {}
            xlims = []
            for ax in figure.axes:
                lines = ax.get_lines()
                self.assertEqual(len(lines), 1)
                line = lines[0]
                series[line.get_label()] = (
                    list(line.get_xdata()),
                    list(line.get_ydata()),
                )
                xlims.append(ax.get_xlim())
            return series, xlims
        finally:
            self.plt.close("all")

    def _assert_expected_series(self, series):
        self.assertEqual(set(series), set(PLOT_COLUMNS))
        for column, (x_values, y_values) in series.items():
            self.assertEqual(x_values, CUMULATIVE_RETIRED)
            self.assertEqual(y_values, SERIES_VALUES[column])
            self.assertTrue(x_values)
            self.assertTrue(y_values)

    def test_one_comment_metadata_row(self):
        series, _ = self._run_plot(metadata_rows=1)

        self._assert_expected_series(series)
        self.assertEqual(
            series["top.cpu.core0.rob.stats.ipc"][1],
            SERIES_VALUES["top.cpu.core0.rob.stats.ipc"],
        )
        self.assertEqual(
            series["top.cpu.core0.dispatch.stats.stall_rob_full"][1],
            SERIES_VALUES["top.cpu.core0.dispatch.stats.stall_rob_full"],
        )

    def test_two_comment_metadata_rows(self):
        series, _ = self._run_plot(metadata_rows=2)

        self._assert_expected_series(series)

    def test_xlim_is_applied_to_every_subplot(self):
        series, xlims = self._run_plot(metadata_rows=1, extra_args=["--xlim", "20", "50"])

        self._assert_expected_series(series)
        self.assertEqual(len(xlims), len(PLOT_COLUMNS))
        for xlim in xlims:
            self.assertAlmostEqual(xlim[0], 20.0)
            self.assertAlmostEqual(xlim[1], 50.0)
