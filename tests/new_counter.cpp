// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Copyright (c) 2026 Mewfeuille

#include "test_framework.hpp"

#include <cstddef>
#include <cstdlib>
#include <new>

namespace {
std::size_t counted_new_calls = 0;
}

namespace testfw {

std::size_t global_new_calls() noexcept {
    return counted_new_calls;
}

}  // namespace testfw

void* operator new(std::size_t size) {
    ++counted_new_calls;
    if (void* pointer = std::malloc(size == 0 ? 1 : size)) {
        return pointer;
    }
    throw std::bad_alloc();
}

void* operator new[](std::size_t size) {
    return ::operator new(size);
}

void operator delete(void* pointer) noexcept {
    std::free(pointer);
}

void operator delete[](void* pointer) noexcept {
    std::free(pointer);
}

void operator delete(void* pointer, std::size_t) noexcept {
    std::free(pointer);
}

void operator delete[](void* pointer, std::size_t) noexcept {
    std::free(pointer);
}
