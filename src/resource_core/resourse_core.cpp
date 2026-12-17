#include "resource_core.hpp"

#include <sstream>
#include <utility>

namespace lab4::resource
{

FileHandle::FileHandle(const std::string& path, std::ios::openmode mode)
{
    open(path, mode);
}

FileHandle::~FileHandle()
{
    close();
}

FileHandle::FileHandle(FileHandle&& other) noexcept : file_(std::move(other.file_)), path_(std::move(other.path_))
{
    other.path_.clear();
}

FileHandle& FileHandle::operator=(FileHandle&& other) noexcept
{
    if (this != &other)
    {
        close();
        file_ = std::move(other.file_);
        path_ = std::move(other.path_);
        other.path_.clear();
    }
    return *this;
}

void FileHandle::open(const std::string& path, std::ios::openmode mode)
{
    close();
    file_.open(path, mode);
    if (!file_.is_open())
    {
        file_.clear();
        throw ResourceError("Cannot open file: " + path);
    }
    path_ = path;
}

void FileHandle::close() noexcept
{
    if (file_.is_open())
    {
        file_.close();
    }
    path_.clear();
}

bool FileHandle::is_open() const noexcept
{
    return file_.is_open();
}

const std::string& FileHandle::path() const noexcept
{
    return path_;
}

void FileHandle::write(const std::string& data)
{
    if (!is_open())
    {
        throw ResourceError("Cannot write: file is not open");
    }
    file_.clear();
    file_.seekp(0, std::ios::end);
    file_ << data;
    file_.flush();
    if (!file_)
    {
        file_.clear();
        throw ResourceError("Write failed: " + path_);
    }
}

std::string FileHandle::read_all()
{
    if (!is_open())
    {
        throw ResourceError("Cannot read: file is not open");
    }
    file_.clear();
    file_.seekg(0, std::ios::beg);
    std::ostringstream buffer;
    buffer << file_.rdbuf();
    if (file_.bad())
    {
        file_.clear();
        throw ResourceError("Read failed: " + path_);
    }
    file_.clear();
    return buffer.str();
}

std::shared_ptr<FileHandle> ResourceManager::get(const std::string& path, std::ios::openmode mode)
{
    auto it = cache_.find(path);
    if (it != cache_.end())
    {
        if (auto alive = it->second.lock())
        {
            return alive;
        }
    }
    auto handle = std::make_shared<FileHandle>(path, mode);
    cache_[path] = handle;
    return handle;
}

bool ResourceManager::is_cached(const std::string& path) const
{
    auto it = cache_.find(path);
    return it != cache_.end() && !it->second.expired();
}

std::size_t ResourceManager::cached_count() const
{
    std::size_t count = 0;
    for (const auto& entry : cache_)
    {
        if (!entry.second.expired())
        {
            ++count;
        }
    }
    return count;
}

void ResourceManager::cleanup()
{
    for (auto it = cache_.begin(); it != cache_.end();)
    {
        if (it->second.expired())
        {
            it = cache_.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

} // namespace lab4::resource