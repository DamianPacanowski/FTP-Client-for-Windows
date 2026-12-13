#include "../operations/DownloadModule.h"
#include <cassert>
#include <cctype>
#include <iostream>
#include <random>
#include <numeric>

struct CaseLess {
    bool operator()(const std::string& a, const std::string& b) const {
        return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(),
            [](unsigned char x, unsigned char y){ return std::tolower(x) < std::tolower(y); });
    }
};
static unsigned checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::cerr << __FILE__ << ':' << __LINE__ << " failed: " #x << '\n'; std::abort(); } } while (0)

int main()
{
    using Plan = DownloadManifest<std::string,CaseLess>;
    Plan plan;
    CHECK(plan.add({"d", "/d", "C:/d", "755", Plan::noParent, 0, true, 0}));
    CHECK(plan.add({"a", "/d/a", "C:/d/a", "644", 0, 0, false, 1500000}));
    CHECK(plan.add({"b", "/d/b", "C:/d/b", "600", 0, 0, false, 0}));
    CHECK(!plan.add({"A", "/d/A", "C:/d/A", "644", 0, 0, false, 7}));
    CHECK(!plan.add({"x", "/d/x", "C:/d/x", "644", 1, 0, false, 1}));
    CHECK(!plan.add({"x", "/d/x", "C:/d/x", "644", 0, 1, false, 1}));
    CHECK(!plan.add({"x", "/d/x", "C:/d/x", "", 0, 0, false, 1}));
    CHECK(!plan.add({"x", "/d/x", "C:/d/x", "644", 0, 0, false, (std::numeric_limits<ByteCount>::max)()}));
    CHECK(plan.files()==2 && plan.folders()==1 && plan.bytes()==1500000);
    CHECK(plan.containsLocal("c:/D/A"));
    ReceiptLedger ledger(2); ByteCount delta=0;
    CHECK(ledger.observe(0,100,delta) && delta==100);
    CHECK(ledger.observe(0,100,delta) && delta==0);
    CHECK(ledger.observe(0,150,delta) && delta==50);
    CHECK(!ledger.observe(0,149,delta) && delta==0);
    CHECK(!ledger.observe(2,1,delta));
    CHECK(ledger.observe(1,70,delta) && delta==70);
    ReceiptLedger retry(1); CHECK(retry.observe(0,40,delta) && delta==40);
    ByteCount parsed=0;
    CHECK(ParseByteCount("18446744073709551615",parsed) && parsed==(std::numeric_limits<ByteCount>::max)());
    CHECK(!ParseByteCount("18446744073709551616",parsed));
    CHECK(!ParseByteCount("-1",parsed));
    CHECK(!ParseByteCount("",parsed));
    CHECK(TransferRate::boundaryFor((std::numeric_limits<ByteCount>::max)(),100)==(std::numeric_limits<ByteCount>::max)());
    CHECK(TransferRate::boundaryFor(1,1)==1);
    auto t0=RateTime{}; TransferRate r;
    r.begin(150000000,true,t0);
    ByteCount previous=0;
    unsigned prior=0;
    for (size_t i=0;i<13;++i) {
        const unsigned p=TransferRate::percent(i);
        const auto boundary=r.boundaries[i];
        r.confirmReceived(boundary-previous,true,[&]{return t0+std::chrono::seconds(p);});
        previous=boundary;prior=p;
    }
    CHECK(prior==100);
    CHECK(r.finish(t0+std::chrono::seconds(100),true,true));
    CHECK(r.intervals.size()==13);
    CHECK(FinalSpeed(r,false).valid && std::abs(FinalSpeed(r,false).value-12.0)<1e-10);
    CHECK(FinalSpeed(r,true).valid && std::abs(FinalSpeed(r,true).value-1500000.0)<1e-7);
    for (auto a:r.intervals) CHECK(std::abs(IntervalSpeed(a,false).value-12.0)<1e-10);
    auto verifySums=[&](const TransferRate& q) {
        ByteCount count=0, us=0;
        for (auto a:q.intervals) { count+=a.to-a.from; us+=a.displayedUs; CHECK(a.ms>=0); }
        CHECK(count==q.committed);
        CHECK(us==ElapsedMicroseconds(q.end-q.start));
    };
    verifySums(r);
    CHECK(DurationSeconds(0)=="0.000000");
    CHECK(DurationSeconds(1)=="0.000001");
    CHECK(DurationSeconds(347)=="0.000347");
    CHECK(DurationSeconds(1234567)=="1.234567");
    CHECK(DurationMilliseconds(1)=="0.001");
    CHECK(DurationMilliseconds(1234567)=="1234.567");
    CHECK(ElapsedMicroseconds(std::chrono::microseconds(-1))==0);
    r.begin(100,true,t0);
    r.confirm(10,true,[&]{return t0+std::chrono::microseconds(123);});
    r.confirm(90,true,[&]{return t0+std::chrono::microseconds(345);});
    CHECK(r.finish(t0+std::chrono::microseconds(345),true));
    CHECK(r.intervals.front().displayedUs==123);
    CHECK(r.intervals.back().displayedUs==222);
    verifySums(r);
    // Coalesced samples do not produce artificial zero-time speed spikes.
    r.begin(10000,true,t0);
    r.confirmReceived(100,true,[&]{return t0+std::chrono::milliseconds(100);});
    r.confirmReceived(500,true,[&]{return t0+std::chrono::microseconds(100200);});
    CHECK(r.intervals.size()==1);
    r.confirmReceived(400,true,[&]{return t0+std::chrono::milliseconds(200);});
    CHECK(r.intervals.size()==2 && r.intervals[1].to==1000);
    CHECK(!r.finish(t0+std::chrono::seconds(1),false,true)); verifySums(r);
    // Retry bytes may exceed the original payload; never claim a full plan.
    r.begin(100,true,t0);
    r.confirmReceived(60,true,[&]{return t0+std::chrono::milliseconds(60);});
    r.confirmReceived(80,true,[&]{return t0+std::chrono::milliseconds(140);});
    CHECK(!r.finish(t0+std::chrono::milliseconds(140),true,true));
    CHECK(r.committed==140 && FinalSpeed(r,false).valid); verifySums(r);
    r.begin(100,true,t0);
    r.confirmReceived(50,false,[&]{return t0;});
    CHECK(!r.finish(t0+std::chrono::seconds(1),false,true)); CHECK(!FinalSpeed(r,false).valid);
    CHECK(ProgressFraction(200,100)==1.0 && ProgressFraction(0,0)==0.0);
    // Random arrival partitions, monotonic timestamp; time and bytes must add up.
    std::mt19937_64 random(20261213);
    for (unsigned trial=0;trial<1000;++trial) {
        const ByteCount total=1+random()%10000000000ULL;
        r.begin(total,true,t0); ByteCount remaining=total; long long time=0;
        while (remaining) {
            const ByteCount part=(std::min)(remaining,1+random()%(total/8+1));
            time+=1+random()%50;
            r.confirmReceived(part,true,[&]{return t0+std::chrono::milliseconds(time);}); remaining-=part;
        }
        CHECK(r.finish(t0+std::chrono::milliseconds(time),true,true));
        CHECK(r.intervals.size()<=13); verifySums(r);
    }
    std::cout << "Rate/manifest/receipt checks: " << checks << " PASS\n";
}
