#pragma once
#include "AppState.h"

struct OperationTotals { size_t files = 0, folders = 0; ByteCount bytes = 0; bool bytesKnown = true; };
OperationTotals MeasureOperationTree(const OperationTreePlan& plan, bool deletion);
void InitializeMutationMeasurement(const OperationTotals& totals, bool deletion);
void BeginTransferMeasurement(ByteCount total, bool known);
RateTime MeasuredCommandClock();
bool BeginCommandMeasurement(const Text& stage, const std::vector<Text>* liveStages, RateTime started);
void EndCommandMeasurement(RateTime ended);

DeleteLiveCounts CountDeleteMarkers(const std::vector<int>& codes, bool final);
void ObserveDeleteMarker(std::vector<int>& codes, size_t i, int code);
void LogMeasuredTransfer(bool allOk);
void RecordConfirmedBatch(const ConfirmedBatch& batch);
void DiscoverProgressEntries(size_t count);
void CompleteProgressEntry(bool directory = false, bool paint = true);
void CountDownloadFile(bool ok, bool skipped = false, bool directory = false, bool paint = true);
void LogMutationSummary(const DownloadSession& session);
// Download payload observations do not depend on CHMOD or final comparison.
void RecordReceivedBytes(ByteCount amount, bool valid = true);

// Adapter between curl's sequential output files and the pure byte ledger.
// Poll only the active file; the final pass observes every closed output file.
class DownloadReceiptObserver {
public:
    explicit DownloadReceiptObserver(const std::vector<Text>* paths);
    void poll();
    void completed(size_t index);
    void publish();
    void finish();
private:
    const std::vector<Text>* paths_;
    ReceiptLedger ledger_;
    std::vector<bool> done_;
    ConfirmedBatch pending_;
    size_t current_ = 0;
    ULONGLONG lastPoll_ = 0;
    void sample(size_t index, bool final);
};
