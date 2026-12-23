// <Decode_test.cpp> -*- C++ -*-
//
// Unit tests for Decode.
//
// The full Olympia core runs a small JSON instruction stream. Each test case
// in CMakeLists.txt passes the behavior it expects as command line options,
// and DecodeTester (a friend of Decode) checks Decode's state after
// simulation. ROBTester confirms how many instructions made it to retirement.
// Expectations that are not given on the command line are not checked.

#include "sim/OlympiaSim.hpp"
#include "decode/Decode.hpp"
#include "rob/ROB.hpp"

#include "sparta/app/CommandLineSimulator.hpp"
#include "sparta/kernel/Scheduler.hpp"
#include "sparta/utils/SpartaTester.hpp"

TEST_INIT

const char USAGE[] = "Usage:\n"
                     "    Decode_test --input-file <json> [--expected-<...> <value>]\n"
                     "\n";

sparta::app::DefaultValues DEFAULTS;

// Value used to mean "not given on the command line, don't check it"
constexpr int64_t NOT_SET = -1;

class olympia::DecodeTester
{
  public:
    explicit DecodeTester(olympia::Decode* decode) : decode_(decode) {}

    void test_num_to_decode(const uint32_t expected)
    {
        EXPECT_EQUAL(decode_->num_to_decode_, expected);
    }

    void test_fetch_queue_capacity(const uint32_t expected)
    {
        EXPECT_EQUAL(decode_->fetch_queue_.capacity(), expected);
    }

    void test_fetch_queue_size(const uint32_t expected)
    {
        EXPECT_EQUAL(decode_->fetch_queue_.size(), expected);
    }

    void test_waiting_on_vset(const bool expected)
    {
        EXPECT_EQUAL(decode_->waiting_on_vset_, expected);
    }

    void test_vset_blocking_count(const uint64_t expected)
    {
        EXPECT_EQUAL(decode_->vset_blocking_count_.get(), expected);
    }

  private:
    olympia::Decode* decode_;
};

class olympia::ROBTester
{
  public:
    explicit ROBTester(olympia::ROB* rob) : rob_(rob) {}

    void test_num_insts_retired(const uint64_t expected)
    {
        EXPECT_EQUAL(rob_->num_retired_.get(), expected);
    }

  private:
    olympia::ROB* rob_;
};

void runTests(int argc, char** argv)
{
    DEFAULTS.auto_summary_default = "off";
    std::string input_file;
    int64_t expected_num_to_decode = NOT_SET;
    int64_t expected_fetch_queue_capacity = NOT_SET;
    int64_t expected_fetch_queue_size = NOT_SET;
    int64_t expected_waiting_on_vset = NOT_SET;
    int64_t expected_vset_blocks = NOT_SET;
    int64_t expected_retired = NOT_SET;

    sparta::app::CommandLineSimulator cls(USAGE, DEFAULTS);
    auto & app_opts = cls.getApplicationOptions();
    app_opts.add_options()
        ("input-file",
         sparta::app::named_value<std::string>("INPUT_FILE", &input_file)->default_value(""),
         "Provide a JSON instruction stream",
         "Provide a JSON file with instructions to run through the core")
        ("expected-num-to-decode",
         sparta::app::named_value<int64_t>("N", &expected_num_to_decode)->default_value(NOT_SET),
         "Expected decode width (num_to_decode)")
        ("expected-fetch-queue-capacity",
         sparta::app::named_value<int64_t>("N", &expected_fetch_queue_capacity)->default_value(NOT_SET),
         "Expected fetch queue capacity (fetch_queue_size)")
        ("expected-fetch-queue-size",
         sparta::app::named_value<int64_t>("N", &expected_fetch_queue_size)->default_value(NOT_SET),
         "Expected number of entries left in the fetch queue at the end (0 = drained)")
        ("expected-waiting-on-vset",
         sparta::app::named_value<int64_t>("0|1", &expected_waiting_on_vset)->default_value(NOT_SET),
         "Whether Decode is expected to still be blocked on a vset at the end")
        ("expected-vset-blocks",
         sparta::app::named_value<int64_t>("N", &expected_vset_blocks)->default_value(NOT_SET),
         "Expected number of times Decode blocked on a register-dependent vset")
        ("expected-retired",
         sparta::app::named_value<int64_t>("N", &expected_retired)->default_value(NOT_SET),
         "Expected number of retired instructions");

    int err_code = 0;
    if (!cls.parse(argc, argv, err_code))
    {
        sparta_assert(false, "Command line parsing failed");
    }

    sparta::Scheduler scheduler;
    const uint32_t num_cores = 1;
    const uint64_t ilimit = 0;
    const bool show_factories = false;
    OlympiaSim sim(scheduler, num_cores, input_file, ilimit, show_factories);
    sparta::RootTreeNode* root_node = sim.getRoot();
    cls.populateSimulation(&sim);

    auto* my_decode = root_node->getChild("cpu.core0.decode")->getResourceAs<olympia::Decode*>();
    olympia::DecodeTester decode_tester{my_decode};

    auto* my_rob = root_node->getChild("cpu.core0.rob")->getResourceAs<olympia::ROB*>();
    olympia::ROBTester rob_tester{my_rob};

    // Configuration checks (before running)
    if (expected_num_to_decode != NOT_SET)
    {
        decode_tester.test_num_to_decode(expected_num_to_decode);
    }
    if (expected_fetch_queue_capacity != NOT_SET)
    {
        decode_tester.test_fetch_queue_capacity(expected_fetch_queue_capacity);
    }

    cls.runSimulator(&sim);

    // Behavior checks (after running)
    if (expected_fetch_queue_size != NOT_SET)
    {
        decode_tester.test_fetch_queue_size(expected_fetch_queue_size);
    }
    if (expected_waiting_on_vset != NOT_SET)
    {
        decode_tester.test_waiting_on_vset(expected_waiting_on_vset != 0);
    }
    if (expected_vset_blocks != NOT_SET)
    {
        decode_tester.test_vset_blocking_count(expected_vset_blocks);
    }
    if (expected_retired != NOT_SET)
    {
        rob_tester.test_num_insts_retired(expected_retired);
    }
}

int main(int argc, char** argv)
{
    runTests(argc, argv);

    REPORT_ERROR;
    return (int)ERROR_CODE;
}
