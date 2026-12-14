#pragma once
#include "../core/AppState.h"

std::vector<bool> SendUploadBatch(const std::vector<UploadWork>& work, const std::vector<size_t>& indexes);

// Execute prepared permission changes only; STOR failures for new files must
// not be followed by CHMOD. Directories supplied here have already completed
// their content phase (possibly with reported child failures).
std::vector<UploadModeResult> SendUploadModes(const std::vector<UploadWork>& work,
    const std::vector<size_t>& indexes, const std::vector<bool>* sent = nullptr);
