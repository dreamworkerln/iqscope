#include "iqscope/resources/ResourceBudget.hpp"
#include "iqscope/resources/ProcessMemoryStats.hpp"
#include <cassert>
#include <limits>
#include <sstream>
#include <type_traits>
using namespace iqscope::resources;
int main() {
    static_assert(std::is_same_v<std::underlying_type_t<MemoryCategory>,std::uint8_t>);
    static_assert(std::is_same_v<std::underlying_type_t<MemoryAccuracy>,std::uint8_t>);
    static_assert(std::is_same_v<std::underlying_type_t<ReservationStatus>,std::uint8_t>);
    static_assert(defaultManagedRamBytes == 536870912 && defaultCpuCacheBytes == 268435456 && defaultGpuCacheBytes == 134217728 && defaultTilePayloadBytes == 1048576);
    assert(!checkedByteSize(std::numeric_limits<std::size_t>::max(), 2));
    ResourceBudget budget(100);
    auto first=budget.tryReserve({80}); assert(first.status==ReservationStatus::Granted);
    assert(budget.tryReserve({21}).status==ReservationStatus::Deferred);
    assert(budget.tryReserve({101}).status==ReservationStatus::Impossible);
    assert(budget.tryReserve({0}).status==ReservationStatus::InvalidRequest);
    assert(budget.tryReserve({1, MemoryCategory::Count}).status==ReservationStatus::InvalidRequest);
    assert(budget.tryReserve({1, MemoryCategory::Cache, MemoryAccuracy::Invalid}).status==ReservationStatus::InvalidRequest);
    auto last=budget.tryReserve({20}); assert(last.status==ReservationStatus::Granted);
    const auto snap=budget.snapshot(); assert(snap.usedBytes==100 && snap.counters.invalid==3 && snap.activeReservations==2);
    first.reservation.reset(); last.reservation.reset(); assert(budget.snapshot().usedBytes==0);
    assert(!budget.snapshot().mutexWait); budget.setProfilingEnabled(true);
    for(int i=0;i<300;++i) assert(budget.tryReserve({8}).status==ReservationStatus::Granted);
    const auto stats=budget.trySnapshot(); assert(stats && stats->mutexWait);
    assert(stats->mutexWait->sampleCount==256 && stats->mutexWait->median<=stats->mutexWait->p95 && stats->mutexWait->p95<=stats->mutexWait->max);
    budget.resetStatistics(); assert(!budget.snapshot().mutexWait);
    std::istringstream status("VmRSS: 100 kB\nRssFile: 0 kB\nVmSize: 12kB\nVmSwap: 9 kB\n"), rollup("Pss: 80 kB\nSwap: 2 kB\n");
    const auto mem=parseLinuxProcessMemoryStats({.status=status,.rollup=rollup});
    assert(mem.rssBytes==102400 && mem.fileRssBytes==0 && !mem.virtualBytes && mem.pssBytes==81920 && mem.swapBytes==2048);
    std::istringstream emptyStatus, emptyRollup;
    const auto missing=parseLinuxProcessMemoryStats({.status=emptyStatus,.rollup=emptyRollup});
    assert(!missing.rssBytes && !missing.pssBytes && !missing.swapBytes);
}
