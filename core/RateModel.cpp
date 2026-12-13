#include "RateModel.h"

bool ParseByteCount(const std::string& value, ByteCount& count)
{
    FTP_TRACE();
    if (value.empty()) return FTP_TRACE_RESULT((false));
    ByteCount n = 0;
    for (char c : value)
    {
        if (c < '0' || c > '9' || n > ((std::numeric_limits<ByteCount>::max)() - (c - '0')) / 10) return FTP_TRACE_RESULT((false));
        n = n * 10 + (c - '0');
    }
    count = n; return FTP_TRACE_RESULT((true));
}

RateTime RateClock() { FTP_TRACE(); return std::chrono::steady_clock::now(); }

ByteCount ElapsedMicroseconds(RateTime::duration duration)
{
    FTP_TRACE();
    if (duration <= RateTime::duration::zero()) return 0;
    return static_cast<ByteCount>(std::chrono::duration_cast<std::chrono::microseconds>(duration).count());
}
std::string DurationSeconds(ByteCount us)
{
    FTP_TRACE();
    const auto fraction = std::to_string(us % 1000000);
    return std::to_string(us / 1000000) + "." + std::string(6 - fraction.size(), '0') + fraction;
}
std::string DurationMilliseconds(ByteCount us)
{
    FTP_TRACE();
    const auto fraction = std::to_string(us % 1000);
    return std::to_string(us / 1000) + "." + std::string(3 - fraction.size(), '0') + fraction;
}


NumericRate IntervalSpeed(const RateInterval& interval, bool deletion)
{
    FTP_TRACE();
    if (interval.ms <= 0 || interval.to <= interval.from) return {};
    // All operations count payload bytes; deletion displays B/s, transfer Mb/s.
    const double units = static_cast<double>(interval.to - interval.from);
    return {true, units * (deletion ? 1000.0 : 0.008) / interval.ms};
}
NumericRate FinalSpeed(const TransferRate& rate, bool deletion)
{
    FTP_TRACE();
    const double ms = TransferRate::elapsed(rate.start, rate.end);
    if (!rate.completeCounts || ms <= 0) return {};
    return {true, static_cast<double>(rate.committed) * (deletion ? 1000.0 : 0.008) / ms};
}
double PercentOf(ByteCount amount, ByteCount total)
{
    FTP_TRACE();
    if (!total) return 0;
    const double percent = static_cast<double>(amount) / static_cast<double>(total) * 100.0;
    return amount < total ? (std::min)(percent, 99.99) : percent;
}
double ProgressFraction(ByteCount amount, ByteCount total)
{
    FTP_TRACE();
    return total ? (std::min)(1.0, static_cast<double>(amount) / total) : 0.0;
}
