#pragma once
#include "../core/AppState.h"

void RenderFileData(HWND list, int row, const DisplayData& data);
Text CompactLanguageLabel(const LanguageFile& lang);
void UpdatePanelTitles();
Text FormatRateNumber(double value, int precision = 2);
Text FormatMbps(double value);
Text RateAmount(ByteCount n);
Text RatePercent(ByteCount amount, ByteCount total);
Text IntervalRateLabel(const RateInterval& a, bool deletion);
void LogRateIntervals(const TransferRate& r, size_t previous, bool deletion, bool received = false);
Text FinalMeasuredRate(const TransferRate& r, bool deletion);
Text CurrentMeasuredRate(const DownloadProgress& p);
void UpdateDownloadProgress(bool force = false);
void SetDownloadStage(const Text& stage);

void RenderPanelRows(HWND list, const std::vector<PanelRow>& rows, std::vector<DisplayData>& model);
