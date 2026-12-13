#pragma once
#include "../core/AppState.h"

std::vector<bool> SendUploadBatch(const std::vector<UploadWork>& work, const std::vector<size_t>& indexes);
