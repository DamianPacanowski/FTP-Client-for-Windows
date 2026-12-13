#pragma once
#include "../core/AppState.h"

bool DeleteLocalTree(const Text& path, bool directory, unsigned depth = 0);
CurlJob RemoteDeleteJob(const Text& path);
