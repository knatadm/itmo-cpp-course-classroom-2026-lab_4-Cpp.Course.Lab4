#pragma once

#include <cstddef>
#include <fstream>
#include <ios>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>

namespace lab4::resource {
class ResourceError : public std::runtime_error {
public:
    explicit ResourceError(const std::string& message)
        : std::runtime_error(message) {}
};


class FileHandle {
public:
    FileHandle() = default; 
    explicit FileHandle(const std::string& path,
                        std::ios::openmode mode = std::ios::in | std::ios::out);
    ~FileHandle();

    FileHandle(const FileHandle&) = delete;
    FileHandle& operator=(const FileHandle&) = delete;

    FileHandle(FileHandle&& other) noexcept;
    FileHandle& operator=(FileHandle&& other) noexcept;

    void open(const std::string& path,
              std::ios::openmode mode = std::ios::in | std::ios::out);
    void close() noexcept;
    bool is_open() const noexcept;
    const std::string& path() const noexcept;

    void write(const std::string& data);  
    std::string read_all();               

private:
    std::fstream file_;
    std::string path_;
};


class ResourceManager {
public:
    std::shared_ptr<FileHandle> get(
        const std::string& path,
        std::ios::openmode mode = std::ios::in | std::ios::out);

    bool is_cached(const std::string& path) const;  
    std::size_t cached_count() const;               
    void cleanup();                                 

private:
    std::map<std::string, std::weak_ptr<FileHandle>> cache_;
};

}  // namespace lab4::resource