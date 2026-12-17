import unittest

from reports.plot_ts import parse_args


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
