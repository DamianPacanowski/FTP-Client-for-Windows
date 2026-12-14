#include "../core/Modules.h"

std::vector<DisplayData> localDisplay, remoteDisplay;

extern const char* const MonthKeys[] = {"month.jan","month.feb","month.mar","month.apr","month.may","month.jun","month.jul","month.aug","month.sep","month.oct","month.nov","month.dec"};

extern const char* const MonthNames[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};

void RenderFileData(HWND list, int row, const DisplayData& data)
{
    FTP_TRACE();
    SetListText(list, row, 1, data.size.empty() ? _T("") : Format("format.size", {data.size}).c_str());
    Text date;
    if (data.validDate)
    {
        if (data.remote)
        {
            Text month = data.month;
            for (int i = 0; i < 12; ++i)
                if (month == FromBytes(MonthNames[i])) { month = Tr(MonthKeys[i]); break; }
            date = Format("format.remote_date", {data.day, month, data.yearOrTime});
        }
        else date = Format("format.local_date", {data.day, data.month, data.yearOrTime, data.clock});
    }
    SetListText(list, row, 3, date.c_str());
    SetListText(list, row, 4, row == 0 ? _T("") : (data.mode.empty() ? _T("-") : data.mode.c_str()));
}

Text CompactLanguageLabel(const LanguageFile& lang)
{
    FTP_TRACE();
    Text code = lang.code;
    if (code.empty()) return lang.label;
    for (TCHAR& ch : code)
        if (ch >= _T('A') && ch <= _T('Z')) ch += _T('a') - _T('A');
    size_t dash = code.find(_T('-'));
    Text prefix = code.substr(0, dash);
    for (TCHAR& ch : prefix)
        if (ch >= _T('a') && ch <= _T('z')) ch -= _T('a') - _T('A');
    // pl -> PL-pl, en -> EN-en; a regional language retains its suffix.
    return prefix + _T("-") + (dash == Text::npos ? code : code.substr(dash + 1));
}

void UpdatePanelTitles()
{
    FTP_TRACE();
    if (hLocalTitle) SetWindowText(hLocalTitle, Format("ui.local_path", {currentLocalPath}).c_str());
    if (hRemoteTitle) SetWindowText(hRemoteTitle, isConnected ? Format("ui.remote_path", {currentRemotePath}).c_str() : Tr("ui.remote"));
}

Text FormatRateNumber(double value, int precision)
{
    FTP_TRACE();
    std::ostringstream stream; stream.imbue(std::locale::classic());
    stream.setf(std::ios::fixed, std::ios::floatfield); stream.precision(precision);
    stream << value; return FromBytes(stream.str());
}

Text FormatMbps(double value) { FTP_TRACE(); return FormatRateNumber(value, 6) + _T(" Mb/s"); }

Text RateAmount(ByteCount n)
{
    FTP_TRACE();
    return FromBytes(std::to_string(n));
}

Text RatePercent(ByteCount amount, ByteCount total)
{
    FTP_TRACE();
    if (!total) return _T("-");
    return FormatRateNumber(PercentOf(amount, total), 2);
}

Text IntervalRateLabel(const RateInterval& a, bool deletion)
{
    FTP_TRACE();
    const auto value = IntervalSpeed(a, deletion);
    if (!value.valid) return _T("-");
    return deletion ? FormatRateNumber(value.value, 6) + _T(" B/s") : FormatMbps(value.value);
}

void LogRateIntervals(const TransferRate& r, size_t previous, bool deletion, bool received)
{
    FTP_TRACE();
    if (!OperationDiagnosticsEnabled()) return;
    for (size_t i = previous; i < r.intervals.size(); ++i)
    {
        const auto& a = r.intervals[i];
        Text line = Format("transfer.interval_values", {
            RatePercent(a.from, r.total), RatePercent(a.to, r.total), RateAmount(a.to - a.from),
            FromBytes(DurationSeconds(a.displayedUs)), IntervalRateLabel(a, deletion)});
        if (a.through) line += _T(" | ") + Format("operation.rate_checkpoint", {RateAmount(a.through)});
        AddLog(deletion ? "log.delete_confirmed_interval" : received ? "log.download_payload_interval" : "log.transfer_interval", line);
    }
}

Text FinalMeasuredRate(const TransferRate& r, bool deletion)
{
    FTP_TRACE();
    const auto value = FinalSpeed(r, deletion);
    if (!value.valid) return _T("-");
    return deletion ? FormatRateNumber(value.value, 6) + _T(" B/s") : FormatMbps(value.value);
}

Text CurrentMeasuredRate(const DownloadProgress& p)
{
    FTP_TRACE();
    const auto& r = p.rate;
    const bool deletion = p.kind == OperationKind::Delete;
    Text label = Format(deletion ? "operation.progress_delete_interval_empty" : "operation.progress_speed", {Text(_T("-"))});
    if (r.finished)
        label = Format("operation.progress_rate_final", {FinalMeasuredRate(r, deletion)});
    else if ((r.completeCounts || p.kind == OperationKind::Download) && !r.intervals.empty())
    {
        const auto& a = r.intervals.back();
        label = Format(deletion ? "operation.progress_delete_interval" : "operation.progress_speed_interval", {
            RatePercent(a.from, r.total), RatePercent(a.to, r.total), IntervalRateLabel(a, deletion)});
    }
    if (r.started && p.kind != OperationKind::Download)
        label += _T(" | ") + Format("operation.progress_confirmed_bytes", {
            r.completeCounts ? RateAmount(r.committed) : Text(_T("-")),
            r.sizeKnown ? RateAmount(r.total) : Text(_T("-"))});
    return label;
}

void UpdateDownloadProgress(bool force)
{
    FTP_TRACE();
    if (!activeDownload) return;
    auto& p = *activeDownload;
    ULONGLONG now = GetTickCount64();
    if (!force && now - p.lastPaint < 250) return;
    p.lastPaint = now;
    const bool detailed = OperationDiagnosticsEnabled();
    const RateTime measuredNow = detailed ? RateClock() : RateTime{};
    const ByteCount stageUs = detailed ? ElapsedMicroseconds(measuredNow - p.stageStarted) : 0;
    const ByteCount totalUs = detailed ? ElapsedMicroseconds(measuredNow - p.started) : 0;
    const size_t liveSaved = p.kind == OperationKind::Delete ? p.deleteLive.saved : 0;
    const size_t liveFailed = p.kind == OperationKind::Delete ? p.deleteLive.failed : 0;
    const size_t liveDone = liveSaved + liveFailed;
    const size_t shownProcessed = p.processed + liveDone;
    if (p.status && (!p.cancelled || p.downloadPhase == DownloadPhase::Compare || p.downloadPhase == DownloadPhase::Done))
    {
        if (detailed)
        {
            if (p.statusPaint.changed({1, stageUs, static_cast<ByteCount>(p.kind)}, p.stage))
            {
                Text label = p.stage.empty() ? Text(Tr(p.kind == OperationKind::Download ? "download.progress_wait" : "operation.progress_wait")) :
                    Format("download.progress_stage", {p.stage});
                label += _T("\r\n") + FromBytes(DurationSeconds(stageUs)) + _T(" s");
                SetWindowText(p.status, label.c_str());
            }
        }
        else if (p.statusPaint.changed({0, static_cast<ByteCount>(p.completedCommands)}))
        {
            Text label = Format("operation.progress_commands", {FromBytes(std::to_string(p.completedCommands))});
            SetWindowText(p.status, label.c_str());
        }
    }
    const bool receiving = p.kind == OperationKind::Download && p.downloadPhase == DownloadPhase::Transfer;
    if (p.counts && p.countsPaint.changed({static_cast<ByteCount>(p.kind), receiving,
        (receiving ? p.receivedFiles : p.saved) + liveSaved, p.failed + liveFailed, p.skipped, detailed, totalUs}))
    {
        Text counts = Format(p.kind == OperationKind::Upload ? "upload.progress_counts" :
            p.kind == OperationKind::Delete ? "delete.progress_counts" : receiving ? "download.progress_received_files" : "download.progress_counts", {FromBytes(std::to_string((receiving ? p.receivedFiles : p.saved) + liveSaved)),
            FromBytes(std::to_string(p.failed + liveFailed)), FromBytes(std::to_string(p.skipped))});
        if (detailed) counts += _T("\r\n") + FromBytes(DurationSeconds(totalUs)) + _T(" s");
        SetWindowText(p.counts, counts.c_str());
    }
    const bool comparing = p.kind == OperationKind::Download && (p.downloadPhase == DownloadPhase::Compare || p.downloadPhase == DownloadPhase::Done);
    const ByteCount numerator = receiving ? p.rate.committed : comparing ? p.comparedEntries : shownProcessed;
    const ByteCount denominator = receiving ? p.rate.total : p.discovered;
    const double fraction = ProgressFraction(numerator, denominator);
    const auto position = static_cast<WPARAM>(fraction * 1000);
    if (p.progressBar && p.barPaint.changed({position})) SendMessage(p.progressBar, PBM_SETPOS, position, 0);
    if (p.progressTotal && p.totalPaint.changed({receiving, comparing, numerator, denominator}))
    {
        Text label = Format(receiving ? "download.progress_payload" : comparing ? "download.progress_compare" : "operation.progress_total", {
            RateAmount(numerator), RateAmount(denominator), FromBytes(std::to_string(static_cast<unsigned>(fraction * 100)))});
        SetWindowText(p.progressTotal, label.c_str());
    }
    if (p.overallBar && p.overallTotal && p.overallPaint.changed({p.overallKnown,
        p.totalFiles, p.totalFolders, p.processedFiles + liveDone, p.processedFolders}))
    {
        const size_t total = p.totalFiles + p.totalFolders;
        const size_t done = p.processedFiles + p.processedFolders + liveDone;
        const double overall = p.overallKnown ? ProgressFraction(done, total) : 0.0;
        SendMessage(p.overallBar, PBM_SETPOS, static_cast<WPARAM>(overall * 1000), 0);
        Text label = p.overallKnown ? Format("operation.progress_overall", {
            FromBytes(std::to_string(p.processedFiles + liveDone)), FromBytes(std::to_string(p.totalFiles)),
            FromBytes(std::to_string(p.processedFolders)), FromBytes(std::to_string(p.totalFolders)),
            FromBytes(std::to_string(static_cast<unsigned>(overall * 100)))}) : Text(Tr("operation.progress_scanning"));
        SetWindowText(p.overallTotal, label.c_str());
    }
    if (p.speed && p.speedPaint.changed({static_cast<ByteCount>(p.kind), p.rate.started,
        p.rate.finished, p.rate.completeCounts, p.rate.sizeKnown, p.rate.total,
        p.kind == OperationKind::Download && !p.rate.finished ? 0 : p.rate.committed, p.rate.intervals.size()}))
    {
        Text label = CurrentMeasuredRate(p);
        SetWindowText(p.speed, label.c_str());
    }
}

void SetDownloadStage(const Text& stage)
{
    FTP_TRACE();
    if (!activeDownload) return;
    if (OperationCommandLogEnabled())
    {
        activeDownload->stage = stage;
        activeDownload->stageStarted = RateClock();
        UpdateDownloadProgress(true);
        AddLog("log.operation_stage", stage);
    }
    else UpdateDownloadProgress();
}

void RenderPanelRows(HWND list, const std::vector<PanelRow>& rows, std::vector<DisplayData>& model)
{
    FTP_TRACE();
    ListView_DeleteAllItems(list);
    model.clear(); model.reserve(rows.size() + 1); model.emplace_back();
    LVITEM parent = {};
    parent.mask = LVIF_TEXT | LVIF_PARAM;
    parent.lParam = KIND_FOLDER; parent.iItem = 0;
    parent.pszText = const_cast<LPTSTR>(Tr("type.parent"));
    ListView_InsertItem(list, &parent);
    SetListText(list, 0, 2, Tr("type.folder"));
    int index = 1;
    for (const auto& row : rows)
    {
        LVITEM lv = {};
        lv.mask = LVIF_TEXT | LVIF_PARAM; lv.iItem = index; lv.lParam = row.kind;
        lv.pszText = const_cast<LPTSTR>(row.name.c_str());
        ListView_InsertItem(list, &lv);
        Text type = Tr("type.file");
        if (row.kind == KIND_FOLDER) type = Tr("type.folder");
        else if (row.kind == KIND_UNSUPPORTED) type = Tr("type.unsupported");
        else if (row.kind == KIND_EXTENSION)
        {
            size_t dot = row.name.find_last_of(_T('.'));
            if (dot != Text::npos) type = row.name.substr(dot);
        }
        SetListText(list, index, 2, type.c_str());
        model.push_back(row.data);
        RenderFileData(list, index++, row.data);
    }
}
