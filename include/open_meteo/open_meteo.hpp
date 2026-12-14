// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT
#pragma once

/// @file open_meteo.hpp
/// @brief Umbrella header for the Open-Meteo C++ SDK
///
/// Include this single header for all SDK types, models, parameters, and
/// OpenMeteoClient (model headers are included via open_meteo/client.hpp).

#include "open_meteo/client.hpp"
#include "open_meteo/error.hpp"
#include "open_meteo/http_client.hpp"
#include "open_meteo/models/common.hpp"
#include "open_meteo/rate_limit.hpp"
#include "open_meteo/retry.hpp"
#include "open_meteo/types.hpp"
