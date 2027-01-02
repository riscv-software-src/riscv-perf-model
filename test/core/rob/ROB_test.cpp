// <ROB_test.cpp> -*- C++ -*-
//
// Unit tests for the Reorder Buffer (ROB).
//
// The full Olympia core runs a small JSON instruction stream. Each test case
// in CMakeLists.txt passes the behavior it expects as command line options,
// and ROBTester (a friend of ROB) checks the ROB's state after simulation.
// Expectations that are not given on the command line are not checked.

#include "sim/OlympiaSim.hpp"
#include "rob/ROB.hpp"

#include "sparta/app/CommandLineSimulator.hpp"
#include "sparta/kernel/Scheduler.hpp"
#include "sparta/utils/SpartaTester.hpp"

TEST_INIT

const char USAGE[] = "Usage:\n"
                     "    ROB_test --input-file <json> [-i <ilimit>] [--expected-<...> <value>]\n"
                     "\n";

sparta::app::DefaultValues DEFAULTS;

// Value used to mean "not given on the command line, don't check it"
constexpr int64_t NOT_SET = -1;

class olympia::ROBTester
{
  public:
    explicit ROBTester(olympia::ROB* rob) : rob_(rob) {}

    void test_num_insts_retired(const uint64_t expected)
    {
        EXPECT_EQUAL(rob_->num_retired_.get(), expected);
    }

    void test_num_uops_retired(const uint64_t expected)
    {
        EXPECT_EQUAL(rob_->num_uops_retired_.get(), expected);
    }

    void test_num_flushes(const uint64_t expected)
    {
        EXPECT_EQUAL(rob_->num_flushes_.get(), expected);
    }

    void test_rob_size(const uint32_t expected)
    {
        EXPECT_EQUAL(rob_->reorder_buffer_.size(), expected);
    }

    void test_capacity(const uint32_t expected)
    {
        EXPECT_EQUAL(rob_->reorder_buffer_.capacity(), expected);
    }

    void test_rob_stopped_simulation(const bool expected)
    {
        EXPECT_EQUAL(rob_->rob_stopped_simulation_, expected);
    }

  private:
    olympia::ROB* rob_;
};

void runTests(int argc, char** argv)
{
    DEFAULTS.auto_summary_default = "off";
    std::string input_file;
    uint64_t ilimit = 0;
    int64_t expected_retired = NOT_SET;
    int64_t expected_uops = NOT_SET;
    int64_t expected_flushes = NOT_SET;
    int64_t expected_rob_size = NOT_SET;
    int64_t expected_capacity = NOT_SET;

    sparta::app::CommandLineSimulator cls(USAGE, DEFAULTS);
    auto & app_opts = cls.getApplicationOptions();
    app_opts.add_options()
        ("input-file",
         sparta::app::named_value<std::string>("INPUT_FILE", &input_file)->default_value(""),
         "Provide a JSON instruction stream",
         "Provide a JSON file with instructions to run through the core")
        ("instruction-limit,i",
         sparta::app::named_value<uint64_t>("LIMIT", &ilimit)->default_value(0),
         "Stop after this many instructions retire; the ROB must stop the simulation exactly there")
        ("expected-retired",
         sparta::app::named_value<int64_t>("N", &expected_retired)->default_value(NOT_SET),
         "Expected number of retired instructions")
        ("expected-uops",
         sparta::app::named_value<int64_t>("N", &expected_uops)->default_value(NOT_SET),
         "Expected number of retired uops")
        ("expected-flushes",
         sparta::app::named_value<int64_t>("N", &expected_flushes)->default_value(NOT_SET),
         "Expected number of flushes counted by the ROB")
        ("expected-rob-size",
         sparta::app::named_value<int64_t>("N", &expected_rob_size)->default_value(NOT_SET),
         "Expected number of entries left in the ROB at the end (0 = drained)")
        ("expected-capacity",
         sparta::app::named_value<int64_t>("N", &expected_capacity)->default_value(NOT_SET),
         "Expected ROB capacity (retire_queue_depth)");

    int err_code = 0;
    if (!cls.parse(argc, argv, err_code))
    {
        sparta_assert(false, "Command line parsing failed");
    }

    sparta::Scheduler scheduler;
    const uint32_t num_cores = 1;
    const bool show_factories = false;
    OlympiaSim sim(scheduler, num_cores, input_file, ilimit, show_factories);
    sparta::RootTreeNode* root_node = sim.getRoot();
    cls.populateSimulation(&sim);

    auto* my_rob = root_node->getChild("cpu.core0.rob")->getResourceAs<olympia::ROB*>();
    olympia::ROBTester rob_tester{my_rob};

    if (expected_capacity != NOT_SET)
    {
        rob_tester.test_capacity(expected_capacity);
    }

    cls.runSimulator(&sim);

    if (ilimit != 0)
    {
        rob_tester.test_num_insts_retired(ilimit);
        rob_tester.test_rob_stopped_simulation(true);
    }
    if (expected_retired != NOT_SET)
    {
        rob_tester.test_num_insts_retired(expected_retired);
    }
    if (expected_uops != NOT_SET)
    {
        rob_tester.test_num_uops_retired(expected_uops);
    }
    if (expected_flushes != NOT_SET)
    {
        rob_tester.test_num_flushes(expected_flushes);
    }
    if (expected_rob_size != NOT_SET)
    {
        rob_tester.test_rob_size(expected_rob_size);
    }
}

int main(int argc, char** argv)
{
    runTests(argc, argv);

    REPORT_ERROR;
    return (int)ERROR_CODE;
}
