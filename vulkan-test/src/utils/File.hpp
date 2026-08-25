#pragma once

#include <filesystem>
#include <vector>
#include <fstream>

namespace File {

[[nodiscard]] std::ifstream openStream(
    const std::filesystem::path& path
);

template<typename T>
[[nodiscard]] std::vector<T> readFile(
    const std::filesystem::path& path
);


}
