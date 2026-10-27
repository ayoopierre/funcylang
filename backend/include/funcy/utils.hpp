#pragma once

#include <memory>

namespace funcy {
template <typename T> using Ptr = std::unique_ptr<T>;
}