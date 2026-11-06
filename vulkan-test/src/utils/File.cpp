#include <filesystem>
#include "File.hpp"

#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <type_traits>

namespace File {

std::ifstream openStream(
    const std::filesystem::path& path
) {
    std::ifstream file(
        path,
        std::ios::binary | std::ios::ate
    );

    if (!file.is_open()) {
        throw std::runtime_error(
            "Failed to open binary file: " + path.string()
        );
    }

    return file;
}

template<typename T>
std::vector<T> readFile(
    const std::filesystem::path& path
) {
    static_assert(std::is_same<T, char>() || std::is_same<T, uint32_t>(), "T must be char or uint32_t");

    std::ifstream file = openStream(path);

    const std::streampos endPosition = file.tellg();

    if (endPosition < 0) {
        throw std::runtime_error(
            "Failed to determine file size: " + path.string()
        );
    }

    const auto fileSize = static_cast<std::size_t>(endPosition);

    if (fileSize % sizeof(T) != 0) {
        throw std::runtime_error("File size not multiple of element size: " + path.string());
    }
    std::vector<T> bytes(fileSize / sizeof(T));

    file.seekg(0, std::ios::beg);

    if (
        fileSize > 0 &&
        !file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(fileSize))
    ) {
        throw std::runtime_error("Failed to read binary file: " + path.string());
    }

    return bytes;

}

template std::vector<char> readFile<char>(const std::filesystem::path&);
template std::vector<uint32_t> readFile<uint32_t>(const std::filesystem::path&);

}
