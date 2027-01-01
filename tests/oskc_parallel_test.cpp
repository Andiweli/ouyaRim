// oska::ordered_parallel (tools/oskc/util.h): every item once, taken down in order, and no more than `ahead` of them waiting
#include "../tools/oskc/util.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>

int main() {
    int bad = 0;
    for (size_t n : {0, 1, 2, 7, 500}) {
        for (size_t ahead : {1, 3, 256}) {
            std::vector<int> made(n, 0);
            std::vector<size_t> order;
            std::atomic<size_t> down{0}, most{0};
            oska::ordered_parallel(n, [&](size_t i) {
                size_t far = i - down.load(), m = most.load();
                while (far > m && !most.compare_exchange_weak(m, far)) {}
                if (i % 5 == 0) std::this_thread::sleep_for(std::chrono::microseconds(200));
                made[i]++;
            }, [&](size_t i) {
                if (made[i] != 1) bad++;
                order.push_back(i);
                down = i + 1;
            }, ahead);
            if (order.size() != n) bad++;
            for (size_t i = 0; i < order.size(); i++) bad += order[i] != i;
            // (an item is counted as down a moment before the next one may start)
            if (n && most > ahead) bad++;
        }
    }
    std::printf("ordered_parallel: %s\n", bad ? "FAIL" : "ok");
    return bad != 0;
}
