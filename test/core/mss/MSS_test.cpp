// MSS unit test
//
//   MSSDriver (stands in for the BIU)  <-- sync ports -->  MSS
//
// The driver sends one request at a time and records the latency of each.
//
//   --check fixed      : every request takes the same number of cycles
//   --check ramulator2 : latencies follow DRAM row-buffer behaviour
//                        (row hit < row miss < row conflict), and a request
//                        sent after a long idle period still completes
//                        (exercises the idle catch-up in MSS::advanceDramTo_)

#include "MSS.hpp"
#include "OlympiaAllocators.hpp"

#include "test/core/mss/MSSDriver.hpp"

#include "sparta/app/CommandLineSimulator.hpp"
#include "sparta/app/Simulation.hpp"
#include "sparta/kernel/Scheduler.hpp"
#include "sparta/simulation/ResourceFactory.hpp"
#include "sparta/simulation/ResourceTreeNode.hpp"
#include "sparta/utils/SpartaTester.hpp"

#include <memory>
#include <vector>

TEST_INIT

class MSSSim : public sparta::app::Simulation
{
public:
    explicit MSSSim(sparta::Scheduler * sched) :
        sparta::app::Simulation("MSSSim", sched)
    { }

    ~MSSSim() { getRoot()->enterTeardown(); }

    mss_test::MSSDriver * getDriver()
    {
        return getRoot()->getChild("driver")->getResourceAs<mss_test::MSSDriver*>();
    }

private:
    void buildTree_() override
    {
        auto * rtn = getRoot();
        allocators_tn_.reset(new olympia::OlympiaAllocators(rtn));

        auto * mss = new sparta::ResourceTreeNode(rtn, "mss",
                                                  sparta::TreeNode::GROUP_NAME_NONE,
                                                  sparta::TreeNode::GROUP_IDX_NONE,
                                                  "mss", &mss_fact_);
        tns_to_delete_.emplace_back(mss);

        auto * driver = new sparta::ResourceTreeNode(rtn, "driver",
                                                     sparta::TreeNode::GROUP_NAME_NONE,
                                                     sparta::TreeNode::GROUP_IDX_NONE,
                                                     "driver", &driver_fact_);
        tns_to_delete_.emplace_back(driver);
    }

    void configureTree_() override { }

    void bindTree_() override
    {
        auto * root = getRoot();
        sparta::bind(root->getChildAs<sparta::Port>("driver.ports.out_mss_req_sync"),
                     root->getChildAs<sparta::Port>("mss.ports.in_mss_req_sync"));
        sparta::bind(root->getChildAs<sparta::Port>("mss.ports.out_mss_ack_sync"),
                     root->getChildAs<sparta::Port>("driver.ports.in_mss_ack_sync"));
    }

    std::unique_ptr<olympia::OlympiaAllocators> allocators_tn_;
    sparta::ResourceFactory<olympia_mss::MSS, olympia_mss::MSS::MSSParameterSet> mss_fact_;
    sparta::ResourceFactory<mss_test::MSSDriver,
                            mss_test::MSSDriver::MSSDriverParameters> driver_fact_;
    std::vector<std::unique_ptr<sparta::TreeNode>> tns_to_delete_;
};

const char USAGE[] =
    "Usage:\n"
    "    MSS_test --check fixed|ramulator2 [-p top.mss.params.<name> <value> ...]\n"
    "\n";

sparta::app::DefaultValues DEFAULTS;

void runTest(int argc, char **argv)
{
    DEFAULTS.auto_summary_default = "off";
    std::string check;

    sparta::app::CommandLineSimulator cls(USAGE, DEFAULTS);
    cls.getApplicationOptions().add_options()
        ("check",
         sparta::app::named_value<std::string>("CHECK", &check)->default_value("fixed"),
         "Which expectations to check: fixed or ramulator2");

    int err_code = 0;
    if (!cls.parse(argc, argv, err_code)) {
        sparta_assert(false, "Command line parsing failed");
    }

    sparta::Scheduler sched;
    MSSSim sim(&sched);
    cls.populateSimulation(&sim);
    cls.runSimulator(&sim);

    const auto * driver = sim.getDriver();
    const std::vector<uint64_t> & lat = driver->getLatencies();

    // Every request must have been answered
    EXPECT_EQUAL(lat.size(), driver->getNumRequests());
    if (lat.size() != driver->getNumRequests()) {
        return;
    }

    std::cout << "Latencies (cycles):";
    for (auto l : lat) { std::cout << " " << l; }
    std::cout << std::endl;

    if (check == "fixed") {
        // Fixed backend: same latency for every request, whatever the address
        for (size_t i = 1; i < lat.size(); ++i) {
            EXPECT_EQUAL(lat[i], lat[0]);
        }
    }
    else if (check == "ramulator2") {
        // lat[0]: ROW_A      -> bank closed  -> row miss     (ACT + RD)
        // lat[1]: ROW_A_NEXT -> row open     -> row hit      (RD)
        // lat[2]: ROW_B      -> other row    -> row conflict (PRE + ACT + RD)
        EXPECT_TRUE(lat[1] < lat[0]);
        EXPECT_TRUE(lat[0] < lat[2]);

        // lat[3]: ROW_B_NEXT, sent after a long idle gap. Without the gap it
        // would be a row hit. During the gap the idle catch-up must run the
        // owed DRAM cycles, including refreshes, which close all rows, so it
        // must NOT be a row hit. It must also complete in normal DRAM time
        // (no stall, and the idle gap must not show up as latency).
        EXPECT_TRUE(lat[3] > lat[1]);
        EXPECT_TRUE(lat[3] < 500);
    }
    else {
        sparta_assert(false, "Unknown --check value: " << check);
    }
}

int main(int argc, char **argv)
{
    runTest(argc, argv);

    REPORT_ERROR;
    return (int)ERROR_CODE;
}
