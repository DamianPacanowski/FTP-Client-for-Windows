#pragma once
#include <array>
#include <vector>
#include <chrono>
#include <limits>
#include <algorithm>
#include <cmath>
#include <string>
#include <cstddef>
#include "OperationModule.h"
// Confirmed work is measured with a single monotonic clock. FTP results
// and verified file sizes, not curl progress samples, advance the meter.
using ByteCount = unsigned long long;

bool ParseByteCount(const std::string& value, ByteCount& count);
using RateTime = std::chrono::steady_clock::time_point;

RateTime RateClock();
ByteCount ElapsedMicroseconds(RateTime::duration duration);
std::string DurationSeconds(ByteCount us);
std::string DurationMilliseconds(ByteCount us);
// Accumulated execution time. The clock stands still between commands,
// including during listing, verification, CHMOD and user interaction.
struct CommandClock
{
    RateTime::duration completed{};
    RateTime started{};
    bool running = false;
    void begin(RateTime now) { FTP_TRACE_NAMED("CommandClock::begin"); if (!running) { started = now; running = true; } }
    void stop(RateTime now) { FTP_TRACE_NAMED("CommandClock::stop"); if (running) { completed += (std::max)(now - started, RateTime::duration::zero()); running = false; } }
    RateTime::duration elapsed(RateTime now) const
    {
        FTP_TRACE_NAMED("CommandClock::elapsed");
        return completed + (running ? (std::max)(now - started, RateTime::duration::zero()) : RateTime::duration::zero());
    }
};
struct RateInterval
{
    ByteCount from, to;
    unsigned through; // Highest planned checkpoint reached by this observation.
    double ms;
    ByteCount displayedUs; // Difference of cumulative microseconds (additive in the log).
};

// One fixed byte plan, one cumulative byte count and one clock for every operation.
// A confirmation can cross several checkpoints. Record the observed range
// once: never assign invented intermediate timestamps or extrapolate bytes.
struct TransferRate
{
    bool started = false, sizeKnown = false, completeCounts = true, finished = false;
    ByteCount total = 0, committed = 0, checkpointBytes = 0;
    RateTime start{}, checkpointTime{}, end{};
    std::array<ByteCount, 13> boundaries{};
    std::vector<RateInterval> intervals;
    size_t next = 0;
    static unsigned percent(size_t i)
    {
        FTP_TRACE_NAMED("TransferRate::percent");
        static const unsigned points[] = {1,3,6,10,20,30,40,50,60,70,80,90,100};
        return points[i];
    }
    static ByteCount boundaryFor(ByteCount total, unsigned percent)
    {
        FTP_TRACE_NAMED("TransferRate::boundaryFor");
        return (total / 100) * percent + ((total % 100) * percent + 99) / 100;
    }
    static double elapsed(RateTime a, RateTime b)
    {
        FTP_TRACE_NAMED("TransferRate::elapsed");
        return std::chrono::duration<double, std::milli>(b - a).count();
    }
    void begin(ByteCount units, bool known, RateTime now)
    {
        FTP_TRACE_NAMED("TransferRate::begin");
        *this = TransferRate{};
        started = true; total = units; sizeKnown = known;
        start = checkpointTime = end = now;
        for (size_t i = 0; i < boundaries.size(); ++i) boundaries[i] = boundaryFor(total, percent(i));
        intervals.reserve(boundaries.size());
    }
    void append(unsigned through, RateTime now)
    {
        FTP_TRACE_NAMED("TransferRate::append");
        now = (std::max)(now, checkpointTime);
        const ByteCount shown = ElapsedMicroseconds(now - start) - ElapsedMicroseconds(checkpointTime - start);
        intervals.push_back({checkpointBytes, committed, through, elapsed(checkpointTime, now), shown});
        checkpointBytes = committed; checkpointTime = now;
    }
    template<class Clock> void confirm(ByteCount amount, bool known, Clock now)
    {
        FTP_TRACE_NAMED("TransferRate::confirm");
        if (!started || finished) return;
        if (!known) completeCounts = false;
        if (amount > (std::numeric_limits<ByteCount>::max)() - committed)
        { completeCounts = false; return; }
        committed += amount;
        if (!amount || !sizeKnown || !completeCounts || !total || committed >= total) return;
        const size_t previous = next;
        while (next < boundaries.size() - 1 && committed >= boundaries[next]) ++next;
        if (next != previous) append(percent(next - 1), now());
    }
    // A pipe read can release several status lines at once. The receiver
    // supplies one aggregate observation; do not make a sub-millisecond
    // interval out of the time needed to parse the next line.
    template<class Clock> void confirmReceived(ByteCount amount, bool known, Clock now)
    {
        FTP_TRACE_NAMED("TransferRate::confirmReceived");
        if (!started || finished) return;
        if (!known || amount > (std::numeric_limits<ByteCount>::max)() - committed)
        { completeCounts = false; if (amount > (std::numeric_limits<ByteCount>::max)() - committed) return; }
        committed += amount;
        if (!amount || !sizeKnown || !completeCounts || !total || committed >= total) return;
        size_t crossed = next;
        while (crossed < boundaries.size() - 1 && committed >= boundaries[crossed]) ++crossed;
        if (crossed == next) return;
        const RateTime observed = now();
        if (elapsed(checkpointTime, observed) < 1.0) return;
        next = crossed;
        append(percent(next - 1), observed);
    }
    bool finish(RateTime now, bool operationOk, bool includeExcess = false)
    {
        FTP_TRACE_NAMED("TransferRate::finish");
        if (!started || finished) return FTP_TRACE_RESULT((false));
        end = (std::max)(now, checkpointTime);
        const bool full = operationOk && completeCounts && sizeKnown && committed == total;
        // Complete the timeline at the same instant as the final summary.
        // Partial operations get a final observed range, never a false 100%.
        if (completeCounts && sizeKnown && total && (committed <= total || includeExcess) &&
            (committed > checkpointBytes || end > checkpointTime))
            append(full ? 100 : 0, end);
        finished = true;
        return FTP_TRACE_RESULT((full));
    }
};

// Accumulate confirmations from one completed batch without giving each file
// a fictitious independent network timestamp during local reconciliation.
struct ConfirmedBatch
{
    ByteCount units = 0;
    bool known = true;
    void add(ByteCount amount, bool valid = true)
    {
        FTP_TRACE_NAMED("ConfirmedBatch::add");
        if (!valid || amount > (std::numeric_limits<ByteCount>::max)() - units) known = false;
        else units += amount;
    }
};


// Pure calculation API; presentation receives numbers rather than inventing
// rates from the clock, file sizes or text in the progress dialog.
struct NumericRate { bool valid = false; double value = 0; };
NumericRate IntervalSpeed(const RateInterval& interval, bool deletion);
NumericRate FinalSpeed(const TransferRate& rate, bool deletion);
double PercentOf(ByteCount amount, ByteCount total);
double ProgressFraction(ByteCount amount, ByteCount total);
