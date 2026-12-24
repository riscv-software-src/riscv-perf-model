add_library(prefetcher Prefetcher.cpp engines / NextLinePrefetchEngine.cpp engines
            / StridePrefetchEngine.cpp)

    target_link_libraries(prefetcher PUBLIC core_memory)
