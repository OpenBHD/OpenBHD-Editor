#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

namespace media {
// Read into a draft. Never commit partial data to a panel with unsaved edits.
template <class Buffer>
void read(const std::filesystem::path &path, Buffer &draft, const char *kind,
          size_t minimum, size_t limitMiB) {
  namespace fs = std::filesystem;
  std::error_code ec;
  auto status = fs::symlink_status(path, ec);
  const std::string label(kind);
  if (status.type() == fs::file_type::not_found)
    throw std::runtime_error("The " + label + " file is missing. Choose it again.");
  if (ec)
    throw std::runtime_error("Cannot access the " + label +
                             " file. Check permissions.");
  if (!fs::is_regular_file(status))
    throw std::runtime_error("Choose a regular " + label +
                             " file, not a folder or link.");
  std::ifstream stream(path, std::ios::binary | std::ios::ate);
  auto length = stream.tellg();
  if (length < 0)
    throw std::runtime_error("Cannot read the " + label + " file. Check permissions.");
  if (uint64_t(length) < minimum)
    throw std::runtime_error("Incomplete " + label +
                             " header. Re-export the source file.");
  if (uint64_t(length) > limitMiB * 1024 * 1024)
    throw std::runtime_error("Choose a " + label + " file up to " +
                             std::to_string(limitMiB) + " MiB.");
  draft.resize(size_t(length));
  stream.seekg(0);
  if (!stream.read(reinterpret_cast<char *>(draft.data()), length) ||
      stream.peek() != std::ifstream::traits_type::eof() || stream.bad())
    throw std::runtime_error("The " + label +
                             " changed or could not be read. Try again.");
}
} // namespace media
