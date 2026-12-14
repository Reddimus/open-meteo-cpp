// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT
//
// Isolated translation unit for global operator new / operator delete overrides
// used by Google Benchmark allocation discipline counters. Keeping these
// definitions out of benchmarks.cpp prevents GCC 15 -Werror=mismatched-new-delete.

#include "alloc_counter.hpp"

#include <cstddef>
#include <cstdlib>
#include <new>

namespace open_meteo::bench {
namespace {

thread_local bool g_tracking = false;
thread_local std::uint64_t g_allocations = 0;
thread_local std::uint64_t g_bytes = 0;

void* allocate_bytes(std::size_t size) noexcept {
	const std::size_t request = size == 0 ? 1 : size;
	if (g_tracking) {
		++g_allocations;
		g_bytes += static_cast<std::uint64_t>(size);
	}
	return std::malloc(request);
}

} // namespace

void set_alloc_tracking(bool enabled) noexcept {
	g_tracking = enabled;
}

void reset_alloc_stats() noexcept {
	g_allocations = 0;
	g_bytes = 0;
}

AllocStats read_alloc_stats() noexcept {
	return {g_allocations, g_bytes};
}

} // namespace open_meteo::bench

void* operator new(std::size_t size) {
	void* ptr = open_meteo::bench::allocate_bytes(size);
	if (ptr == nullptr) {
		throw std::bad_alloc();
	}
	return ptr;
}

void* operator new[](std::size_t size) {
	return ::operator new(size);
}

void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
	return open_meteo::bench::allocate_bytes(size);
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
	return open_meteo::bench::allocate_bytes(size);
}

void operator delete(void* ptr) noexcept {
	std::free(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept {
	std::free(ptr);
}

void operator delete[](void* ptr) noexcept {
	std::free(ptr);
}

void operator delete[](void* ptr, std::size_t) noexcept {
	std::free(ptr);
}
