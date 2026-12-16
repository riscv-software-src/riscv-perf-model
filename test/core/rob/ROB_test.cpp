// <ROB_test.cpp> -*- C++ -*-
//
// Unit tests for the Reorder Buffer (ROB).
//
// The full Olympia core is built from a test YAML, a small JSON instruction
// stream is run through it, and ROBTester (a friend of ROB) checks the ROB's
// internal counters after simulation.

#include "sim/OlympiaSim.hpp"
#include "rob/ROB.hpp"

#include "sparta/app/CommandLineSimulator.hpp"
#include "sparta/kernel/Scheduler.hpp"
#include "sparta/utils/SpartaTester.hpp"

TEST_INIT

const char USAGE[] = "Usage:\n"
                     "    ROB_test --input-file <json> [--testname <name>] [-i <ilimit>]\n"
                     "\n";

sparta::app::DefaultValues DEFAULTS;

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

    void test_rob_empty() { EXPECT_TRUE(rob_->reorder_buffer_.empty()); }

    void test_rob_stopped_simulation(const bool expected)
    {
        EXPECT_EQUAL(rob_->rob_stopped_simulation_, expected);
    }

    void test_capacity(const uint32_t expected)
    {
        EXPECT_EQUAL(rob_->reorder_buffer_.capacity(), expected);
    }

  private:
    olympia::ROB* rob_;
};

void runTests(int argc, char** argv)
{
    DEFAULTS.auto_summary_default = "off";
    std::string input_file;
    std::string testname;
    uint64_t ilimit = 0;

    sparta::app::CommandLineSimulator cls(USAGE, DEFAULTS);
    auto & app_opts = cls.getApplicationOptions();
    app_opts.add_options()
        ("input-file",
         sparta::app::named_value<std::string>("INPUT_FILE", &input_file)->default_value(""),
         "Provide a JSON instruction stream",
         "Provide a JSON file with instructions to run through the core")
        ("testname",
         sparta::app::named_value<std::string>("TESTNAME", &testname)->default_value(""),
         "Name of the ROB test to run")
        ("instruction-limit,i",
         sparta::app::named_value<uint64_t>("LIMIT", &ilimit)->default_value(0),
         "Stop simulation after this many instructions retire (0 = run to end of trace)");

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

    if (testname == "integer")
    {
        // 8 dependent int ops: all retire in order, no flushes, ROB drains.
        cls.runSimulator(&sim);
        rob_tester.test_num_insts_retired(8);
        rob_tester.test_num_uops_retired(8);
        rob_tester.test_num_flushes(0);
        rob_tester.test_rob_empty();
        rob_tester.test_rob_stopped_simulation(false);
    }
    else if (testname == "retire_width_1")
    {
        // Same stream with num_to_retire=1 (set on the command line):
        // retirement is slower but every instruction must still retire.
        cls.runSimulator(&sim);
        rob_tester.test_num_insts_retired(8);
        rob_tester.test_num_flushes(0);
        rob_tester.test_rob_empty();
    }
    else if (testname == "small_rob")
    {
        // ROB depth of 2 (set on the command line): the core must
        // back-pressure on ROB credits and still retire everything.
        rob_tester.test_capacity(2);
        cls.runSimulator(&sim);
        rob_tester.test_num_insts_retired(8);
        rob_tester.test_rob_empty();
    }
    else if (testname == "ilimit")
    {
        // With an instruction limit the ROB must stop the simulation
        // exactly at the limit.
        cls.runSimulator(&sim);
        rob_tester.test_num_insts_retired(ilimit);
        rob_tester.test_rob_stopped_simulation(true);
    }
    else if (testname == "csr_flush")
    {
        // Each CSR write retires, then flushes the younger instructions,
        // which are refetched. Every instruction still retires exactly once.
        cls.runSimulator(&sim);
        rob_tester.test_num_insts_retired(5);
        rob_tester.test_num_flushes(2);
        rob_tester.test_rob_empty();
    }
    else
    {
        sparta_assert(false, "Unknown ROB testname: '" << testname << "'");
    }
}

int main(int argc, char** argv)
{
    runTests(argc, argv);

    REPORT_ERROR;
    return (int)ERROR_CODE;
}
